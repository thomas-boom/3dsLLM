#include "app.h"
#include "config.h"
#include "net.h"
#include "ui.h"
#include "llm.h"

#include <stdio.h>
#include <string.h>

typedef struct {
    Thread thread;
    AppState worker_state;
    char fetched_models[MAX_SERVER_MODELS][MAX_MODEL_LEN];
    size_t fetched_model_count;
    u64 started_ticks;
    bool models_request;
    bool models_ok;
    bool running;
    bool watchdog_fired;
} NetworkJob;

static AppState app;
static Ui ui;
static NetworkJob network_job;
static ChatMessage history_selection_buffer[MAX_MESSAGES];
static aptHookCookie checkpoint_hook;
static bool network_ready;

static void network_worker(void *arg) {
    NetworkJob *job = (NetworkJob *)arg;
    if (job->models_request) {
        job->models_ok = net_fetch_models(&job->worker_state, job->fetched_models,
                                          MAX_SERVER_MODELS, &job->fetched_model_count);
    } else {
        net_chat_completion(&job->worker_state);
    }
}

static void checkpoint_on_power_event(APT_HookType event, void *param) {
    if (event == APTHOOK_ONSUSPEND || event == APTHOOK_ONSLEEP || event == APTHOOK_ONEXIT) {
        AppState *state = (AppState *)param;
        app_checkpoint(state);
        config_save(state);
    }
}

static bool start_chat_request(AppState *state) {
    if (network_job.running) return false;
    memcpy(&network_job.worker_state, state, sizeof(*state));
    network_job.worker_state.cancel_requested = false;
    network_job.models_request = false;
    network_job.started_ticks = svcGetSystemTick();
    network_job.watchdog_fired = false;
    network_job.thread = threadCreate(network_worker, &network_job, 0x10000, 0x30, -2, false);
    if (!network_job.thread) {
        app_set_error(state, "network thread unavailable");
        return false;
    }
    network_job.running = true;
    state->thinking = true;
    app_set_status(state, "connecting...");
    return true;
}

static void finish_chat_request(AppState *state) {
    if (!network_job.running || threadJoin(network_job.thread, 0) != 0) return;
    threadFree(network_job.thread);
    network_job.thread = NULL;
    network_job.running = false;
    state->thinking = false;

    AppState *result = &network_job.worker_state;
    if (network_job.models_request) {
        state->available_model_count = 0;
        if (network_job.models_ok) {
            state->available_model_count = network_job.fetched_model_count;
            memcpy(state->available_models, network_job.fetched_models,
                   sizeof(state->available_models));
            state->model_index = 0;
            for (size_t i = 0; i < state->available_model_count; i++) {
                if (strcmp(state->available_models[i], state->config.model) == 0) {
                    state->model_index = (int)i;
                    break;
                }
            }
            state->model_scroll = 0;
            state->error_line[0] = '\0';
            app_set_status(state, "discovered %u models", (unsigned)state->available_model_count);
        } else {
            if (network_job.watchdog_fired) {
                app_set_error_code(state, "NET_WATCHDOG", 60, "model discovery timed out");
            } else if (result->error_line[0]) {
                snprintf(state->error_line, sizeof(state->error_line), "%s", result->error_line);
                snprintf(state->error_code, sizeof(state->error_code), "%s", result->error_code);
                state->error_value = result->error_value;
            } else {
                app_set_error_code(state, "MODEL_FETCH", 0, "no models returned; verify server IP and port");
            }
            app_set_status(state, "model discovery failed");
        }
        network_job.models_request = false;
        state->needs_redraw = true;
        return;
    }
    if (result->message_count > 0) {
        ChatMessage *last = &result->messages[result->message_count - 1];
        if (last->role == ROLE_ASSISTANT) {
            state->conversation_scroll = 0;
            if (state->message_count < MAX_MESSAGES) {
                state->messages[state->message_count++] = *last;
            } else {
                memmove(&state->messages[0], &state->messages[1],
                        sizeof(ChatMessage) * (MAX_MESSAGES - 1));
                state->messages[MAX_MESSAGES - 1] = *last;
            }
        }
    }
    if (result->error_line[0])
        snprintf(state->error_line, sizeof(state->error_line), "%s", result->error_line);
    if (result->error_code[0])
        snprintf(state->error_code, sizeof(state->error_code), "%s", result->error_code);
    state->error_value = result->error_value;
    if (network_job.watchdog_fired) {
        app_set_error_code(state, "NET_WATCHDOG", 60, "request timed out");
        app_set_status(state, "network watchdog stopped request");
    } else {
        snprintf(state->status_line, sizeof(state->status_line), "%s", result->status_line);
    }
    state->needs_redraw = true;
}

static bool is_new_3ds(void) {
    bool is_n3ds = false;
    APT_CheckNew3DS(&is_n3ds);
    return is_n3ds;
}

static bool discover_models(AppState *app, bool open_picker) {
    if (!network_ready) {
        app_set_error(app, "network is unavailable");
        return false;
    }
    if (network_job.running) {
        app_set_status(app, "network request already running");
        return false;
    }
    if (open_picker) {
        if (!app->models_open) app->model_return_to_settings = app->settings_open;
        app->models_open = true;
        app->settings_open = true;
        app->available_model_count = 0;
    }
    memcpy(&network_job.worker_state, app, sizeof(*app));
    network_job.worker_state.cancel_requested = false;
    network_job.models_request = true;
    network_job.models_ok = false;
    network_job.fetched_model_count = 0;
    network_job.started_ticks = svcGetSystemTick();
    network_job.watchdog_fired = false;
    network_job.thread = threadCreate(network_worker, &network_job, 0x10000, 0x30, -2, false);
    if (!network_job.thread) {
        network_job.models_request = false;
        app_set_error_code(app, "MODEL_THREAD", 0, "could not start model discovery");
        return false;
    }
    network_job.running = true;
    app->thinking = false;
    app_set_status(app, "discovering models...");
    return true;
}

static void choose_model(AppState *app, int index) {
    if (index < 0 || (size_t)index >= app->available_model_count) return;
    snprintf(app->config.model, sizeof(app->config.model), "%s", app->available_models[index]);
    config_save(app);
    app->models_open = false;
    app->settings_open = app->model_return_to_settings;
    app_set_status(app, "model: %s", app->config.model);
}

static void open_model_picker(AppState *app) {
    if (app->available_model_count > 0) {
        app->model_return_to_settings = app->settings_open;
        app->model_index = 0;
        for (size_t i = 0; i < app->available_model_count; i++) {
            if (strcmp(app->available_models[i], app->config.model) == 0) {
                app->model_index = (int)i;
                break;
            }
        }
        app->model_scroll = 0;
        app->models_open = true;
        app->settings_open = true;
        return;
    }
    discover_models(app, true);
}

static void do_send(AppState *app) {
    if (app->draft[0] == '\0') {
        app_set_error(app, "draft is empty");
        return;
    }
    // Save current conversation before first message of a fresh session? No: save before clearing/new chat.
    app_push_message(app, ROLE_USER, app->draft);
    app->error_line[0] = '\0';
    app_set_status(app, "requesting...");
    if (!start_chat_request(app) && app->error_line[0] == '\0') app_set_error(app, "request failed");
    app->draft[0] = '\0';
}

static void edit_draft(AppState *app) {
    char out[MAX_DRAFT_LEN];
    snprintf(out, sizeof(out), "%s", app->draft);
    if (ui_prompt_text(&ui, "Type prompt", out, out, sizeof(out))) {
        snprintf(app->draft, sizeof(app->draft), "%s", out);
        app->needs_redraw = true;
    }
}

static void clear_chat(AppState *app) {
    if (app->message_count > 0) app_history_save_current(app);
    memset(app->messages, 0, sizeof(app->messages));
    app->message_count = 0;
    app->conversation_scroll = 0;
    app->draft[0] = '\0';
    app_set_status(app, "new chat");
}

static void select_history(AppState *app, size_t index) {
    if (index >= app->history_count) return;
    const ConversationSnapshot *selected = &app->history[index];
    size_t selected_count = selected->message_count;
    if (selected_count > MAX_MESSAGES) selected_count = MAX_MESSAGES;
    memcpy(history_selection_buffer, selected->messages, sizeof(ChatMessage) * selected_count);
    if (app->message_count > 0) app_history_save_current(app);
    memset(app->messages, 0, sizeof(app->messages));
    app->message_count = selected_count;
    memcpy(app->messages, history_selection_buffer, sizeof(ChatMessage) * app->message_count);
    app->conversation_scroll = 0;
    app->history_open = false;
    app_set_status(app, "loaded conversation");
}

static void do_edit_server(AppState *app) {
    char tmp[MAX_HOST_LEN + 8];
    char host[MAX_HOST_LEN];
    uint16_t port;
    if (app->config.host[0])
        snprintf(tmp, sizeof(tmp), "%s:%u", app->config.host, (unsigned)app->config.port);
    else
        tmp[0] = '\0';
    if (ui_prompt_text(&ui, "Use IP:port, e.g. 192.168.1.20:11434", tmp, tmp, sizeof(tmp))) {
        if (!llm_parse_server_address(tmp, host, sizeof(host), &port)) {
            app_set_error(app, "enter IP:port, e.g. 192.168.1.20:11434");
            return;
        }
        snprintf(app->config.host, sizeof(app->config.host), "%s", host);
        app->config.port = port;
        config_save(app);
        discover_models(app, true);
    }
}

static void do_edit_model(AppState *app) {
    char tmp[MAX_MODEL_LEN];
    snprintf(tmp, sizeof(tmp), "%s", app->config.model);
    if (ui_prompt_text(&ui, "Model name (blank=fetch list)", tmp, tmp, sizeof(tmp))) {
        if (tmp[0] == '\0') { app_set_error(app, "model is empty"); return; }
        if (!llm_validate_model_name(tmp)) { app_set_error(app, "invalid model name"); return; }
        snprintf(app->config.model, sizeof(app->config.model), "%s", tmp);
        config_save(app);
        app->models_open = false;
        app->settings_open = app->model_return_to_settings;
        app_set_status(app, "model updated");
    }
}

static void open_history(AppState *app) {
    app->history_open = true;
    app->history_index = 0;
    app_set_status(app, "history");
}

static void settings_edit(AppState *app) {
    switch (app->settings_index) {
        case 0:
            do_edit_server(app);
            break;
        case 1:
            open_model_picker(app);
            break;
        case 2: {
            char tmp[MAX_API_KEY_LEN];
            snprintf(tmp, sizeof(tmp), "%s", app->config.api_key);
            if (ui_prompt_text(&ui, "API key (optional)", tmp, tmp, sizeof(tmp))) {
                snprintf(app->config.api_key, sizeof(app->config.api_key), "%s", tmp);
                config_save(app);
                app_set_status(app, "api key updated");
            }
            break;
        }
        case 3: {
            char tmp[MAX_SYSTEM_PROMPT_LEN];
            snprintf(tmp, sizeof(tmp), "%s", app->config.system_prompt);
            if (ui_prompt_text(&ui, "System prompt", tmp, tmp, sizeof(tmp))) {
                snprintf(app->config.system_prompt, sizeof(app->config.system_prompt), "%s", tmp);
                config_save(app);
                app_set_status(app, "system prompt updated");
            }
            break;
        }
        case 4:
            app->config.stream = !app->config.stream;
            config_save(app);
            app_set_status(app, "stream: %s", app->config.stream ? "on" : "off");
            break;
        case 5:
            app->config.use_https = !app->config.use_https;
            config_save(app);
            app_set_status(app, "HTTPS: %s (may need certs)", app->config.use_https ? "on" : "off");
            break;
        case 6: {
            int v = app->config.max_tokens;
            if (ui_prompt_int(&ui, "Max tokens (16-2048)", v, 16, 2048, &v)) {
                app->config.max_tokens = v;
                config_save(app);
                app_set_status(app, "max tokens updated");
            }
            break;
        }
        case 7: {
            float t = app->config.temperature;
            if (ui_prompt_float(&ui, "Temperature (0.0-2.0)", t, 0.0f, 2.0f, &t)) {
                app->config.temperature = t;
                config_save(app);
                app_set_status(app, "temperature updated");
            }
            break;
        }
        case 8:
            app->settings_open = false;
            app->about_open = false;
            open_history(app);
            break;
        case 9:
            app->about_open = true;
            app_set_status(app, "about 3dsLLM");
            break;
        case 10:
            app->settings_open = false;
            app->about_open = false;
            app_set_status(app, "settings closed");
            break;
        default:
            break;
    }
}

int main(int argc, char *argv[]) {
    (void)argc; (void)argv;
    app_state_init(&app);
    if (!ui_init(&ui)) {
        return 1;
    }

    ui_draw_splash(&ui, "Loading settings...", 18);
    gspWaitForVBlank();
    config_load(&app);
    aptHook(&checkpoint_hook, checkpoint_on_power_event, &app);
    ui_draw_splash(&ui, "Checking system...", 48);
    gspWaitForVBlank();

    if (!is_new_3ds()) {
        app_push_message(&app, ROLE_STATUS, "Warning: This CIA targets New 3DS 124MB mode. Continuing in limited mode.");
    }

    ui_draw_splash(&ui, "Starting network...", 72);
    gspWaitForVBlank();
    bool net_ok = net_init(&app);
    network_ready = net_ok;
    if (!net_ok) {
        app_set_error(&app, "net init failed - Wi-Fi off?");
    }

    app_set_status(&app, net_ok ? "net ready" : "offline");
    ui_draw_splash(&ui, "Ready", 100);
    for (int i = 0; i < 24 && aptMainLoop(); i++) gspWaitForVBlank();
    u64 last_checkpoint = svcGetSystemTick();

    while (aptMainLoop()) {
        u64 now = svcGetSystemTick();
        if (now - last_checkpoint >= 30ULL * SYSCLOCK_ARM11) {
            app_checkpoint(&app);
            last_checkpoint = now;
        }
        finish_chat_request(&app);
        if (network_job.running) {
            u64 now = svcGetSystemTick();
            u64 progress = net_last_progress_ticks();
            bool received_data = progress > network_job.started_ticks;
            u64 reference = received_data ? progress : network_job.started_ticks;
            u64 limit = (received_data ? 30ULL : 60ULL) * SYSCLOCK_ARM11;
            if (now - reference > limit) {
                network_job.watchdog_fired = true;
                __atomic_store_n(&network_job.worker_state.cancel_requested, true, __ATOMIC_RELEASE);
                net_cancel_active();
                app_set_status(&app, "network timeout; stopping...");
            }
        }
        hidScanInput();
        u32 kDown = hidKeysDown();
        bool touched = (kDown & KEY_TOUCH) != 0;
        touchPosition touch;
        if (touched) hidTouchRead(&touch);

        if (kDown & KEY_START) {
            if (app.models_open) {
                app.models_open = false;
                app.settings_open = app.model_return_to_settings;
                continue;
            }
            if (app.history_open) { app.history_open = false; app_set_status(&app, "history closed"); ui_draw(&ui, &app); continue; }
            if (network_job.running) {
                __atomic_store_n(&network_job.worker_state.cancel_requested, true, __ATOMIC_RELEASE);
                net_cancel_active();
                app_set_status(&app, "stopping request...");
                continue;
            }
            app_history_save_current(&app);
            break;
        }

        if (network_job.running) {
            bool touch_model_back = network_job.models_request && touched &&
                                    touch.px >= 218 && touch.py >= 197 && touch.py < 222;
            if ((kDown & KEY_B) ||
                (touched && touch.px >= 216 && touch.px < 312 && touch.py >= 124 && touch.py < 152) ||
                touch_model_back) {
                __atomic_store_n(&network_job.worker_state.cancel_requested, true, __ATOMIC_RELEASE);
                net_cancel_active();
                if (touch_model_back) {
                    app.models_open = false;
                    app.settings_open = app.model_return_to_settings;
                }
                app_set_status(&app, "stopping request...");
            }
            ui_draw(&ui, &app);
            continue;
        }

        if (app.settings_open) {
            if (app.about_open) {
                if (kDown & (KEY_A | KEY_B | KEY_SELECT)) app.about_open = false;
                if (touched && touch.py >= 190 && touch.px >= 210) app.about_open = false;
                ui_draw(&ui, &app);
                continue;
            }
            if (app.models_open) {
                if (app.available_model_count > 0) {
                    if (kDown & KEY_DOWN) app.model_index = (app.model_index + 1) % (int)app.available_model_count;
                    if (kDown & KEY_UP) app.model_index = (app.model_index + (int)app.available_model_count - 1) % (int)app.available_model_count;
                    if (app.model_index < app.model_scroll) app.model_scroll = app.model_index;
                    if (app.model_index >= app.model_scroll + 6) app.model_scroll = app.model_index - 5;
                    if (kDown & KEY_A) choose_model(&app, app.model_index);
                }
                if (touched && touch.py >= 27 && touch.py < 190 && app.available_model_count > 0) {
                    int row = (touch.py - 27) / 27;
                    int index = app.model_scroll + row;
                    if (row >= 0 && row < 6 && (size_t)index < app.available_model_count)
                        choose_model(&app, index);
                } else if (touched && touch.py >= 197 && touch.py < 222) {
                    if (touch.px < 108) discover_models(&app, true);
                    else if (touch.px < 214) do_edit_model(&app);
                    else {
                        app.models_open = false;
                        app.settings_open = app.model_return_to_settings;
                    }
                }
                if (kDown & KEY_Y) do_edit_model(&app);
                if (kDown & KEY_B) {
                    app.models_open = false;
                    app.settings_open = app.model_return_to_settings;
                    app_set_status(&app, "model selection closed");
                }
                ui_draw(&ui, &app);
                continue;
            }
            if (kDown & KEY_DOWN) {
                app.settings_index = (app.settings_index + 1) % SETTINGS_ITEM_COUNT;
                app.needs_redraw = true;
            }
            if (kDown & KEY_UP) {
                app.settings_index = (app.settings_index + SETTINGS_ITEM_COUNT - 1) % SETTINGS_ITEM_COUNT;
                app.needs_redraw = true;
            }
            if (kDown & KEY_A) settings_edit(&app);
            if (touched && touch.py >= 26 && touch.py < 220) {
                int index = (touch.py - 27) / 16;
                if (index >= 0 && index < SETTINGS_ITEM_COUNT) {
                    app.settings_index = index;
                    settings_edit(&app);
                }
            }
            if (kDown & KEY_B || kDown & KEY_SELECT) {
                app.settings_open = false;
                app.about_open = false;
                app_set_status(&app, "settings closed");
            }
            ui_draw(&ui, &app);
            continue;
        }

        if (app.history_open) {
            if (app.history_count > 0) {
                if (kDown & KEY_DOWN) {
                    app.history_index = (app.history_index + 1) % (int)app.history_count;
                    app.needs_redraw = true;
                }
                if (kDown & KEY_UP) {
                    app.history_index = (app.history_index + (int)app.history_count - 1) % (int)app.history_count;
                    app.needs_redraw = true;
                }
                if (kDown & KEY_A) {
                    select_history(&app, (size_t)app.history_index);
                }
                if (touched && touch.py >= 28 && touch.py < 204) {
                    int index = (touch.py - 28) / 34;
                    if (index >= 0 && (size_t)index < app.history_count) {
                        app.history_index = index;
                        select_history(&app, (size_t)index);
                    }
                }
            }
            if (touched && touch.py >= 197 && touch.py < 222 && touch.px >= 220) {
                app.history_open = false;
                app_set_status(&app, "history closed");
            }
            if (kDown & KEY_B) {
                app.history_open = false;
                app_set_status(&app, "history closed");
            }
            ui_draw(&ui, &app);
            continue;
        }

        if (kDown & KEY_A) {
            edit_draft(&app);
        }

        if (kDown & KEY_Y) do_send(&app);

        if (kDown & KEY_X) {
            clear_chat(&app);
        }

        if (kDown & KEY_B) {
            app.cancel_requested = true;
            app_set_status(&app, "cancel requested");
        }

        if (touched) {
            if (touch.py >= 28 && touch.py < 114) {
                edit_draft(&app);
            } else if (touch.py >= 124 && touch.py < 152 && touch.px >= 8 && touch.px < 104) {
                do_send(&app);
            } else if (touch.py >= 124 && touch.py < 152 && touch.px >= 112 && touch.px < 208) {
                clear_chat(&app);
            } else if (touch.py >= 124 && touch.py < 152 && touch.px >= 216 && touch.px < 312) {
                app.cancel_requested = true;
                app_set_status(&app, "cancel requested");
            } else if (touch.py >= 156 && touch.py < 184 && touch.px < 156) {
                open_model_picker(&app);
            } else if (touch.py >= 156 && touch.py < 184 && touch.px >= 164) {
                open_history(&app);
            } else if (touch.py < 22 && touch.px >= 184 && touch.px < 268) {
                clear_chat(&app);
            } else if (touch.py < 22 && touch.px >= 280) {
                app.settings_open = true;
                app.settings_index = 0;
                app_set_status(&app, "settings");
            }
        }

        size_t max_conversation_scroll = ui_conversation_max_scroll(&app);
        if ((kDown & KEY_L) && app.conversation_scroll < max_conversation_scroll) {
            size_t next = app.conversation_scroll + 3;
            app.conversation_scroll = next > max_conversation_scroll ? max_conversation_scroll : next;
            app.needs_redraw = true;
        }
        if ((kDown & KEY_R) && app.conversation_scroll > 0) {
            app.conversation_scroll = app.conversation_scroll > 3 ? app.conversation_scroll - 3 : 0;
            app.needs_redraw = true;
        }
        if (kDown & KEY_SELECT) {
            app.settings_open = true;
            app.settings_index = 0;
            app_set_status(&app, "settings");
        }

        // START doubles as History when not in history view? We used START for exit above.
        // Use touch/button hint: also allow R+L? Keep simple: add KEY_ZL not on all models; use KEY_TOUCH? No.
        // Add History on KEY_START long-press is complex; instead open with KEY_DUP/KEY_LEFT? Simpler: use touch area.
        if (kDown & KEY_DRIGHT) open_history(&app); // temporary convenient shortcut; also shown in UI

        ui_draw(&ui, &app);
    }

    if (network_job.running) {
        __atomic_store_n(&network_job.worker_state.cancel_requested, true, __ATOMIC_RELEASE);
        net_cancel_active();
        threadJoin(network_job.thread, U64_MAX);
        finish_chat_request(&app);
    }
    config_save(&app);
    app_checkpoint(&app);
    aptUnhook(&checkpoint_hook);
    if (net_ok) net_exit();
    ui_exit(&ui);
    return 0;
}
