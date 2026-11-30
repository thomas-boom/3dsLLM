#include "ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define COLOR_BG        C2D_Color32(0x1A, 0x1A, 0x1A, 0xFF)  // dark grey
#define COLOR_BG2       C2D_Color32(0x22, 0x22, 0x22, 0xFF)
#define COLOR_PANEL     C2D_Color32(0x2A, 0x2A, 0x2A, 0xFF)
#define COLOR_BORDER    C2D_Color32(0x70, 0x70, 0x70, 0xFF)
#define COLOR_TEXT      C2D_Color32(0xF0, 0xF0, 0xF0, 0xFF)  // near-white
#define COLOR_MUTED     C2D_Color32(0xB0, 0xB0, 0xB0, 0xFF)
#define COLOR_DIM       C2D_Color32(0x80, 0x80, 0x80, 0xFF)
#define COLOR_ACCENT    C2D_Color32(0xD0, 0xD0, 0xD0, 0xFF)
#define COLOR_ERROR     C2D_Color32(0xFF, 0x90, 0x90, 0xFF)
#define COLOR_USER      C2D_Color32(0xFF, 0xFF, 0xFF, 0xFF)
#define COLOR_ASSISTANT C2D_Color32(0xD8, 0xD8, 0xD8, 0xFF)

static void draw_text(Ui *ui, float x, float y, float scale, u32 color, const char *str) {
    if (!str || !*str) return;
    C2D_Text txt;
    C2D_TextBufClear(ui->text_buf);
    if (ui->font_loaded) {
        C2D_TextFontParse(&txt, ui->font, ui->text_buf, str);
    } else {
        C2D_TextParse(&txt, ui->text_buf, str);
    }
    C2D_TextOptimize(&txt);
    C2D_DrawText(&txt, C2D_WithColor, x, y, 0.5f, scale, scale, color);
}

static void draw_text_wrap_aligned(Ui *ui, float x, float y, float scale, u32 color,
                                   float wrap_w, const char *str, bool right_aligned) {
    if (!str || !*str) return;
    C2D_Text txt;
    C2D_TextBufClear(ui->text_buf);
    if (ui->font_loaded) {
        C2D_TextFontParse(&txt, ui->font, ui->text_buf, str);
    } else {
        C2D_TextParse(&txt, ui->text_buf, str);
    }
    C2D_TextOptimize(&txt);
    u32 flags = C2D_WithColor | C2D_WordWrap |
                (right_aligned ? C2D_AlignRight : C2D_AlignLeft);
    C2D_DrawText(&txt, flags, x, y, 0.5f, scale, scale, color, wrap_w);
}

static void draw_text_wrap(Ui *ui, float x, float y, float scale, u32 color, float wrap_w, const char *str) {
    draw_text_wrap_aligned(ui, x, y, scale, color, wrap_w, str, false);
}

static const char *role_label(ChatRole role) {
    switch (role) {
        case ROLE_USER: return "YOU";
        case ROLE_ASSISTANT: return "ASSISTANT";
        case ROLE_SYSTEM: return "SYSTEM";
        case ROLE_STATUS: return "STATUS";
        default: return "?";
    }
}

static u32 role_color(ChatRole role) {
    switch (role) {
        case ROLE_USER: return COLOR_USER;
        case ROLE_ASSISTANT: return COLOR_ASSISTANT;
        case ROLE_STATUS: return COLOR_DIM;
        default: return COLOR_MUTED;
    }
}

bool ui_init(Ui *ui) {
    memset(ui, 0, sizeof(*ui));
    gfxInitDefault();
    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
    C2D_Init(C2D_DEFAULT_MAX_OBJECTS);
    C2D_Prepare();
    ui->top = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
    ui->bottom = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
    ui->text_buf = C2D_TextBufNew(4096);

    ui->font = C2D_FontLoad("romfs:/fonts/JetBrainsMono-Regular.bcfnt");
    ui->font_loaded = (ui->font != NULL);
    return ui->top && ui->bottom && ui->text_buf;
}

void ui_exit(Ui *ui) {
    if (ui->font_loaded && ui->font) C2D_FontFree(ui->font);
    if (ui->text_buf) C2D_TextBufDelete(ui->text_buf);
    C2D_Fini();
    C3D_Fini();
    gfxExit();
}

static void draw_top(Ui *ui, const AppState *app) {
    C2D_TargetClear(ui->top, COLOR_BG);
    C2D_SceneBegin(ui->top);

    draw_text(ui, 8, 6, 0.55f, COLOR_TEXT, "3dsLLM");
    char meta[180];
    const char *loaded = app->loaded_model[0] ? app->loaded_model : "unknown";
    snprintf(meta, sizeof(meta), "%s@%s:%u  cfg:%s  srv:%s", provider_name(app->config.provider),
             app->config.host, (unsigned)app->config.port, app->config.model, loaded);
    draw_text(ui, 78, 8, 0.34f, COLOR_MUTED, meta);
    const char *net = app->streaming ? "* streaming" : "* ready";
    draw_text(ui, 340, 8, 0.38f, app->streaming ? COLOR_TEXT : COLOR_MUTED, net);
    C2D_DrawRectSolid(0, 22, 0, 400, 1, COLOR_BORDER);

    // Conversation area
    float y = 28.0f;
    const float bottom_limit = 228.0f;
    size_t start = 0;
    // Simple back-scroll: show last messages that fit (rough estimate)
    if (app->message_count > 6) start = app->message_count - 6;

    for (size_t i = start; i < app->message_count && y < bottom_limit; i++) {
        const ChatMessage *m = &app->messages[i];
        bool assistant = m->role == ROLE_ASSISTANT;
        draw_text_wrap_aligned(ui, 10, y, 0.36f, COLOR_DIM, 380.0f,
                               role_label(m->role), assistant);
        y += 12.0f;
        draw_text_wrap_aligned(ui, 10, y, 0.42f, role_color(m->role), 380.0f,
                               m->text, assistant);
        // Estimate height - rough, citro2d doesn't give wrapped height easily here
        size_t len = strnlen(m->text, MAX_MESSAGE_LEN);
        int lines = 1 + (int)(len / 52);
        if (lines < 1) lines = 1;
        y += (float)lines * 13.0f + 6.0f;
    }

    if (app->error_line[0]) {
        C2D_DrawRectSolid(0, 224, 0, 400, 16, C2D_Color32(0x35, 0x18, 0x18, 0xFF));
        char diagnostic[208];
        snprintf(diagnostic, sizeof(diagnostic), "ERR[%s:%08lX] %.120s",
                 app->error_code[0] ? app->error_code : "APP",
                 (unsigned long)app->error_value, app->error_line);
        draw_text(ui, 8, 227, 0.31f, COLOR_ERROR, diagnostic);
    }
}

static const char *setting_label(int idx) {
    switch (idx) {
        case 0: return "Provider";
        case 1: return "Host";
        case 2: return "Port";
        case 3: return "Model";
        case 4: return "API key";
        case 5: return "System prompt";
        case 6: return "Stream";
        case 7: return "HTTPS";
        case 8: return "Max tokens";
        case 9: return "Temperature";
        case 10: return "History";
        case 11: return "Back";
        default: return "?";
    }
}

static void setting_value(const AppState *app, int idx, char *out, size_t out_len) {
    switch (idx) {
        case 0: snprintf(out, out_len, "%s", provider_name(app->config.provider)); break;
        case 1: snprintf(out, out_len, "%s", app->config.host); break;
        case 2: snprintf(out, out_len, "%u", (unsigned)app->config.port); break;
        case 3: snprintf(out, out_len, "%s", app->config.model); break;
        case 4: snprintf(out, out_len, "%s", app->config.api_key[0] ? "(set)" : "(none)"); break;
        case 5: snprintf(out, out_len, "%.24s%s", app->config.system_prompt, strlen(app->config.system_prompt) > 24 ? "..." : ""); break;
        case 6: snprintf(out, out_len, "%s", app->config.stream ? "on" : "off"); break;
        case 7: snprintf(out, out_len, "%s", app->config.use_https ? "on" : "off"); break;
        case 8: snprintf(out, out_len, "%d", app->config.max_tokens); break;
        case 9: snprintf(out, out_len, "%.2f", app->config.temperature); break;
        case 10: snprintf(out, out_len, "%u saved", (unsigned)app->history_count); break;
        case 11: snprintf(out, out_len, "return to chat"); break;
        default: out[0] = '\0'; break;
    }
}

static void draw_bottom(Ui *ui, const AppState *app) {
    C2D_TargetClear(ui->bottom, COLOR_BG);
    C2D_SceneBegin(ui->bottom);

    if (app->models_open) {
        draw_text(ui, 8, 6, 0.45f, COLOR_TEXT, "SELECT MODEL");
        char endpoint[96];
        snprintf(endpoint, sizeof(endpoint), "%s:%u", app->config.host,
                 (unsigned)app->config.port);
        draw_text(ui, 125, 8, 0.32f, COLOR_MUTED, endpoint);
        C2D_DrawRectSolid(0, 20, 0, 320, 1, COLOR_BORDER);

        if (app->available_model_count == 0) {
            draw_text(ui, 12, 45, 0.36f, COLOR_DIM, "No models discovered.");
            draw_text(ui, 12, 66, 0.34f, COLOR_MUTED, "Check server IP and port, then Refresh.");
        } else {
            for (int row = 0; row < 6; row++) {
                size_t index = (size_t)(app->model_scroll + row);
                if (index >= app->available_model_count) break;
                float y = 28.0f + row * 27.0f;
                bool selected = ((int)index == app->model_index);
                if (selected) C2D_DrawRectSolid(6, y - 2, 0, 308, 24, COLOR_PANEL);
                char label[MAX_MODEL_LEN + 4];
                snprintf(label, sizeof(label), "%c %s", selected ? '>' : ' ',
                         app->available_models[index]);
                draw_text(ui, 12, y + 3, 0.35f, selected ? COLOR_ACCENT : COLOR_TEXT, label);
            }
        }
        C2D_DrawRectSolid(8, 197, 0, 145, 24, COLOR_PANEL);
        C2D_DrawRectSolid(167, 197, 0, 145, 24, COLOR_PANEL);
        draw_text(ui, 38, 203, 0.34f, COLOR_TEXT, "Refresh");
        draw_text(ui, 195, 203, 0.34f, COLOR_TEXT, "Enter manually");
        C2D_DrawRectSolid(0, 224, 0, 320, 16, COLOR_BG2);
        draw_text(ui, 8, 227, 0.30f, COLOR_DIM, "Tap a model to select | B back");
        return;
    }

    if (app->settings_open) {
        draw_text(ui, 8, 6, 0.45f, COLOR_TEXT, "SETTINGS");
        draw_text(ui, 88, 8, 0.34f, COLOR_MUTED, "[A] edit  [B] back");
        C2D_DrawRectSolid(0, 20, 0, 320, 1, COLOR_BORDER);

        for (int i = 0; i < SETTINGS_ITEM_COUNT; i++) {
            float y = 27.0f + i * 16.0f;
            bool sel = (i == app->settings_index);
            if (sel) C2D_DrawRectSolid(6, y - 1, 0, 308, 15, COLOR_PANEL);
            draw_text(ui, 10, y, 0.36f, sel ? COLOR_TEXT : COLOR_MUTED, setting_label(i));
            char val[160];
            setting_value(app, i, val, sizeof(val));
            draw_text(ui, 110, y, 0.34f, sel ? COLOR_ACCENT : COLOR_DIM, val);
        }

        C2D_DrawRectSolid(0, 224, 0, 320, 16, COLOR_BG2);
        draw_text(ui, 8, 227, 0.30f, COLOR_DIM, "Tap row to edit | D-pad/A | B close");
        return;
    }

    if (app->history_open) {
        draw_text(ui, 8, 6, 0.45f, COLOR_TEXT, "HISTORY");
        draw_text(ui, 88, 8, 0.34f, COLOR_MUTED, "[A] load  [B] back");
        C2D_DrawRectSolid(0, 20, 0, 320, 1, COLOR_BORDER);
        if (app->history_count == 0) {
            draw_text(ui, 10, 36, 0.38f, COLOR_DIM, "No saved conversations yet.");
        } else {
            for (size_t i = 0; i < app->history_count && i < HISTORY_COUNT; i++) {
                float y = 30.0f + i * 34.0f;
                bool sel = ((int)i == app->history_index);
                if (sel) C2D_DrawRectSolid(6, y - 2, 0, 308, 30, COLOR_PANEL);
                char line[80];
                snprintf(line, sizeof(line), "%u. %s", (unsigned)i + 1, app->history[i].title);
                draw_text(ui, 10, y, 0.36f, sel ? COLOR_TEXT : COLOR_MUTED, line);
                char meta[64];
                snprintf(meta, sizeof(meta), "%u msgs", (unsigned)app->history[i].message_count);
                draw_text(ui, 12, y + 13, 0.30f, COLOR_DIM, meta);
            }
        }
        C2D_DrawRectSolid(0, 224, 0, 320, 16, COLOR_BG2);
        draw_text(ui, 8, 227, 0.33f, COLOR_DIM, "D-Pad select | A load | B/START close");
        return;
    }

    draw_text(ui, 8, 6, 0.45f, COLOR_TEXT, "COMPOSE");
    draw_text(ui, 250, 8, 0.34f, COLOR_MUTED, "[*]"); // cog-like marker
    C2D_DrawRectSolid(0, 20, 0, 320, 1, COLOR_BORDER);

    // Draft box
    C2D_DrawRectSolid(8, 28, 0, 304, 86, COLOR_PANEL);
    C2D_DrawRectSolid(8, 28, 0, 304, 1, COLOR_BORDER);
    C2D_DrawRectSolid(8, 113, 0, 304, 1, COLOR_BORDER);
    C2D_DrawRectSolid(8, 28, 0, 1, 86, COLOR_BORDER);
    C2D_DrawRectSolid(311, 28, 0, 1, 86, COLOR_BORDER);

    if (app->draft[0]) {
        draw_text_wrap(ui, 14, 34, 0.42f, COLOR_TEXT, 292.0f, app->draft);
    } else {
        draw_text(ui, 14, 34, 0.42f, COLOR_DIM, "Tap Type or press A to compose...");
    }

    // Buttons
    float by = 124.0f;
    C2D_DrawRectSolid(8,   by, 0, 72, 26, COLOR_PANEL); draw_text(ui, 14,  by + 6, 0.38f, COLOR_TEXT,  "[A] Type");
    C2D_DrawRectSolid(86,  by, 0, 72, 26, COLOR_PANEL); draw_text(ui, 92,  by + 6, 0.38f, COLOR_TEXT,  "[Y] Send");
    C2D_DrawRectSolid(164, by, 0, 72, 26, COLOR_PANEL); draw_text(ui, 170, by + 6, 0.38f, COLOR_MUTED, "[X] Clear");
    C2D_DrawRectSolid(242, by, 0, 70, 26, COLOR_PANEL); draw_text(ui, 248, by + 6, 0.38f, COLOR_MUTED, "[B] Stop");

    C2D_DrawRectSolid(8,   by + 32, 0, 72, 26, COLOR_PANEL); draw_text(ui, 14,  by + 38, 0.36f, COLOR_DIM, "[L] Model");
    C2D_DrawRectSolid(86,  by + 32, 0, 72, 26, COLOR_PANEL); draw_text(ui, 92,  by + 38, 0.36f, COLOR_DIM, "[R] Host");
    C2D_DrawRectSolid(164, by + 32, 0, 72, 26, COLOR_PANEL); draw_text(ui, 170, by + 38, 0.36f, COLOR_DIM, "[SEL] Set");
    C2D_DrawRectSolid(242, by + 32, 0, 70, 26, COLOR_PANEL); draw_text(ui, 248, by + 38, 0.36f, COLOR_DIM, "[D>] Hist");

    // Status footer
    char footer[160];
    snprintf(footer, sizeof(footer), "Wi-Fi:%s  %s  heap:?/%sMB",
             osGetWifiStrength() > 0 ? "ok" : "off",
             app->status_line,
             "178");
    C2D_DrawRectSolid(0, 224, 0, 320, 16, COLOR_BG2);
    draw_text(ui, 8, 227, 0.33f, COLOR_DIM, footer);
}

void ui_draw(Ui *ui, const AppState *app) {
    C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
    draw_top(ui, app);
    draw_bottom(ui, app);
    C3D_FrameEnd(0);
}

void ui_draw_splash(Ui *ui, const char *status, unsigned progress) {
    if (progress > 100) progress = 100;
    C3D_FrameBegin(C3D_FRAME_SYNCDRAW);

    C2D_TargetClear(ui->top, COLOR_BG);
    C2D_SceneBegin(ui->top);
    C2D_DrawRectSolid(0, 0, 0, 400, 240, COLOR_BG);
    C2D_DrawRectSolid(0, 58, 0, 400, 2, COLOR_BORDER);
    C2D_DrawCircleSolid(200, 111, 0, 43, COLOR_PANEL);
    C2D_DrawCircleSolid(200, 111, 0, 37, COLOR_BG2);
    draw_text(ui, 170, 91, 0.8f, COLOR_ACCENT, "3L");
    draw_text(ui, 127, 163, 0.72f, COLOR_TEXT, "3dsLLM");
    draw_text(ui, 91, 190, 0.38f, COLOR_MUTED, "LOCAL AI CHAT CLIENT");

    C2D_TargetClear(ui->bottom, COLOR_BG2);
    C2D_SceneBegin(ui->bottom);
    draw_text(ui, 18, 63, 0.42f, COLOR_TEXT, status ? status : "Loading...");
    C2D_DrawRectSolid(18, 103, 0, 284, 14, COLOR_PANEL);
    C2D_DrawRectSolid(20, 105, 0, 280 * ((float)progress / 100.0f), 10, COLOR_ACCENT);
    char percent[16];
    snprintf(percent, sizeof(percent), "%u%%", progress);
    draw_text(ui, 145, 133, 0.36f, COLOR_MUTED, percent);
    draw_text(ui, 77, 190, 0.32f, COLOR_DIM, "NEW NINTENDO 3DS");

    C3D_FrameEnd(0);
}

bool ui_prompt_text(const char *hint, const char *initial, char *out, size_t out_len) {
    if (!out || out_len == 0) return false;
    SwkbdState swkbd;
    swkbdInit(&swkbd, SWKBD_TYPE_NORMAL, 2, (int)out_len - 1);
    swkbdSetHintText(&swkbd, hint ? hint : "Enter text");
    if (initial && initial[0]) swkbdSetInitialText(&swkbd, initial);
    swkbdSetButton(&swkbd, SWKBD_BUTTON_LEFT, "Cancel", false);
    swkbdSetButton(&swkbd, SWKBD_BUTTON_RIGHT, "OK", true);
    swkbdSetFeatures(&swkbd, SWKBD_DARKEN_TOP_SCREEN | SWKBD_PREDICTIVE_INPUT);

    SwkbdButton button = swkbdInputText(&swkbd, out, out_len);
    return button == SWKBD_BUTTON_RIGHT || button == SWKBD_BUTTON_CONFIRM;
}

bool ui_prompt_int(const char *hint, int initial, int min_val, int max_val, int *out) {
    char buf[32];
    snprintf(buf, sizeof(buf), "%d", initial);
    if (!ui_prompt_text(hint, buf, buf, sizeof(buf))) return false;
    int val = atoi(buf);
    if (val < min_val) val = min_val;
    if (val > max_val) val = max_val;
    *out = val;
    return true;
}

bool ui_prompt_float(const char *hint, float initial, float min_val, float max_val, float *out) {
    char buf[32];
    snprintf(buf, sizeof(buf), "%.2f", initial);
    if (!ui_prompt_text(hint, buf, buf, sizeof(buf))) return false;
    float val = (float)atof(buf);
    if (val < min_val) val = min_val;
    if (val > max_val) val = max_val;
    *out = val;
    return true;
}
