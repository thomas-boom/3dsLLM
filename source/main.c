#include "app.h"
#include "config.h"
#include "net.h"
#include "ui.h"

#include <stdio.h>
#include <string.h>

static void do_send(AppState *app) {
    if (app->draft[0] == '\0') {
        app_set_error(app, "draft is empty");
        return;
    }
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
        snprintf(app->config.host, sizeof(app->config.host), "%s", tmp);
        config_save(app);
        app_set_status(app, "host updated");
    }
}

static void do_edit_model(AppState *app) {
    char tmp[MAX_MODEL_LEN];
    snprintf(tmp, sizeof(tmp), "%s", app->config.model);
    if (ui_prompt_text("Model name", tmp, tmp, sizeof(tmp))) {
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

    bool net_ok = net_init(&app);
    if (!net_ok) {
        app_set_error(&app, "net init failed - Wi-Fi off?");
    }

    app_push_message(&app, ROLE_STATUS, "3dsLLM ready. Top=read, Bottom=compose. Press A to type.");
    app_set_status(&app, net_ok ? "net ready" : "offline");

    while (aptMainLoop()) {
        hidScanInput();
        u32 kDown = hidKeysDown();

        if (kDown & KEY_START) break;

        if (kDown & KEY_A) {
            char out[MAX_DRAFT_LEN];
            out[0] = '\0';
            snprintf(out, sizeof(out), "%s", app.draft);
            if (ui_prompt_text("Type prompt", out, out, sizeof(out))) {
                snprintf(app.draft, sizeof(app.draft), "%s", out);
                app.needs_redraw = true;
            }
        }

        if (kDown & KEY_Y) {
            do_send(&app);
        }

        if (kDown & KEY_X) {
            app.draft[0] = '\0';
            app_set_status(&app, "draft cleared");
        }

        if (kDown & KEY_B) {
            app.streaming = false;
            app.cancel_requested = true;
            app_set_status(&app, "cancelled");
        }

        if (kDown & KEY_L) {
            do_edit_model(&app);
        }

        if (kDown & KEY_R) {
            do_edit_host(&app);
        }

        if (kDown & KEY_SELECT) {
            do_cycle_provider(&app);
        }

        ui_draw(&ui, &app);
    }

    config_save(&app);
    if (net_ok) net_exit();
    ui_exit(&ui);
    romfsExit();
    return 0;
}
