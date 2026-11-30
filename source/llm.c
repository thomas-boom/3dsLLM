#include "llm.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#define JSMN_STATIC
#include "jsmn.h"

#define LLM_RESPONSE_TOKEN_COUNT 512
#define LLM_CONTEXT_MESSAGES 51
#define LLM_CONTEXT_CHARS 384
static jsmntok_t g_response_tokens[LLM_RESPONSE_TOKEN_COUNT];

void llm_strip_non_ascii(char *text) {
    if (!text) return;
    char *read = text, *write = text;
    while (*read) {
        unsigned char c = (unsigned char)*read++;
        if (c >= 0x20 && c <= 0x7E) *write++ = (char)c;
        else if (c == '\n' || c == '\t') *write++ = (char)c;
    }
    *write = '\0';
}

static int json_next_token(const jsmntok_t *tokens, int index, int count) {
    if (index < 0 || index >= count) return count;
    int next = index + 1;
    while (next < count && tokens[next].start < tokens[index].end) next++;
    return next;
}

static bool json_token_equals(const char *json, const jsmntok_t *token, const char *value) {
    size_t len = strlen(value);
    return token->type == JSMN_STRING && (size_t)(token->end - token->start) == len &&
           memcmp(json + token->start, value, len) == 0;
}

static int json_object_value(const char *json, const jsmntok_t *tokens, int count,
                             int object, const char *key) {
    if (object < 0 || object >= count || tokens[object].type != JSMN_OBJECT) return -1;
    int i = object + 1;
    while (i < count && tokens[i].start < tokens[object].end) {
        int value = i + 1;
        if (value >= count) return -1;
        if (json_token_equals(json, &tokens[i], key)) return value;
        i = json_next_token(tokens, value, count);
    }
    return -1;
}

static int json_array_first(const jsmntok_t *tokens, int count, int array) {
    if (array < 0 || array >= count || tokens[array].type != JSMN_ARRAY || tokens[array].size == 0)
        return -1;
    return array + 1;
}

static void json_copy_string(const char *json, const jsmntok_t *token,
                             char *out, size_t out_len) {
    if (!out || out_len == 0) return;
    out[0] = '\0';
    if (!token || token->type != JSMN_STRING) return;
    size_t j = 0;
    for (int i = token->start; i < token->end && j + 1 < out_len; i++) {
        char c = json[i];
        if (c == '\\' && i + 1 < token->end) {
            c = json[++i];
            if (c == 'n') c = '\n';
            else if (c == 'r') c = '\r';
            else if (c == 't') c = '\t';
            else if (c == 'b') c = '\b';
            else if (c == 'f') c = '\f';
            else if (c == 'u') {
                if (i + 4 >= token->end) break;
                unsigned int cp = 0;
                bool valid = true;
                for (int k = 0; k < 4; k++) {
                    char h = json[i + 1 + k];
                    unsigned int digit;
                    if (h >= '0' && h <= '9') digit = (unsigned int)(h - '0');
                    else if (h >= 'a' && h <= 'f') digit = (unsigned int)(h - 'a' + 10);
                    else if (h >= 'A' && h <= 'F') digit = (unsigned int)(h - 'A' + 10);
                    else { valid = false; break; }
                    cp = (cp << 4) | digit;
                }
                if (!valid) { out[j++] = '?'; i += 4; continue; }
                i += 4;
                if (cp >= 0xD800 && cp <= 0xDBFF && i + 6 < token->end &&
                    json[i + 1] == '\\' && json[i + 2] == 'u') {
                    unsigned int low = 0;
                    bool low_valid = true;
                    for (int k = 0; k < 4; k++) {
                        char h = json[i + 3 + k];
                        unsigned int digit;
                        if (h >= '0' && h <= '9') digit = (unsigned int)(h - '0');
                        else if (h >= 'a' && h <= 'f') digit = (unsigned int)(h - 'a' + 10);
                        else if (h >= 'A' && h <= 'F') digit = (unsigned int)(h - 'A' + 10);
                        else { low_valid = false; break; }
                        low = (low << 4) | digit;
                    }
                    if (low_valid && low >= 0xDC00 && low <= 0xDFFF) {
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                        i += 6;
                    }
                }
                if (cp >= 0xD800 && cp <= 0xDFFF) cp = '?';
                if (cp <= 0x7F && j + 1 < out_len) out[j++] = (char)cp;
                else if (cp <= 0x7FF && j + 2 < out_len) {
                    out[j++] = (char)(0xC0 | (cp >> 6));
                    out[j++] = (char)(0x80 | (cp & 0x3F));
                } else if (cp <= 0xFFFF && j + 3 < out_len) {
                    out[j++] = (char)(0xE0 | (cp >> 12));
                    out[j++] = (char)(0x80 | ((cp >> 6) & 0x3F));
                    out[j++] = (char)(0x80 | (cp & 0x3F));
                } else if (cp <= 0x10FFFF && j + 4 < out_len) {
                    out[j++] = (char)(0xF0 | (cp >> 18));
                    out[j++] = (char)(0x80 | ((cp >> 12) & 0x3F));
                    out[j++] = (char)(0x80 | ((cp >> 6) & 0x3F));
                    out[j++] = (char)(0x80 | (cp & 0x3F));
                }
                continue;
            }
        }
        out[j++] = c;
    }
    out[j] = '\0';
}

static bool json_copy_content(const char *json, const jsmntok_t *tokens, int count,
                              int content, char *out, size_t out_len) {
    if (content < 0 || content >= count || out_len == 0) return false;
    if (tokens[content].type == JSMN_STRING) {
        json_copy_string(json, &tokens[content], out, out_len);
        return out[0] != '\0';
    }
    if (tokens[content].type != JSMN_ARRAY) return false;

    size_t used = 0;
    int i = content + 1;
    while (i < count && tokens[i].start < tokens[content].end && used + 1 < out_len) {
        int text = i;
        if (tokens[i].type == JSMN_OBJECT) {
            int type = json_object_value(json, tokens, count, i, "type");
            int value = json_object_value(json, tokens, count, i, "text");
            if (type >= 0 && json_token_equals(json, &tokens[type], "text") &&
                value >= 0 && tokens[value].type == JSMN_STRING) text = value;
            else { i = json_next_token(tokens, i, count); continue; }
        }
        if (tokens[text].type == JSMN_STRING) {
            char part[MAX_MESSAGE_LEN];
            json_copy_string(json, &tokens[text], part, sizeof(part));
            size_t len = strnlen(part, sizeof(part));
            if (len > out_len - used - 1) len = out_len - used - 1;
            memcpy(out + used, part, len);
            used += len;
            out[used] = '\0';
        }
        i = json_next_token(tokens, i, count);
    }
    return used > 0;
}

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
    char user_esc[MAX_DRAFT_LEN * 6];
    char sys_esc[MAX_SYSTEM_PROMPT_LEN * 6];
    char model_esc[MAX_MODEL_LEN * 6];
    const char *sys = app->config.system_prompt[0] ? app->config.system_prompt :
        "You're a pocket-sized 3DS AI: be playful, clear, and brief (usually under 60 words). Use plain ASCII only; never use emojis or decorative symbols.";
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
    while (first > 0 && included < LLM_CONTEXT_MESSAGES) {
        first--;
        if (app->messages[first].role == ROLE_USER || app->messages[first].role == ROLE_ASSISTANT)
            included++;
    }
    for (size_t i = first; i < app->message_count; i++) {
        const ChatMessage *m = &app->messages[i];
        const char *role = m->role == ROLE_USER ? "user" :
                           m->role == ROLE_ASSISTANT ? "assistant" : NULL;
        if (!role) continue;
        char context[MAX_MESSAGE_LEN];
        const char *context_text = m->text;
        size_t context_len = strnlen(context_text, MAX_MESSAGE_LEN - 1);
        if (context_len > LLM_CONTEXT_CHARS) {
            if (m->role == ROLE_ASSISTANT) {
                context_text += context_len - LLM_CONTEXT_CHARS;
                while (((unsigned char)*context_text & 0xC0) == 0x80) context_text++;
                context_len = strnlen(context_text, MAX_MESSAGE_LEN - 1);
            } else {
                context_len = LLM_CONTEXT_CHARS;
                while (context_len > 0 &&
                       (((unsigned char)m->text[context_len] & 0xC0) == 0x80)) context_len--;
            }
            memcpy(context, context_text, context_len);
            context[context_len] = '\0';
            context_text = context;
        }
        char escaped[MAX_MESSAGE_LEN * 6];
        llm_json_escape(context_text, escaped, sizeof(escaped));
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
    jsmn_parser parser;
    jsmn_init(&parser);
    int token_count = jsmn_parse(&parser, json, strlen(json), g_response_tokens,
                                 LLM_RESPONSE_TOKEN_COUNT);
    if (token_count > 0 && g_response_tokens[0].type == JSMN_OBJECT) {
        int model = json_object_value(json, g_response_tokens, token_count, 0, "model");
        if (model >= 0) json_copy_string(json, &g_response_tokens[model], out->model, sizeof(out->model));

        int choices = json_object_value(json, g_response_tokens, token_count, 0, "choices");
        int choice = json_array_first(g_response_tokens, token_count, choices);
        int message = json_object_value(json, g_response_tokens, token_count, choice, "message");
        int content = json_object_value(json, g_response_tokens, token_count, message, "content");
        bool has_content = json_copy_content(json, g_response_tokens, token_count,
                                             content, out->content, sizeof(out->content));
        if (!has_content || !out->content[0]) {
            int text = json_object_value(json, g_response_tokens, token_count, choice, "text");
            json_copy_content(json, g_response_tokens, token_count, text,
                              out->content, sizeof(out->content));
        }

        int error = json_object_value(json, g_response_tokens, token_count, 0, "error");
        if (error >= 0) {
            if (g_response_tokens[error].type == JSMN_OBJECT) {
                int message_error = json_object_value(json, g_response_tokens, token_count,
                                                     error, "message");
                if (message_error >= 0)
                    json_copy_string(json, &g_response_tokens[message_error], out->error, sizeof(out->error));
            } else {
                json_copy_string(json, &g_response_tokens[error], out->error, sizeof(out->error));
            }
        }
    }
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
            char chunk[MAX_MESSAGE_LEN] = {0};
            jsmn_parser parser;
            jsmn_init(&parser);
            int token_count = jsmn_parse(&parser, data, strlen(data), g_response_tokens,
                                         LLM_RESPONSE_TOKEN_COUNT);
            if (token_count > 0 && g_response_tokens[0].type == JSMN_OBJECT) {
                int choices = json_object_value(data, g_response_tokens, token_count, 0, "choices");
                int choice = json_array_first(g_response_tokens, token_count, choices);
                int delta = json_object_value(data, g_response_tokens, token_count, choice, "delta");
                int content = json_object_value(data, g_response_tokens, token_count, delta, "content");
                if (content < 0) {
                    int message = json_object_value(data, g_response_tokens, token_count, choice, "message");
                    content = json_object_value(data, g_response_tokens, token_count, message, "content");
                }
                json_copy_content(data, g_response_tokens, token_count, content, chunk, sizeof(chunk));
            }
            if (chunk[0]) {
                size_t n = strnlen(chunk, sizeof(chunk));
                size_t available = out_len - written - 1;
                if (n > available) n = available;
                if (n) memcpy(out + written, chunk, n);
                written += n;
                out[written] = '\0';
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

bool llm_parse_server_address(const char *address, char *host_out, size_t host_out_len,
                              uint16_t *port_out) {
    if (!address || !host_out || host_out_len == 0 || !port_out) return false;
    host_out[0] = '\0';
    const char *colon = strrchr(address, ':');
    if (!colon || colon == address || !colon[1]) return false;
    size_t host_len = (size_t)(colon - address);
    if (host_len >= host_out_len || host_len >= MAX_HOST_LEN) return false;
    for (const char *p = address; p < colon; p++)
        if (isspace((unsigned char)*p) || *p == '/' || *p == '\\') return false;
    char host[MAX_HOST_LEN];
    memcpy(host, address, host_len);
    host[host_len] = '\0';
    if (!llm_validate_host(host)) return false;
    unsigned long port = 0;
    for (const char *p = colon + 1; *p; p++) {
        if (!isdigit((unsigned char)*p)) return false;
        port = port * 10 + (unsigned long)(*p - '0');
        if (port > 65535) return false;
    }
    if (port == 0) return false;
    memcpy(host_out, host, host_len + 1);
    *port_out = (uint16_t)port;
    return true;
}
