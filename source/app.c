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
    snprintf(state->loaded_model, sizeof(state->loaded_model), "unknown");
    snprintf(state->config.system_prompt, sizeof(state->config.system_prompt),
             "You are a helpful assistant running on a Nintendo 3DS client.");
    state->config.stream = false;
    state->config.use_https = false;
    state->config.max_tokens = 256;
    state->config.temperature = 0.7f;
    state->settings_open = false;
    state->settings_index = 0;
    state->history_open = false;
    state->history_index = 0;
    state->history_count = 0;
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
    snprintf(state->error_code, sizeof(state->error_code), "APP");
    state->error_value = 0;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(state->error_line, sizeof(state->error_line), fmt, ap);
    va_end(ap);
    state->needs_redraw = true;
}

void app_set_error_code(AppState *state, const char *code, uint32_t value, const char *fmt, ...) {
    snprintf(state->error_code, sizeof(state->error_code), "%s", code ? code : "APP");
    state->error_value = value;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(state->error_line, sizeof(state->error_line), fmt, ap);
    va_end(ap);
    state->needs_redraw = true;
}

#ifndef APP_CHAT_LOG_PATH
#define APP_CHAT_LOG_PATH APP_LOG_PATH
#endif

void app_log_chat(const AppState *state, const char *role, const char *text) {
    (void)state;
    FILE *f = fopen(APP_CHAT_LOG_PATH, "a");
    if (!f) return;
    fprintf(f, "[%s] %s\n", role ? role : "?", text ? text : "");
    fclose(f);
}

void app_checkpoint(const AppState *state) {
    char temp_path[sizeof(APP_CHECKPOINT_PATH) + 5];
    snprintf(temp_path, sizeof(temp_path), "%s.tmp", APP_CHECKPOINT_PATH);
    FILE *f = fopen(temp_path, "w");
    if (!f) return;
    for (size_t i = 0; i < state->message_count; i++) {
        const ChatMessage *m = &state->messages[i];
        fprintf(f, "%d\t", (int)m->role);
        for (const unsigned char *p = (const unsigned char *)m->text; *p; p++) {
            if (*p == '\\' || *p == '\n' || *p == '\r' || *p == '\t') {
                fputc('\\', f);
                fputc(*p == '\n' ? 'n' : *p == '\r' ? 'r' : *p == '\t' ? 't' : '\\', f);
            } else {
                fputc(*p, f);
            }
        }
        fputc('\n', f);
    }
    fflush(f);
    fclose(f);
    remove(APP_CHECKPOINT_PATH);
    rename(temp_path, APP_CHECKPOINT_PATH);
}

static const char *role_name(ChatRole role) {
    switch (role) {
        case ROLE_USER: return "user";
        case ROLE_ASSISTANT: return "assistant";
        case ROLE_SYSTEM: return "system";
        case ROLE_STATUS: return "status";
        default: return "unknown";
    }
}

void app_push_message(AppState *state, ChatRole role, const char *text) {
    if (state->message_count < MAX_MESSAGES) {
        state->messages[state->message_count].role = role;
        snprintf(state->messages[state->message_count].text, MAX_MESSAGE_LEN, "%s", text);
        state->message_count++;
    } else {
        memmove(&state->messages[0], &state->messages[1], sizeof(ChatMessage) * (MAX_MESSAGES - 1));
        state->messages[MAX_MESSAGES - 1].role = role;
        snprintf(state->messages[MAX_MESSAGES - 1].text, MAX_MESSAGE_LEN, "%s", text);
    }
    if (text && text[0]) app_log_chat(state, role_name(role), text);
    state->needs_redraw = true;
}

void app_append_to_last(AppState *state, const char *text) {
    if (state->message_count == 0) return;
    ChatMessage *m = &state->messages[state->message_count - 1];
    size_t cur = strnlen(m->text, MAX_MESSAGE_LEN - 1);
    strncat(m->text, text, MAX_MESSAGE_LEN - 1 - cur);
    state->needs_redraw = true;
}

void app_history_save_current(AppState *state) {
    if (state->message_count == 0) return;
    if (state->history_count < HISTORY_COUNT) {
        memmove(&state->history[1], &state->history[0], sizeof(ConversationSnapshot) * state->history_count);
        state->history_count++;
    } else {
        memmove(&state->history[1], &state->history[0], sizeof(ConversationSnapshot) * (HISTORY_COUNT - 1));
    }
    ConversationSnapshot *snap = &state->history[0];
    memset(snap, 0, sizeof(*snap));
    snap->message_count = state->message_count;
    memcpy(snap->messages, state->messages, sizeof(ChatMessage) * state->message_count);
    const char *title = "Conversation";
    for (size_t i = 0; i < state->message_count; i++) {
        if (state->messages[i].role == ROLE_USER) { title = state->messages[i].text; break; }
    }
    snprintf(snap->title, sizeof(snap->title), "%.60s", title);
}

void app_history_load(AppState *state, size_t index) {
    if (index >= state->history_count) return;
    ConversationSnapshot *snap = &state->history[index];
    memset(state->messages, 0, sizeof(state->messages));
    memcpy(state->messages, snap->messages, sizeof(ChatMessage) * snap->message_count);
    state->message_count = snap->message_count;
    state->history_open = false;
    state->needs_redraw = true;
    app_set_status(state, "loaded history %u", (unsigned)(index + 1));
}
