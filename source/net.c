#include "net.h"
#include "llm.h"

#include <3ds.h>
#include <malloc.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static char g_http_buf[MAX_RESPONSE_LEN];

// JSON/response helpers moved to llm.c for host-side testing.

static bool http_post_json(AppState *app, const char *path, const char *json_body, char *resp, size_t resp_len, bool stream_mode) {
    char url[MAX_URL_LEN];
    snprintf(url, sizeof(url), "%s://%s:%u%s", app->config.use_https ? "https" : "http", app->config.host, app->config.port, path);

    httpcContext ctx;
    memset(&ctx, 0, sizeof(ctx));
    Result ret = httpcOpenContext(&ctx, HTTPC_METHOD_POST, url, 1);
    if (ret != 0) { app_set_error(app, "http open failed: %lX", (unsigned long)ret); return false; }

    httpcAddRequestHeaderField(&ctx, "Content-Type", "application/json");
    httpcAddRequestHeaderField(&ctx, "User-Agent", "3dsLLM/0.1");
    httpcAddRequestHeaderField(&ctx, "Connection", "close");
    if (app->config.api_key[0]) {
        char auth[192]; snprintf(auth, sizeof(auth), "Bearer %s", app->config.api_key);
        httpcAddRequestHeaderField(&ctx, "Authorization", auth);
    }

    ret = httpcAddPostDataRaw(&ctx, (u32 *)json_body, (u32)strlen(json_body));
    if (ret != 0) { httpcCloseContext(&ctx); app_set_error(app, "post data failed: %lX", (unsigned long)ret); return false; }

    ret = httpcBeginRequest(&ctx);
    if (ret != 0) { httpcCloseContext(&ctx); app_set_error(app, "begin req failed: %lX", (unsigned long)ret); return false; }

    u32 status = 0;
    httpcGetResponseStatusCode(&ctx, &status);
    if (status >= 400) { httpcCloseContext(&ctx); app_set_error(app, "HTTP %lu", (unsigned long)status); return false; }

    memset(resp, 0, resp_len);
    u8 *p = (u8 *)resp;
    size_t remaining = resp_len - 1;
    while (remaining > 0) {
        if (app->cancel_requested) { httpcCloseContext(&ctx); app_set_status(app, "cancelled"); return false; }
        u32 r = 0;
        ret = httpcDownloadData(&ctx, p, (u32)((remaining > 2048) ? 2048 : remaining), &r);
        if (r > 0) { p += r; remaining -= r; *p = '\0'; }
        if (stream_mode && strstr(resp, "data: [DONE]")) break;
        if (ret != (s32)HTTPC_RESULTCODE_DOWNLOADPENDING && ret != 0) break;
        if (r == 0) svcSleepThread(10000000ULL);
    }
    *p = '\0';
    httpcCloseContext(&ctx);
    return true;
}

static bool http_get_text(AppState *app, const char *path, char *resp, size_t resp_len) {
    char url[MAX_URL_LEN];
    snprintf(url, sizeof(url), "%s://%s:%u%s", app->config.use_https ? "https" : "http", app->config.host, app->config.port, path);

    httpcContext ctx;
    memset(&ctx, 0, sizeof(ctx));
    Result ret = httpcOpenContext(&ctx, HTTPC_METHOD_GET, url, 1);
    if (ret != 0) {
        app_set_error(app, "http get failed: %lX", (unsigned long)ret);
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
        app_set_error(app, "begin get failed: %lX", (unsigned long)ret);
        return false;
    }
    u32 status = 0;
    httpcGetResponseStatusCode(&ctx, &status);
    if (status >= 400) {
        httpcCloseContext(&ctx);
        app_set_error(app, "HTTP %lu", (unsigned long)status);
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
    (void)app;
    Result ret = socInit((u32 *)memalign(0x1000, 0x100000), 0x100000);
    if (ret != 0) {
        app_set_error(app, "socInit failed: %lX", (unsigned long)ret);
        return false;
    }
    ret = httpcInit(0);
    if (ret != 0) {
        socExit();
        app_set_error(app, "httpcInit failed: %lX", (unsigned long)ret);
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
    return llm_parse_models_response(buf, out_models, max_models, out_count);
}

bool net_chat_completion(AppState *app) {
    char body[2048];
    llm_build_chat_request(app, app->draft, body, sizeof(body));

    app->cancel_requested = false;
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
