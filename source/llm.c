#include "llm.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

void llm_json_escape(const char *src, char *dst, size_t dst_len) {
    size_t j = 0;
    if (!dst || dst_len == 0) return;
    dst[0] = '\0';
    for (size_t i = 0; src && src[i] && j + 6 < dst_len; i++) {
        unsigned char c = (unsigned char)src[i];
        if (c == '\\' || c == '"') {
            dst[j++] = '\\';
            dst[j++] = (char)c;
        } else if (c == '\n') { dst[j++]='\\'; dst[j++]='n'; }
        else if (c == '\r') { dst[j++]='\\'; dst[j++]='r'; }
        else if (c == '\t') { dst[j++]='\\'; dst[j++]='t'; }
        else if (c < 0x20) { continue; }
        else dst[j++] = (char)c;
    }
    dst[j] = '\0';
}

static void extract_json_string(const char *json, const char *field, char *out, size_t out_len) {
    out[0] = '\0';
    char needle[96];
    snprintf(needle, sizeof(needle), "\"%s\"", field);
    const char *p = strstr(json, needle);
    if (!p) return;
    p = strchr(p, ':');
    if (!p) return;
    p++;
    while (*p && isspace((unsigned char)*p)) p++;
    if (*p != '"') return;
    p++;
    size_t j = 0;
    for (; *p && j + 1 < out_len; p++) {
        if (*p == '\\' && *(p + 1)) {
            p++;
            if (*p == 'n') out[j++] = '\n';
            else if (*p == 'r') out[j++] = '\r';
            else if (*p == 't') out[j++] = '\t';
            else if (*p == '"') out[j++] = '"';
            else if (*p == '\\') out[j++] = '\\';
            else out[j++] = *p;
        } else if (*p == '"') break;
        else out[j++] = *p;
    }
    out[j] = '\0';
}

static int extract_json_int(const char *json, const char *field, int fallback) {
    char needle[96];
    snprintf(needle, sizeof(needle), "\"%s\"", field);
    const char *p = strstr(json, needle);
    if (!p) return fallback;
    p = strchr(p, ':');
    if (!p) return fallback;
    p++;
    while (*p && isspace((unsigned char)*p)) p++;
    if (!(*p == '-' || isdigit((unsigned char)*p))) return fallback;
    return atoi(p);
}

int llm_build_chat_request(const AppState *app, const char *user_text, char *out, size_t out_len) {
    char user_esc[MAX_DRAFT_LEN * 2];
    char sys_esc[256];
    char model_esc[MAX_MODEL_LEN * 2];
    const char *sys = app->config.system_prompt[0] ? app->config.system_prompt : "You are a helpful assistant.";
    llm_json_escape(user_text ? user_text : "", user_esc, sizeof(user_esc));
    llm_json_escape(sys, sys_esc, sizeof(sys_esc));
    llm_json_escape(app->config.model, model_esc, sizeof(model_esc));
    const char *stream_str = app->config.stream ? "true" : "false";
    int n = snprintf(out, out_len,
        "{\"model\":\"%s\",\"stream\":%s,\"max_tokens\":%d,\"temperature\":%.2f,"
        "\"messages\":[{\"role\":\"system\",\"content\":\"%s\"}",
        model_esc, stream_str, app->config.max_tokens, app->config.temperature, sys_esc);
    if (n < 0 || (size_t)n >= out_len) return n;
    size_t used = (size_t)n;

    // Include the most recent chat messages. The current user message is already
    // in AppState in the normal send path, so avoid adding it twice.
    bool current_in_history = app->message_count > 0 &&
        app->messages[app->message_count - 1].role == ROLE_USER &&
        strcmp(app->messages[app->message_count - 1].text, user_text ? user_text : "") == 0;
    size_t first = app->message_count;
    size_t included = 0;
    while (first > 0 && included < 5) {
        first--;
        if (app->messages[first].role == ROLE_USER || app->messages[first].role == ROLE_ASSISTANT)
            included++;
    }
    for (size_t i = first; i < app->message_count; i++) {
        const ChatMessage *m = &app->messages[i];
        const char *role = m->role == ROLE_USER ? "user" :
                           m->role == ROLE_ASSISTANT ? "assistant" : NULL;
        if (!role || (current_in_history && m->role == ROLE_USER &&
                      strcmp(m->text, user_text ? user_text : "") == 0)) continue;
        char escaped[MAX_MESSAGE_LEN * 6];
        llm_json_escape(m->text, escaped, sizeof(escaped));
        n = snprintf(out + used, out_len - used,
                     ",{\"role\":\"%s\",\"content\":\"%s\"}", role, escaped);
        if (n < 0 || (size_t)n >= out_len - used) return (int)(used + (n > 0 ? n : 0));
        used += (size_t)n;
    }
    if (!current_in_history) {
        n = snprintf(out + used, out_len - used,
                     ",{\"role\":\"user\",\"content\":\"%s\"}", user_esc);
        if (n < 0 || (size_t)n >= out_len - used) return (int)(used + (n > 0 ? n : 0));
        used += (size_t)n;
    }
    n = snprintf(out + used, out_len - used, "]}");
    if (n < 0 || (size_t)n >= out_len - used) return (int)(used + (n > 0 ? n : 0));
    return (int)(used + (size_t)n);
}

bool llm_parse_chat_response(const char *json, LlmResponse *out) {
    if (!json || !out) return false;
    memset(out, 0, sizeof(*out));
    extract_json_string(json, "model", out->model, sizeof(out->model));
    extract_json_string(json, "content", out->content, sizeof(out->content));
    extract_json_string(json, "message", out->error, sizeof(out->error)); // common error.message
    if (out->error[0] == '\0') extract_json_string(json, "error", out->error, sizeof(out->error));
    out->prompt_tokens = extract_json_int(json, "prompt_tokens", -1);
    out->completion_tokens = extract_json_int(json, "completion_tokens", -1);
    out->has_usage = (out->prompt_tokens >= 0 || out->completion_tokens >= 0);
    if (strstr(json, "\"error\"") && out->content[0] == '\0') return false;
    return out->content[0] != '\0' || out->model[0] != '\0';
}

bool llm_parse_models_response(const char *json, char out_models[][MAX_MODEL_LEN], size_t max_models, size_t *out_count) {
    if (out_count) *out_count = 0;
    if (!json || !out_models || max_models == 0) return false;
    const char *p = json;
    while ((p = strstr(p, "\"id\"")) != NULL && *out_count < max_models) {
        char id[MAX_MODEL_LEN] = {0};
        extract_json_string(p, "id", id, sizeof(id));
        if (id[0]) {
            snprintf(out_models[*out_count], MAX_MODEL_LEN, "%s", id);
            (*out_count)++;
        }
        p += 4;
    }
    return *out_count > 0;
}

size_t llm_sse_extract_content(const char *sse, char *out, size_t out_len, bool *done) {
    if (done) *done = false;
    if (!out || out_len == 0) return 0;
    out[0] = '\0';
    size_t written = 0;
    const char *p = sse;
    while (p && *p) {
        const char *line_end = strstr(p, "\n");
        size_t line_len = line_end ? (size_t)(line_end - p) : strlen(p);
        char line[2048];
        if (line_len >= sizeof(line)) line_len = sizeof(line) - 1;
        memcpy(line, p, line_len);
        line[line_len] = '\0';
        if (line_len > 0 && line[line_len-1] == '\r') line[line_len-1] = '\0';
        if (strncmp(line, "data:", 5) == 0) {
            const char *data = line + 5;
            while (*data == ' ') data++;
            if (strcmp(data, "[DONE]") == 0) { if (done) *done = true; break; }
            char chunk[MAX_MESSAGE_LEN];
            extract_json_string(data, "content", chunk, sizeof(chunk));
            if (chunk[0]) {
                size_t n = strnlen(chunk, sizeof(chunk));
                if (written + n + 1 < out_len) {
                    memcpy(out + written, chunk, n);
                    written += n;
                    out[written] = '\0';
                }
            }
        }
        if (!line_end) break;
        p = line_end + 1;
    }
    return written;
}

bool llm_validate_model_name(const char *model) {
    if (!model || !*model) return false;
    for (const unsigned char *p = (const unsigned char*)model; *p; p++) {
        if (*p < 32 || *p > 126) return false;
        if (*p == '"' || *p == '\\' || *p == '\n' || *p == '\r') return false;
    }
    return strlen(model) < MAX_MODEL_LEN;
}

bool llm_validate_host(const char *host) {
    if (!host || !*host) return false;
    for (const unsigned char *p = (const unsigned char*)host; *p; p++) {
        if (!(isalnum(*p) || *p=='.' || *p=='-' || *p=='_' || *p==':')) return false;
    }
    return strlen(host) < MAX_HOST_LEN;
}
