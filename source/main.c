#include "app.h"
#include "config.h"
#include "net.h"
#include "ui.h"
#include "llm.h"

#include <stdio.h>
#include <string.h>

static bool is_new_3ds(void) {
    bool is_n3ds = false;
    APT_CheckNew3DS(&is_n3ds);
    return is_n3ds;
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
    bool ok = net_chat_completion(app);
    if (!ok && app->error_line[0] == '\0') {
        app_set_error(app, "request failed");
    }
    app->draft[0] = '\0';
}

static void do_edit_host(AppState *app) {
    char tmp[MAX_HOST_LEN];
    snprintf(tmp, sizeof(tmp), "%s", app->config.host);
    if (ui_prompt_text("Server host/IP", tmp, tmp, sizeof(tmp))) {
        if (!llm_validate_host(tmp)) { app_set_error(app, "invalid host"); return; }
        snprintf(app->config.host, sizeof(app->config.host), "%s", tmp);
        config_save(app);
        app_set_status(app, "host updated");
    }
}

static void do_edit_model(AppState *app) {
    char tmp[MAX_MODEL_LEN];
    snprintf(tmp, sizeof(tmp), "%s", app->config.model);
    if (ui_prompt_text("Model name (blank=fetch list)", tmp, tmp, sizeof(tmp))) {
        if (tmp[0] == '\0') {
            char models[8][MAX_MODEL_LEN];
            size_t count = 0;
            if (net_fetch_models(app, models, 8, &count) && count > 0) {
                // simple picker: cycle through fetched models with prompt; pick first for now
                // show first model as suggestion; user can confirm/edit
                snprintf(tmp, sizeof(tmp), "%s", models[0]);
                if (ui_prompt_text("Model (fetched first)", tmp, tmp, sizeof(tmp))) {
                    if (!llm_validate_model_name(tmp)) { app_set_error(app, "invalid model name"); return; }
                    snprintf(app->config.model, sizeof(app->config.model), "%s", tmp);
                    config_save(app);
                    app_set_status(app, "model set (%u fetched)", (unsigned)count);
                }
            } else {
                app_set_error(app, "model fetch failed");
            }
            return;
        }
        if (!llm_validate_model_name(tmp)) { app_set_error(app, "invalid model name"); return; }
        snprintf(app->config.model, sizeof(app->config.model), "%s", tmp);
        config_save(app);
        app_set_status(app, "model updated");
    }
}

static void do_cycle_provider(AppState *app) {
    app->config.provider = (ProviderKind)((app->config.provider + 1) % PROVIDER_COUNT);
    app->config.port = provider_default_port(app->config.provider);
    config_save(app);
    app_set_status(app, "provider: %s", provider_name(app->config.provider));
}

static void open_history(AppState *app) {
    app->history_open = true;
    app->history_index = 0;
    app_set_status(app, "history");
}

static void settings_edit(AppState *app) {
    switch (app->settings_index) {
        case 0:
            do_cycle_provider(app);
            break;
        case 1:
            do_edit_host(app);
            break;
        case 2: {
            int port = app->config.port;
            if (ui_prompt_int("Port (1-65535)", port, 1, 65535, &port)) {
                app->config.port = (uint16_t)port;
                config_save(app);
                app_set_status(app, "port updated");
            }
            break;
        }
        case 3:
            do_edit_model(app);
            break;
        case 4: {
            char tmp[MAX_API_KEY_LEN];
            snprintf(tmp, sizeof(tmp), "%s", app->config.api_key);
            if (ui_prompt_text("API key (optional)", tmp, tmp, sizeof(tmp))) {
                snprintf(app->config.api_key, sizeof(app->config.api_key), "%s", tmp);
                config_save(app);
                app_set_status(app, "api key updated");
            }
            break;
        }
        case 5: {
            char tmp[MAX_SYSTEM_PROMPT_LEN];
            snprintf(tmp, sizeof(tmp), "%s", app->config.system_prompt);
            if (ui_prompt_text("System prompt", tmp, tmp, sizeof(tmp))) {
                snprintf(app->config.system_prompt, sizeof(app->config.system_prompt), "%s", tmp);
                config_save(app);
                app_set_status(app, "system prompt updated");
            }
            break;
        }
        case 6:
            app->config.stream = !app->config.stream;
            config_save(app);
            app_set_status(app, "stream: %s", app->config.stream ? "on" : "off");
            break;
        case 7:
            app->config.use_https = !app->config.use_https;
            config_save(app);
            app_set_status(app, "HTTPS: %s (may need certs)", app->config.use_https ? "on" : "off");
            break;
        case 8: {
            int v = app->config.max_tokens;
            if (ui_prompt_int("Max tokens (16-2048)", v, 16, 2048, &v)) {
                app->config.max_tokens = v;
                config_save(app);
                app_set_status(app, "max tokens updated");
            }
            break;
        }
        case 9: {
            float t = app->config.temperature;
            if (ui_prompt_float("Temperature (0.0-2.0)", t, 0.0f, 2.0f, &t)) {
                app->config.temperature = t;
                config_save(app);
                app_set_status(app, "temperature updated");
            }
            break;
        }
        case 10:
            app->settings_open = false;
            open_history(app);
            break;
        case 11:
            app->settings_open = false;
            app_set_status(app, "settings closed");
            break;
        default:
            break;
    }
}

int main(int argc, char *argv[]) {
    (void)argc; (void)argv;
    AppState app;
    Ui ui;

    app_state_init(&app);
    romfsInit();
    config_load(&app);

    if (!ui_init(&ui)) {
        return 1;
    }

    if (!is_new_3ds()) {
        app_push_message(&app, ROLE_STATUS, "Warning: New 3DS required for 178MB extended memory CIA mode. Continuing in limited mode.");
    }

    bool net_ok = net_init(&app);
    if (!net_ok) {
        app_set_error(&app, "net init failed - Wi-Fi off?");
    }

    app_push_message(&app, ROLE_STATUS, "3dsLLM ready. SELECT=settings, DRight=history, A=type, Y=send.");
    app_set_status(&app, net_ok ? "net ready" : "offline");

    while (aptMainLoop()) {
        hidScanInput();
        u32 kDown = hidKeysDown();

        if (kDown & KEY_START) {
            if (app.history_open) { app.history_open = false; app_set_status(&app, "history closed"); ui_draw(&ui, &app); continue; }
            app_history_save_current(&app);
            break;
        }

        if (app.settings_open) {
            if (kDown & KEY_DOWN) {
                app.settings_index = (app.settings_index + 1) % SETTINGS_ITEM_COUNT;
                app.needs_redraw = true;
            }
            if (kDown & KEY_UP) {
                app.settings_index = (app.settings_index + SETTINGS_ITEM_COUNT - 1) % SETTINGS_ITEM_COUNT;
                app.needs_redraw = true;
            }
            if (kDown & KEY_A) settings_edit(&app);
            if (kDown & KEY_B || kDown & KEY_SELECT) {
                app.settings_open = false;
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
                    if (app.message_count > 0) app_history_save_current(&app);
                    app_history_load(&app, (size_t)app.history_index);
                }
            }
            if (kDown & KEY_B) {
                app.history_open = false;
                app_set_status(&app, "history closed");
            }
            ui_draw(&ui, &app);
            continue;
        }

        if (kDown & KEY_A) {
            char out[MAX_DRAFT_LEN];
            out[0] = '\0';
            snprintf(out, sizeof(out), "%s", app.draft);
            if (ui_prompt_text("Type prompt", out, out, sizeof(out))) {
                snprintf(app.draft, sizeof(app.draft), "%s", out);
                app.needs_redraw = true;
            }
        }

        if (kDown & KEY_Y) do_send(&app);

        if (kDown & KEY_X) {
            if (app.message_count > 0) app_history_save_current(&app);
            memset(app.messages, 0, sizeof(app.messages));
            app.message_count = 0;
            app.draft[0] = '\0';
            app_set_status(&app, "new chat");
        }

        if (kDown & KEY_B) {
            app.cancel_requested = true;
            app_set_status(&app, "cancel requested");
        }

        // Basic touch controls on bottom screen: top band type, left send, mid clear, right stop
        if (kDown & KEY_TOUCH) {
            touchPosition t;
            hidTouchRead(&t);
            if (t.py < 100) {
                kDown |= KEY_A; // reuse type path next frame not possible; handle directly
                char out[MAX_DRAFT_LEN];
                snprintf(out, sizeof(out), "%s", app.draft);
                if (ui_prompt_text("Type prompt", out, out, sizeof(out))) {
                    snprintf(app.draft, sizeof(app.draft), "%s", out);
                    app.needs_redraw = true;
                }
            } else if (t.px < 80) {
                do_send(&app);
            } else if (t.px < 160) {
                if (app.message_count > 0) app_history_save_current(&app);
                memset(app.messages, 0, sizeof(app.messages));
                app.message_count = 0;
                app.draft[0] = '\0';
                app_set_status(&app, "new chat");
            } else if (t.px < 240) {
                app.cancel_requested = true;
                app_set_status(&app, "cancel requested");
            } else {
                app.settings_open = true; app.settings_index = 0; app_set_status(&app, "settings");
            }
        }

        if (kDown & KEY_L) do_edit_model(&app);
        if (kDown & KEY_R) do_edit_host(&app);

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

    config_save(&app);
    if (net_ok) net_exit();
    ui_exit(&ui);
    romfsExit();
    return 0;
}
