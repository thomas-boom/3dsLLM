#include "net.h"

#include <3ds.h>
#include <malloc.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "jsmn.h"

static char g_http_buf[MAX_RESPONSE_LEN];

static void json_escape_into(const char *src, char *dst, size_t dst_len) {
    size_t j = 0;
    for (size_t i = 0; src && src[i] && j + 6 < dst_len; i++) {
        unsigned char c = (unsigned char)src[i];
        if (c == '\\' || c == '"') {
            dst[j++] = '\\';
            dst[j++] = (char)c;
        } else if (c == '\n') {
            dst[j++] = '\\';
            dst[j++] = 'n';
        } else if (c == '\r') {
            dst[j++] = '\\';
            dst[j++] = 'r';
        } else if (c == '\t') {
            dst[j++] = '\\';
            dst[j++] = 't';
        } else if (c < 0x20) {
            continue;
        } else {
            dst[j++] = (char)c;
        }
    }
    dst[j] = '\0';
}

static void trim_ws(char *s) {
    char *end;
    while (*s && isspace((unsigned char)*s)) s++;
    if (*s == 0) return;
    end = s + strlen(s) - 1;
    while (end > s && isspace((unsigned char)*end)) end--;
    end[1] = '\0';
}

static bool http_post_json(AppState *app, const char *path, const char *json_body, char *resp, size_t resp_len) {
    char url[MAX_URL_LEN];
    snprintf(url, sizeof(url), "http://%s:%u%s", app->config.host, app->config.port, path);

    httpcContext ctx;
    memset(&ctx, 0, sizeof(ctx));
    Result ret = httpcOpenContext(&ctx, HTTPC_METHOD_POST, url, 1);
    if (ret != 0) {
        app_set_error(app, "http open failed: %lX", (unsigned long)ret);
        return false;
    }

    httpcAddRequestHeaderField(&ctx, "Content-Type", "application/json");
    httpcAddRequestHeaderField(&ctx, "User-Agent", "3dsLLM/0.1");
    httpcAddRequestHeaderField(&ctx, "Connection", "close");

    if (app->config.api_key[0]) {
        char auth[192];
        snprintf(auth, sizeof(auth), "Bearer %s", app->config.api_key);
        httpcAddRequestHeaderField(&ctx, "Authorization", auth);
    }

    ret = httpcSetPostDataType(&ctx, HTTPC_POST_DATA_TYPE_NORMAL);
    (void)ret;
    ret = httpcAddPostDataRaw(&ctx, (u32 *)json_body, (u32)strlen(json_body));
    if (ret != 0) {
        httpcCloseContext(&ctx);
        app_set_error(app, "post data failed: %lX", (unsigned long)ret);
        return false;
    }

    ret = httpcBeginRequest(&ctx);
    if (ret != 0) {
        httpcCloseContext(&ctx);
        app_set_error(app, "begin req failed: %lX", (unsigned long)ret);
        return false;
    }

    u32 status = 0;
    httpcGetResponseStatusCode(&ctx, &status);
    if (status >= 400) {
        httpcCloseContext(&ctx);
        app_set_error(app, "HTTP %lu", (unsigned long)status);
        return false;
    }

    u32 total = 0;
    httpcGetDownloadSizeState(&ctx, NULL, &total);
    u32 read = 0;
    memset(resp, 0, resp_len);

    if (total > 0 && total < resp_len - 1) {
        ret = httpcDownloadData(&ctx, (u8 *)resp, total, &read);
        resp[read] = '\0';
    } else {
        // Read in chunks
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
    }

    httpcCloseContext(&ctx);
    return true;
}

static bool http_get_text(AppState *app, const char *path, char *resp, size_t resp_len) {
    char url[MAX_URL_LEN];
    snprintf(url, sizeof(url), "http://%s:%u%s", app->config.host, app->config.port, path);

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
    *out_count = 0;
    char buf[4096];
    if (!http_get_text(app, "/v1/models", buf, sizeof(buf))) {
        return false;
    }
    // naive parse: look for "id":"...
    const char *p = buf;
    while ((p = strstr(p, "\"id\"")) != NULL && *out_count < max_models) {
        p = strchr(p, ':');
        if (!p) break;
        p++;
        while (*p == ' ' || *p == '"') p++;
        const char *end = p;
        while (*end && *end != '"' && *end != ',' && *end != '}') end++;
        size_t len = (size_t)(end - p);
        if (len > 0 && len < MAX_MODEL_LEN) {
            memcpy(out_models[*out_count], p, len);
            out_models[*out_count][len] = '\0';
            (*out_count)++;
        }
        p = end;
    }
    return *out_count > 0;
}

static void extract_json_string_field(const char *json, const char *field, char *out, size_t out_len) {
    out[0] = '\0';
    char needle[64];
    snprintf(needle, sizeof(needle), "\"%s\"", field);
    const char *p = strstr(json, needle);
    if (!p) return;
    p = strchr(p, ':');
    if (!p) return;
    p++;
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    if (*p != '"') return;
    p++;
    size_t j = 0;
    for (; *p && j + 1 < out_len; p++) {
        if (*p == '\\' && *(p + 1)) {
            p++;
            if (*p == 'n') out[j++] = '\n';
            else if (*p == 'r') out[j++] = '\r';
            else if (*p == 't') out[j++] = '\t';
            else out[j++] = *p;
        } else if (*p == '"') {
            break;
        } else {
            out[j++] = *p;
        }
    }
    out[j] = '\0';
}

static void extract_content_simple(const char *json, char *out, size_t out_len) {
    // Prefer choices[0].message.content / delta.content by scanning for content fields; last one wins for simple cases.
    out[0] = '\0';
    const char *needle = "\"content\"";
    const char *p = json;
    while ((p = strstr(p, needle)) != NULL) {
        char tmp[MAX_MESSAGE_LEN];
        extract_json_string_field(p, "content", tmp, sizeof(tmp));
        if (tmp[0]) snprintf(out, out_len, "%s", tmp);
        p += strlen(needle);
    }
}

bool net_chat_completion(AppState *app) {
    char user_esc[MAX_DRAFT_LEN * 2];
    char sys_esc[256];
    char model_esc[MAX_MODEL_LEN * 2];

    json_escape_into(app->draft, user_esc, sizeof(user_esc));
    json_escape_into("You are a helpful assistant running on a Nintendo 3DS client.", sys_esc, sizeof(sys_esc));
    json_escape_into(app->config.model, model_esc, sizeof(model_esc));

    char body[2048];
    snprintf(body, sizeof(body),
        "{\"model\":\"%s\",\"stream\":false,\"max_tokens\":%d,\"temperature\":%.2f,"
        "\"messages\":[{\"role\":\"system\",\"content\":\"%s\"},{\"role\":\"user\",\"content\":\"%s\"}]}",
        model_esc, app->config.max_tokens, app->config.temperature, sys_esc, user_esc);

    app_set_status(app, "sending...");
    if (!http_post_json(app, "/v1/chat/completions", body, g_http_buf, sizeof(g_http_buf))) {
        return false;
    }

    char content[MAX_MESSAGE_LEN];
    extract_content_simple(g_http_buf, content, sizeof(content));
    char model[MAX_MODEL_LEN];
    extract_json_string_field(g_http_buf, "model", model, sizeof(model));
    if (model[0]) snprintf(app->loaded_model, sizeof(app->loaded_model), "%s", model);

    if (content[0] == '\0') {
        snprintf(content, sizeof(content), "(no content parsed)\n%.120s", g_http_buf);
    }
    app_push_message(app, ROLE_ASSISTANT, content);
    app_set_status(app, "done");
    return true;
}
