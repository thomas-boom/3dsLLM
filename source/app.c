#include "app.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

const char *provider_name(ProviderKind kind) {
    switch (kind) {
        case PROVIDER_OLLAMA: return "Ollama";
        case PROVIDER_LMSTUDIO: return "LM Studio";
        case PROVIDER_VLLM: return "vLLM";
        case PROVIDER_CUSTOM: return "Custom";
        default: return "Unknown";
    }
}

uint16_t provider_default_port(ProviderKind kind) {
    switch (kind) {
        case PROVIDER_OLLAMA: return 11434;
        case PROVIDER_LMSTUDIO: return 1234;
        case PROVIDER_VLLM: return 8000;
        default: return 11434;
    }
}

void app_state_init(AppState *state) {
    memset(state, 0, sizeof(*state));
    state->config.provider = PROVIDER_OLLAMA;
    snprintf(state->config.host, sizeof(state->config.host), "192.168.1.50");
    state->config.port = provider_default_port(PROVIDER_OLLAMA);
    snprintf(state->config.model, sizeof(state->config.model), "llama3.2:latest");
    state->config.stream = false;
    state->config.max_tokens = 256;
    state->config.temperature = 0.7f;
    state->message_count = 0;
    snprintf(state->status_line, sizeof(state->status_line), "init");
    state->needs_redraw = true;
}

void app_set_status(AppState *state, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(state->status_line, sizeof(state->status_line), fmt, ap);
    va_end(ap);
    state->needs_redraw = true;
}

void app_set_error(AppState *state, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(state->error_line, sizeof(state->error_line), fmt, ap);
    va_end(ap);
    state->needs_redraw = true;
}

void app_push_message(AppState *state, ChatRole role, const char *text) {
    if (state->message_count < MAX_MESSAGES) {
        state->messages[state->message_count].role = role;
        snprintf(state->messages[state->message_count].text, MAX_MESSAGE_LEN, "%s", text);
        state->message_count++;
    } else {
        // Drop oldest, shift up
        memmove(&state->messages[0], &state->messages[1], sizeof(ChatMessage) * (MAX_MESSAGES - 1));
        state->messages[MAX_MESSAGES - 1].role = role;
        snprintf(state->messages[MAX_MESSAGES - 1].text, MAX_MESSAGE_LEN, "%s", text);
    }
    state->needs_redraw = true;
}

void app_append_to_last(AppState *state, const char *text) {
    if (state->message_count == 0) return;
    ChatMessage *m = &state->messages[state->message_count - 1];
    size_t cur = strnlen(m->text, MAX_MESSAGE_LEN - 1);
    strncat(m->text, text, MAX_MESSAGE_LEN - 1 - cur);
    state->needs_redraw = true;
}
