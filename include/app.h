#pragma once

#include <3ds.h>
#include <citro2d.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define APP_NAME "3dsLLM"
#define APP_CONFIG_DIR "sdmc:/3ds/3dsLLM"
#define APP_CONFIG_PATH APP_CONFIG_DIR "/config.json"
#define APP_LOG_PATH APP_CONFIG_DIR "/chat.log"
#define APP_CHECKPOINT_PATH APP_CONFIG_DIR "/checkpoint.txt"

#define MAX_MESSAGES 52
#define MAX_MESSAGE_LEN 768
#define MAX_DRAFT_LEN 512
#define MAX_MODEL_LEN 96
#define MAX_HOST_LEN 128
#define MAX_API_KEY_LEN 128
#define MAX_URL_LEN 256
#define MAX_RESPONSE_LEN 8192
#define MAX_REQUEST_LEN 49152
#define MAX_SSE_LINE_LEN 2048
#define MAX_SYSTEM_PROMPT_LEN 256
#define SETTINGS_ITEM_COUNT 11
#define HISTORY_COUNT 5
#define MAX_SERVER_MODELS 12

typedef enum {
    PROVIDER_OLLAMA = 0,
    PROVIDER_LMSTUDIO,
    PROVIDER_VLLM,
    PROVIDER_CUSTOM,
    PROVIDER_COUNT
} ProviderKind;

typedef struct {
    ProviderKind provider;
    char host[MAX_HOST_LEN];
    uint16_t port;
    char model[MAX_MODEL_LEN];
    char api_key[MAX_API_KEY_LEN];
    char system_prompt[MAX_SYSTEM_PROMPT_LEN];
    bool stream;
    bool use_https;
    int max_tokens;
    float temperature;
} AppConfig;

typedef enum {
    ROLE_SYSTEM = 0,
    ROLE_USER,
    ROLE_ASSISTANT,
    ROLE_STATUS
} ChatRole;

typedef struct {
    ChatRole role;
    char text[MAX_MESSAGE_LEN];
} ChatMessage;

typedef struct {
    char title[64];
    ChatMessage messages[MAX_MESSAGES];
    size_t message_count;
} ConversationSnapshot;

typedef struct {
    AppConfig config;
    ChatMessage messages[MAX_MESSAGES];
    size_t message_count;
    size_t conversation_scroll;
    ConversationSnapshot history[HISTORY_COUNT];
    size_t history_count;
    char draft[MAX_DRAFT_LEN];
    char status_line[160];
    char error_line[160];
    char error_code[16];
    uint32_t error_value;
    bool streaming;
    bool thinking;
    bool cancel_requested;
    bool needs_redraw;
    bool settings_open;
    bool about_open;
    int settings_index;
    bool history_open;
    int history_index;
    bool models_open;
    bool model_return_to_settings;
    char available_models[MAX_SERVER_MODELS][MAX_MODEL_LEN];
    size_t available_model_count;
    int model_index;
    int model_scroll;
    float tokens_per_sec;
    size_t total_tokens;
} AppState;

const char *provider_name(ProviderKind kind);
uint16_t provider_default_port(ProviderKind kind);
void app_state_init(AppState *state);
void app_set_status(AppState *state, const char *fmt, ...);
void app_set_error(AppState *state, const char *fmt, ...);
void app_set_error_code(AppState *state, const char *code, uint32_t value, const char *fmt, ...);
void app_push_message(AppState *state, ChatRole role, const char *text);
void app_append_to_last(AppState *state, const char *text);
void app_history_save_current(AppState *state);
void app_history_load(AppState *state, size_t index);
void app_log_chat(const AppState *state, const char *role, const char *text);
void app_checkpoint(const AppState *state);

