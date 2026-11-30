#pragma once
#include "app.h"
#include <stddef.h>
#include <stdbool.h>

typedef struct {
    char content[MAX_MESSAGE_LEN];
    char model[MAX_MODEL_LEN];
    char error[160];
    int prompt_tokens;
    int completion_tokens;
    bool has_usage;
} LlmResponse;

void llm_json_escape(const char *src, char *dst, size_t dst_len);
void llm_strip_non_ascii(char *text);
int llm_build_chat_request(const AppState *app, const char *user_text, char *out, size_t out_len);
bool llm_parse_chat_response(const char *json, LlmResponse *out);
bool llm_parse_models_response(const char *json, char out_models[][MAX_MODEL_LEN], size_t max_models, size_t *out_count);
size_t llm_sse_extract_content(const char *sse, char *out, size_t out_len, bool *done);
bool llm_validate_model_name(const char *model);
bool llm_validate_host(const char *host);
bool llm_parse_server_address(const char *address, char *host_out, size_t host_out_len,
                              uint16_t *port_out);
