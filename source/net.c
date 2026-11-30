#include "net.h"
#include "llm.h"

#include <3ds.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char g_http_buf[MAX_RESPONSE_LEN];
static u8 g_soc_buffer[0x100000] __attribute__((aligned(0x1000)));
static httpcContext *g_active_context;
static u64 g_last_progress_ticks;

u64 net_last_progress_ticks(void) {
    return __atomic_load_n(&g_last_progress_ticks, __ATOMIC_ACQUIRE);
}

static void close_context(httpcContext *ctx) {
    __atomic_store_n(&g_active_context, NULL, __ATOMIC_RELEASE);
    httpcCloseContext(ctx);
}

void net_cancel_active(void) {
    httpcContext *ctx = __atomic_load_n(&g_active_context, __ATOMIC_ACQUIRE);
    if (ctx) httpcCancelConnection(ctx);
}

// JSON/response helpers moved to llm.c for host-side testing.

static bool http_post_json(AppState *app, const char *path, const char *json_body, char *resp, size_t resp_len, bool stream_mode) {
    char url[MAX_URL_LEN];
    snprintf(url, sizeof(url), "%s://%s:%u%s", app->config.use_https ? "https" : "http", app->config.host, app->config.port, path);

    httpcContext ctx;
    memset(&ctx, 0, sizeof(ctx));
    Result ret = httpcOpenContext(&ctx, HTTPC_METHOD_POST, url, 1);
    if (ret != 0) { app_set_error_code(app, "HTTP_OPEN", (uint32_t)ret, "http open failed"); return false; }
    __atomic_store_n(&g_active_context, &ctx, __ATOMIC_RELEASE);

    httpcAddRequestHeaderField(&ctx, "Content-Type", "application/json");
    httpcAddRequestHeaderField(&ctx, "User-Agent", "3dsLLM/0.1");
    httpcAddRequestHeaderField(&ctx, "Connection", "close");
    if (app->config.api_key[0]) {
        char auth[192]; snprintf(auth, sizeof(auth), "Bearer %s", app->config.api_key);
        httpcAddRequestHeaderField(&ctx, "Authorization", auth);
    }

    ret = httpcAddPostDataRaw(&ctx, (u32 *)json_body, (u32)strlen(json_body));
    if (ret != 0) { close_context(&ctx); app_set_error_code(app, "HTTP_POST", (uint32_t)ret, "post data failed"); return false; }

    ret = httpcBeginRequest(&ctx);
    if (ret != 0) { close_context(&ctx); app_set_error_code(app, "HTTP_BEGIN", (uint32_t)ret, "begin request failed"); return false; }

    u32 status = 0;
    __atomic_store_n(&g_last_progress_ticks, svcGetSystemTick(), __ATOMIC_RELEASE);
    ret = httpcGetResponseStatusCodeTimeout(&ctx, &status, 15ULL * 1000000000ULL);
    if (ret != 0) {
        httpcCancelConnection(&ctx);
        close_context(&ctx);
        app_set_error_code(app, "HTTP_HEADER", (uint32_t)ret, "response header timed out");
        return false;
    }
    if (status >= 400) { close_context(&ctx); app_set_error_code(app, "HTTP_STATUS", status, "server returned HTTP %lu", (unsigned long)status); return false; }

    memset(resp, 0, resp_len);
    u8 *p = (u8 *)resp;
    size_t remaining = resp_len - 1;
    while (remaining > 0) {
        if (__atomic_load_n(&app->cancel_requested, __ATOMIC_ACQUIRE)) {
            httpcCancelConnection(&ctx);
            close_context(&ctx);
            app_set_error_code(app, "HTTP_CANCEL", 0, "request cancelled");
            return false;
        }
        u32 r = 0;
        ret = httpcDownloadData(&ctx, p, (u32)((remaining > 2048) ? 2048 : remaining), &r);
        if (r > 0) {
            p += r;
            remaining -= r;
            *p = '\0';
            __atomic_store_n(&g_last_progress_ticks, svcGetSystemTick(), __ATOMIC_RELEASE);
        }
        if (stream_mode && strstr(resp, "data: [DONE]")) break;
        if (ret != (s32)HTTPC_RESULTCODE_DOWNLOADPENDING && ret != 0) break;
        if (r == 0) svcSleepThread(10000000ULL);
    }
    *p = '\0';
    close_context(&ctx);
    return true;
}

static bool http_get_text(AppState *app, const char *path, char *resp, size_t resp_len) {
    char url[MAX_URL_LEN];
    snprintf(url, sizeof(url), "%s://%s:%u%s", app->config.use_https ? "https" : "http", app->config.host, app->config.port, path);

    httpcContext ctx;
    memset(&ctx, 0, sizeof(ctx));
    Result ret = httpcOpenContext(&ctx, HTTPC_METHOD_GET, url, 1);
    if (ret != 0) {
        app_set_error_code(app, "HTTP_GET", (uint32_t)ret, "http get open failed");
        return false;
    }
    httpcAddRequestHeaderField(&ctx, "User-Agent", "3dsLLM/0.1");
    if (app->config.api_key[0]) {
        char auth[192];
        snprintf(auth, sizeof(auth), "Bearer %s", app->config.api_key);
        httpcAddRequestHeaderField(&ctx, "Authorization", auth);
    }

    ret = httpcBeginRequest(&ctx);
    if (ret != 0) {
        httpcCloseContext(&ctx);
        app_set_error_code(app, "HTTP_GET_BEGIN", (uint32_t)ret, "begin model request failed");
        return false;
    }
    u32 status = 0;
    httpcGetResponseStatusCode(&ctx, &status);
    if (status >= 400) {
        httpcCloseContext(&ctx);
        app_set_error_code(app, "HTTP_STATUS", status, "server returned HTTP %lu", (unsigned long)status);
        return false;
    }

    u8 *p = (u8 *)resp;
    size_t remaining = resp_len - 1;
    while (remaining > 0) {
        u32 r = 0;
        ret = httpcDownloadData(&ctx, p, (u32)((remaining > 4096) ? 4096 : remaining), &r);
        p += r;
        remaining -= r;
        if (ret != (s32)HTTPC_RESULTCODE_DOWNLOADPENDING && ret != 0) break;
        if (r == 0) break;
    }
    *p = '\0';
    httpcCloseContext(&ctx);
    return true;
}

bool net_init(AppState *app) {
    Result ret = socInit((u32 *)g_soc_buffer, sizeof(g_soc_buffer));
    if (ret != 0) {
        app_set_error_code(app, "SOC_INIT", (uint32_t)ret, "socket service init failed");
        return false;
    }
    ret = httpcInit(0);
    if (ret != 0) {
        socExit();
        app_set_error_code(app, "HTTPC_INIT", (uint32_t)ret, "HTTP service init failed");
        return false;
    }
    app_set_status(app, "net ready");
    return true;
}

void net_exit(void) {
    httpcExit();
    socExit();
}

bool net_fetch_models(AppState *app, char out_models[][MAX_MODEL_LEN], size_t max_models, size_t *out_count) {
    if (out_count) *out_count = 0;
    char buf[4096];
    if (!http_get_text(app, "/v1/models", buf, sizeof(buf))) return false;
    if (!llm_parse_models_response(buf, out_models, max_models, out_count)) {
        app_set_error_code(app, "MODEL_PARSE", 1, "no model IDs found in /v1/models response");
        return false;
    }
    return true;
}

bool net_chat_completion(AppState *app) {
    char body[MAX_REQUEST_LEN];
    int body_len = llm_build_chat_request(app, app->draft, body, sizeof(body));
    if (body_len < 0 || (size_t)body_len >= sizeof(body)) {
        app_set_error_code(app, "REQ_SIZE", (uint32_t)body_len, "request exceeds fixed buffer");
        return false;
    }

    app_set_status(app, "sending...");
    if (app->config.stream) {
        bool ok = http_post_json(app, "/v1/chat/completions", body, g_http_buf, sizeof(g_http_buf), true);
        if (!ok) return false;
        bool sdone = false;
        char content[MAX_MESSAGE_LEN];
        llm_sse_extract_content(g_http_buf, content, sizeof(content), &sdone);
        LlmResponse resp;
        memset(&resp, 0, sizeof(resp));
        llm_parse_chat_response(g_http_buf, &resp); // captures model/error if present
        if (resp.model[0]) snprintf(app->loaded_model, sizeof(app->loaded_model), "%s", resp.model);
        if (content[0]) app_push_message(app, ROLE_ASSISTANT, content);
        else if (resp.content[0]) app_push_message(app, ROLE_ASSISTANT, resp.content);
        else { app_push_message(app, ROLE_ASSISTANT, "(empty stream response)"); app_set_status(app, "parse error"); return false; }
        app_set_status(app, "done");
        return true;
    }

    if (!http_post_json(app, "/v1/chat/completions", body, g_http_buf, sizeof(g_http_buf), false)) {
        return false;
    }

    LlmResponse resp;
    bool ok = llm_parse_chat_response(g_http_buf, &resp);
    if (resp.model[0]) snprintf(app->loaded_model, sizeof(app->loaded_model), "%s", resp.model);

    if (!ok || resp.content[0] == '\0') {
        char msg[MAX_MESSAGE_LEN];
        if (resp.error[0]) snprintf(msg, sizeof(msg), "error: %s", resp.error);
        else snprintf(msg, sizeof(msg), "(no content parsed)\n%.120s", g_http_buf);
        app_push_message(app, ROLE_ASSISTANT, msg);
        app_set_status(app, ok ? "done" : "parse error");
        return ok;
    }

    app_push_message(app, ROLE_ASSISTANT, resp.content);
    if (resp.has_usage) app_set_status(app, "done tok:%d/%d", resp.prompt_tokens, resp.completion_tokens);
    else app_set_status(app, "done");
    return true;
}
