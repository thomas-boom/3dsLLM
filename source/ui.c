#include "ui.h"
#include "3dsLLM_logo_t3x.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define COLOR_BG        C2D_Color32(0x10, 0x18, 0x1B, 0xFF)
#define COLOR_BG2       C2D_Color32(0x18, 0x25, 0x28, 0xFF)
#define COLOR_PANEL     C2D_Color32(0x24, 0x35, 0x38, 0xFF)
#define COLOR_WINDOW    C2D_Color32(0x2B, 0x3B, 0x3D, 0xFF)
#define COLOR_BORDER    C2D_Color32(0x43, 0x71, 0x70, 0xFF)
#define COLOR_TEXT      C2D_Color32(0xF4, 0xF1, 0xDE, 0xFF)
#define COLOR_MUTED     C2D_Color32(0xB7, 0xC7, 0xB4, 0xFF)
#define COLOR_DIM       C2D_Color32(0x80, 0x9A, 0x91, 0xFF)
#define COLOR_ACCENT    C2D_Color32(0xF2, 0xB8, 0x4B, 0xFF)
#define COLOR_ACTION    C2D_Color32(0x2F, 0x66, 0x61, 0xFF)
#define COLOR_SEND       C2D_Color32(0x8C, 0x55, 0x35, 0xFF)
#define COLOR_STOP       C2D_Color32(0x73, 0x38, 0x3B, 0xFF)
#define COLOR_ERROR     C2D_Color32(0xFF, 0x90, 0x90, 0xFF)
#define COLOR_USER      C2D_Color32(0xFF, 0xFF, 0xFF, 0xFF)
#define COLOR_ASSISTANT C2D_Color32(0xD8, 0xD8, 0xD8, 0xFF)
#define UI_TEXT_GLYPHS 8192
#define UI_KEYBOARD_BUFFER MAX_DRAFT_LEN
#define UI_FONT_SCALE 1.15f
#define UI_STANDARD_TEXT_SCALE (0.40f * UI_FONT_SCALE)
static float g_draw_x_offset;
static const char *role_label(ChatRole role);
#define CHAT_LINE_CHARS 32
#define CHAT_LINE_HEIGHT 14.0f
#define CHAT_FIRST_LINE_Y 52.0f
#define CHAT_VISIBLE_LINES 11

typedef struct {
    size_t message_index;
    bool header;
    char text[CHAT_LINE_CHARS + 1];
} ChatVisualLine;

static const char *chat_wrap_line(const char *cursor, char out[CHAT_LINE_CHARS + 1]) {
    while (*cursor == ' ' || *cursor == '\t') cursor++;
    size_t len = 0, last_space = (size_t)-1;
    while (cursor[len] && cursor[len] != '\n' && len < CHAT_LINE_CHARS) {
        if (cursor[len] == ' ') last_space = len;
        len++;
    }
    size_t consumed = len;
    if (cursor[len] && cursor[len] != '\n' && last_space != (size_t)-1) {
        len = last_space;
        consumed = last_space + 1;
    }
    if (len == 0 && cursor[0] && cursor[0] != '\n') {
        len = 1;
        consumed = 1;
    }
    memcpy(out, cursor, len);
    out[len] = '\0';
    if (cursor[consumed] == '\n') consumed++;
    return cursor + consumed;
}

static size_t chat_visual_line_count(const AppState *app) {
    size_t total = 0;
    for (size_t i = 0; i < app->message_count; i++) {
        total++; // role heading
        const char *p = app->messages[i].text;
        if (!*p) { total++; continue; }
        while (*p) {
            char line[CHAT_LINE_CHARS + 1];
            const char *next = chat_wrap_line(p, line);
            if (next == p) break;
            total++;
            p = next;
        }
    }
    return total;
}

size_t ui_conversation_max_scroll(const AppState *app) {
    if (!app) return 0;
    size_t total = chat_visual_line_count(app);
    return total > CHAT_VISIBLE_LINES ? total - CHAT_VISIBLE_LINES : 0;
}

static bool chat_visual_line_at(const AppState *app, size_t wanted, ChatVisualLine *out) {
    size_t row = 0;
    for (size_t i = 0; i < app->message_count; i++) {
        if (row++ == wanted) {
            out->message_index = i;
            out->header = true;
            snprintf(out->text, sizeof(out->text), "%s", role_label(app->messages[i].role));
            return true;
        }
        const char *p = app->messages[i].text;
        if (!*p) {
            if (row++ == wanted) {
                out->message_index = i;
                out->header = false;
                out->text[0] = '\0';
                return true;
            }
        }
        while (*p) {
            if (row == wanted) {
                out->message_index = i;
                out->header = false;
                p = chat_wrap_line(p, out->text);
                return true;
            }
            char ignored[CHAT_LINE_CHARS + 1];
            const char *next = chat_wrap_line(p, ignored);
            if (next == p) break;
            p = next;
            row++;
        }
    }
    return false;
}

// Text entry is rendered in-app so it does not depend on Azahar having the
// system Software Keyboard title installed in its emulated NAND.
static char g_keyboard_buffer[UI_KEYBOARD_BUFFER];

static float sync_3d_slider(void) {
    float value = osGet3DSliderState();
    bool enabled = value > 0.001f;
    if (gfxIs3D() != enabled) gfxSet3D(enabled);
    return value;
}

static void draw_text_sized(Ui *ui, float x, float y, float scale, u32 color, const char *str) {
    if (!str || !*str) return;
    scale *= UI_FONT_SCALE;
    C2D_Text txt;
    C2D_TextParse(&txt, ui->text_buf, str);
    C2D_TextOptimize(&txt);
    C2D_DrawText(&txt, C2D_WithColor, x + g_draw_x_offset, y, 0.5f, scale, scale, color);
}

static void draw_text_right(Ui *ui, float right, float y, u32 color, const char *str) {
    if (!str || !*str) return;
    float scale = UI_STANDARD_TEXT_SCALE;
    C2D_Text txt;
    C2D_TextParse(&txt, ui->text_buf, str);
    C2D_TextOptimize(&txt);
    C2D_DrawText(&txt, C2D_WithColor | C2D_AlignRight,
                 right + g_draw_x_offset, y, 0.5f, scale, scale, color);
}

static void draw_text(Ui *ui, float x, float y, float requested_scale, u32 color, const char *str) {
    (void)requested_scale;
    draw_text_sized(ui, x, y, UI_STANDARD_TEXT_SCALE / UI_FONT_SCALE, color, str);
}

static void draw_text_centered(Ui *ui, float x, float y, float w, float h,
                               float requested_scale, u32 color, const char *str) {
    if (!str || !*str) return;
    (void)requested_scale;
    float scale = UI_STANDARD_TEXT_SCALE;
    C2D_Text txt;
    C2D_TextParse(&txt, ui->text_buf, str);
    C2D_TextOptimize(&txt);
    float text_w = 0.0f, text_h = 0.0f;
    C2D_TextGetDimensions(&txt, scale, scale, &text_w, &text_h);
    C2D_DrawText(&txt, C2D_WithColor,
                 x + (w - text_w) * 0.5f + g_draw_x_offset,
                 y + (h - text_h) * 0.5f,
                 0.5f, scale, scale, color);
}

static void draw_text_wrap_aligned(Ui *ui, float x, float y, float scale, u32 color,
                                   float wrap_w, const char *str, bool right_aligned) {
    if (!str || !*str) return;
    (void)scale;
    scale = UI_STANDARD_TEXT_SCALE;
    C2D_Text txt;
    C2D_TextParse(&txt, ui->text_buf, str);
    C2D_TextOptimize(&txt);
    u32 flags = C2D_WithColor | C2D_WordWrap |
                (right_aligned ? C2D_AlignRight : C2D_AlignLeft);
    C2D_DrawText(&txt, flags, x + g_draw_x_offset, y, 0.5f, scale, scale, color, wrap_w);
}

static void draw_text_wrap(Ui *ui, float x, float y, float scale, u32 color, float wrap_w, const char *str) {
    draw_text_wrap_aligned(ui, x, y, scale, color, wrap_w, str, false);
}

static void draw_gear(float cx, float cy) {
    const u32 color = COLOR_ACCENT;
    C2D_DrawRectSolid(cx - 2, cy - 10, 0, 4, 5, color);
    C2D_DrawRectSolid(cx - 2, cy + 5, 0, 4, 5, color);
    C2D_DrawRectSolid(cx - 10, cy - 2, 0, 5, 4, color);
    C2D_DrawRectSolid(cx + 5, cy - 2, 0, 5, 4, color);
    C2D_DrawRectSolid(cx - 8, cy - 8, 0, 4, 4, color);
    C2D_DrawRectSolid(cx + 4, cy - 8, 0, 4, 4, color);
    C2D_DrawRectSolid(cx - 8, cy + 4, 0, 4, 4, color);
    C2D_DrawRectSolid(cx + 4, cy + 4, 0, 4, 4, color);
    C2D_DrawCircleSolid(cx, cy, 0, 8, color);
    C2D_DrawCircleSolid(cx, cy, 0, 3, COLOR_PANEL);
}

static void draw_raised_button(Ui *ui, float x, float y, float w, float h,
                               u32 face, const char *label, u32 text_color,
                               float scale) {
    C2D_DrawRectSolid(x + 2, y + 3, 0, w, h, C2D_Color32(0x08, 0x10, 0x12, 0xFF));
    C2D_DrawRectSolid(x, y, 0, w, h, face);
    C2D_DrawRectSolid(x, y, 0, w, 2, C2D_Color32(0xB0, 0xBE, 0xAE, 0xFF));
    C2D_DrawRectSolid(x, y, 0, 2, h, C2D_Color32(0x83, 0x98, 0x88, 0xFF));
    C2D_DrawRectSolid(x, y + h - 2, 0, w, 2, C2D_Color32(0x13, 0x1B, 0x1C, 0xFF));
    C2D_DrawRectSolid(x + w - 2, y, 0, 2, h, C2D_Color32(0x13, 0x1B, 0x1C, 0xFF));
    draw_text_centered(ui, x, y, w, h, scale, text_color, label);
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
        case ROLE_USER: return COLOR_ACCENT;
        case ROLE_ASSISTANT: return COLOR_ASSISTANT;
        case ROLE_STATUS: return COLOR_DIM;
        default: return COLOR_MUTED;
    }
}

bool ui_init(Ui *ui) {
    memset(ui, 0, sizeof(*ui));
    gfxInitDefault();
    gfxSet3D(osGet3DSliderState() > 0.001f);
    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
    C2D_Init(C2D_DEFAULT_MAX_OBJECTS);
    C2D_Prepare();
    ui->top = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
    ui->top_right = C2D_CreateScreenTarget(GFX_TOP, GFX_RIGHT);
    ui->bottom = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
    ui->text_buf_left = C2D_TextBufNew(UI_TEXT_GLYPHS);
    ui->text_buf_right = C2D_TextBufNew(UI_TEXT_GLYPHS);
    ui->text_buf = ui->text_buf_left;
    ui->logo_sheet = C2D_SpriteSheetLoadFromMem(_3dsLLM_logo_t3x, _3dsLLM_logo_t3x_size);
    if (ui->logo_sheet && C2D_SpriteSheetCount(ui->logo_sheet) > 0)
        ui->logo_image = C2D_SpriteSheetGetImage(ui->logo_sheet, 0);

    return ui->top && ui->top_right && ui->bottom && ui->text_buf_left && ui->text_buf_right;
}

void ui_exit(Ui *ui) {
    if (ui->logo_sheet) C2D_SpriteSheetFree(ui->logo_sheet);
    if (ui->text_buf_left) C2D_TextBufDelete(ui->text_buf_left);
    if (ui->text_buf_right) C2D_TextBufDelete(ui->text_buf_right);
    gfxSet3D(false);
    C2D_Fini();
    C3D_Fini();
    gfxExit();
}

static void draw_top(Ui *ui, const AppState *app, C3D_RenderTarget *target,
                     float window_shift) {
    g_draw_x_offset = 0.0f;
    C2D_TargetClear(target, COLOR_BG);
    C2D_SceneBegin(target);

    draw_text_sized(ui, 8, 6, 0.55f, COLOR_TEXT, "3dsLLM");
    char server[152] = "";
    char model[32] = "";
    if (app->config.host[0])
        snprintf(server, sizeof(server), "%s:%u", app->config.host, (unsigned)app->config.port);
    snprintf(model, sizeof(model), "%.20s", app->config.model);
    draw_text(ui, 78, 8, 0.34f, COLOR_MUTED, server);
    draw_text_right(ui, 392, 8, COLOR_ACCENT, model);
    C2D_DrawRectSolid(0, 22, 0, 400, 1, COLOR_BORDER);

    // The transcript is a separate grey window with a small eye-dependent
    // offset. The 3DS slider scales the parallax; the surrounding UI stays flat.
    C2D_DrawRectSolid(8 + window_shift, 29, 0, 384, 189, COLOR_WINDOW);
    C2D_DrawRectSolid(8 + window_shift, 29, 0, 384, 1, COLOR_BORDER);
    C2D_DrawRectSolid(8 + window_shift, 217, 0, 384, 1, COLOR_BORDER);
    C2D_DrawRectSolid(8 + window_shift, 29, 0, 1, 189, COLOR_BORDER);
    C2D_DrawRectSolid(391 + window_shift, 29, 0, 1, 189, COLOR_BORDER);
    C2D_DrawRectSolid(9 + window_shift, 47, 0, 382, 1, COLOR_BORDER);
    g_draw_x_offset = window_shift;
    draw_text(ui, 16, 33, 0.32f, COLOR_ACCENT, "CHAT WINDOW  /  YOU + AI");

    // Render a fixed number of wrapped text lines. Shoulder scrolling uses
    // the same line units, so long messages remain readable instead of being
    // silently truncated to one screenful.
    size_t total_lines = chat_visual_line_count(app);
    size_t max_scroll = ui_conversation_max_scroll(app);
    size_t scroll = app->conversation_scroll < max_scroll ? app->conversation_scroll : max_scroll;
    size_t end = total_lines - scroll;
    size_t start = end > CHAT_VISIBLE_LINES ? end - CHAT_VISIBLE_LINES : 0;
    float y = CHAT_FIRST_LINE_Y;
    for (size_t row = start; row < end; row++) {
        ChatVisualLine line;
        if (!chat_visual_line_at(app, row, &line)) continue;
        bool assistant = app->messages[line.message_index].role == ROLE_ASSISTANT;
        float x = assistant ? 378.0f : 17.0f;
        u32 color = line.header ? COLOR_DIM : role_color(app->messages[line.message_index].role);
        if (line.text[0]) draw_text_wrap_aligned(ui, x, y, 0.42f, color, 355.0f, line.text, assistant);
        y += CHAT_LINE_HEIGHT;
    }
    if (total_lines > CHAT_VISIBLE_LINES) {
        const float track_y = CHAT_FIRST_LINE_Y, track_h = CHAT_LINE_HEIGHT * CHAT_VISIBLE_LINES, track_x = 384.0f;
        float thumb_h = track_h * ((float)CHAT_VISIBLE_LINES / (float)total_lines);
        if (thumb_h < 18.0f) thumb_h = 18.0f;
        float travel = track_h - thumb_h;
        float latest_ratio = (float)(max_scroll - scroll) / (float)max_scroll;
        C2D_DrawRectSolid(track_x + window_shift, track_y, 0, 4, track_h, COLOR_BG2);
        C2D_DrawRectSolid(track_x + window_shift, track_y + travel * latest_ratio,
                          0, 4, thumb_h, COLOR_ACCENT);
    }
    g_draw_x_offset = 0.0f;

    C2D_DrawRectSolid(0, 224, 0, 400, 16,
                      app->error_line[0] ? C2D_Color32(0x35, 0x18, 0x18, 0xFF) : COLOR_BG2);
    if (app->error_line[0]) {
        char diagnostic[208];
        snprintf(diagnostic, sizeof(diagnostic), "ERR[%s:%08lX]",
                 app->error_code[0] ? app->error_code : "APP",
                 (unsigned long)app->error_value);
        draw_text_sized(ui, 8, 227, 0.30f, COLOR_ERROR, diagnostic);
    }
    draw_text_right(ui, 392, 227, COLOR_DIM, "L: OLDER / R: NEWER");
}

static const char *setting_label(int idx) {
    switch (idx) {
        case 0: return "Server IP:port";
        case 1: return "Model";
        case 2: return "API key";
        case 3: return "System prompt";
        case 4: return "Stream";
        case 5: return "HTTPS";
        case 6: return "Max tokens";
        case 7: return "Temperature";
        case 8: return "History";
        case 9: return "About";
        case 10: return "Back";
        default: return "?";
    }
}

static void setting_value(const AppState *app, int idx, char *out, size_t out_len) {
    switch (idx) {
        case 0:
            if (app->config.host[0]) snprintf(out, out_len, "%s:%u", app->config.host, (unsigned)app->config.port);
            else out[0] = '\0';
            break;
        case 1:
            if (app->available_model_count)
                snprintf(out, out_len, "%.72s (%u found)", app->config.model,
                         (unsigned)app->available_model_count);
            else snprintf(out, out_len, "%s", app->config.model);
            break;
        case 2: snprintf(out, out_len, "%s", app->config.api_key[0] ? "(set)" : ""); break;
        case 3: snprintf(out, out_len, "%.24s%s", app->config.system_prompt, strlen(app->config.system_prompt) > 24 ? "..." : ""); break;
        case 4: snprintf(out, out_len, "%s", app->config.stream ? "on" : "off"); break;
        case 5: snprintf(out, out_len, "%s", app->config.use_https ? "on" : "off"); break;
        case 6: snprintf(out, out_len, "%d", app->config.max_tokens); break;
        case 7: snprintf(out, out_len, "%.2f", app->config.temperature); break;
        case 8: snprintf(out, out_len, "%u saved", (unsigned)app->history_count); break;
        case 9: snprintf(out, out_len, "credits"); break;
        case 10: snprintf(out, out_len, "return to chat"); break;
        default: out[0] = '\0'; break;
    }
}

static void draw_bottom(Ui *ui, const AppState *app) {
    C2D_TargetClear(ui->bottom, COLOR_BG);
    C2D_SceneBegin(ui->bottom);

    if (app->models_open) {
        draw_text(ui, 8, 6, 0.45f, COLOR_TEXT, "SELECT MODEL");
        char endpoint[144];
        if (app->config.host[0])
            snprintf(endpoint, sizeof(endpoint), "%s:%u", app->config.host, (unsigned)app->config.port);
        else
            snprintf(endpoint, sizeof(endpoint), "Set IP:port in cog menu");
        draw_text(ui, 125, 8, 0.32f, COLOR_MUTED, endpoint);
        C2D_DrawRectSolid(0, 20, 0, 320, 1, COLOR_BORDER);

        if (app->available_model_count == 0) {
            if (strstr(app->status_line, "discovering")) {
                draw_text(ui, 12, 45, 0.36f, COLOR_ACCENT, "Discovering models...");
                draw_text(ui, 12, 66, 0.34f, COLOR_MUTED, "Please wait, or tap Back to cancel.");
            } else {
                draw_text(ui, 12, 45, 0.36f, COLOR_DIM, "No models discovered.");
                draw_text(ui, 12, 66, 0.34f, COLOR_MUTED, "Check Server IP:port, then tap Refresh.");
            }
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
        draw_raised_button(ui, 6, 197, 96, 24, COLOR_PANEL, "Refresh", COLOR_TEXT, 0.34f);
        draw_raised_button(ui, 112, 197, 96, 24, COLOR_PANEL, "Manual entry", COLOR_TEXT, 0.30f);
        draw_raised_button(ui, 218, 197, 96, 24, COLOR_PANEL, "Back", COLOR_TEXT, 0.34f);
        C2D_DrawRectSolid(0, 224, 0, 320, 16, COLOR_BG2);
        draw_text(ui, 8, 227, 0.30f, COLOR_DIM, "Tap model to select | Tap Back to return");
        return;
    }

    if (app->settings_open) {
        if (app->about_open) {
            draw_text(ui, 8, 6, 0.45f, COLOR_TEXT, "ABOUT");
            C2D_DrawRectSolid(0, 20, 0, 320, 1, COLOR_BORDER);
            draw_text_centered(ui, 12, 72, 296, 28, 0.40f, COLOR_ACCENT,
                               "Made by Thomas Boom");
            draw_text_centered(ui, 12, 102, 296, 28, 0.40f, COLOR_TEXT,
                               "with help from AI.");
            draw_raised_button(ui, 220, 197, 92, 24, COLOR_PANEL, "Back", COLOR_TEXT, 0.34f);
            C2D_DrawRectSolid(0, 224, 0, 320, 16, COLOR_BG2);
            draw_text(ui, 8, 227, 0.30f, COLOR_DIM, "Tap Back or press B to return to Settings");
            return;
        }
        draw_text(ui, 8, 6, 0.45f, COLOR_TEXT, "SETTINGS");
        draw_text(ui, 88, 8, 0.30f, COLOR_MUTED, "OpenAI-compatible server");
        C2D_DrawRectSolid(0, 20, 0, 320, 1, COLOR_BORDER);

        for (int i = 0; i < SETTINGS_ITEM_COUNT; i++) {
            float y = 29.0f + i * 15.0f;
            bool sel = (i == app->settings_index);
            if (sel) C2D_DrawRectSolid(6, y - 1, 0, 308, 15, COLOR_PANEL);
            draw_text(ui, 10, y, 0.40f, sel ? COLOR_TEXT : COLOR_MUTED, setting_label(i));
            char val[160];
            setting_value(app, i, val, sizeof(val));
            draw_text(ui, 110, y, 0.40f, sel ? COLOR_ACCENT : COLOR_DIM, val);
        }

        C2D_DrawRectSolid(0, 216, 0, 320, 24, COLOR_BG2);
        draw_text(ui, 8, 227, 0.30f, COLOR_DIM, "Tap a row / A edit | D-pad move | B close");
        return;
    }

    if (app->history_open) {
        draw_text(ui, 8, 6, 0.45f, COLOR_TEXT, "HISTORY");
        draw_text(ui, 88, 8, 0.30f, COLOR_MUTED, "Tap a chat to load");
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
        draw_raised_button(ui, 220, 197, 92, 24, COLOR_PANEL, "Back", COLOR_TEXT, 0.34f);
        C2D_DrawRectSolid(0, 224, 0, 320, 16, COLOR_BG2);
        draw_text(ui, 8, 227, 0.30f, COLOR_DIM, "Tap Back to close | D-pad/A also work");
        return;
    }

    draw_text(ui, 8, 6, 0.45f, COLOR_TEXT, "COMPOSE");
    draw_raised_button(ui, 184, 1, 80, 18, COLOR_ACTION, "New Chat", COLOR_TEXT, 0.31f);
    if (app->thinking) {
        C2D_DrawRectSolid(116, 3, 0, 58, 16, COLOR_SEND);
        draw_text(ui, 122, 6, 0.31f, COLOR_ACCENT, "THINK");
    }
    draw_raised_button(ui, 280, 1, 32, 18, COLOR_PANEL, "", COLOR_TEXT, 0.31f);
    draw_gear(296, 11);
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
        draw_text(ui, 14, 34, 0.42f, COLOR_DIM, "Tap here to write a message");
    }

    // Raised controls, with labels centered both horizontally and vertically.
    float by = 124.0f;
    draw_raised_button(ui, 8, by, 96, 28, COLOR_SEND, "Send", COLOR_TEXT, 0.40f);
    draw_raised_button(ui, 112, by, 96, 28, COLOR_PANEL, "Clear", COLOR_TEXT, 0.40f);
    draw_raised_button(ui, 216, by, 96, 28, COLOR_STOP, "Stop", COLOR_TEXT, 0.40f);

    draw_raised_button(ui, 8, by + 34, 146, 28, COLOR_PANEL, "Model", COLOR_MUTED, 0.40f);
    draw_raised_button(ui, 166, by + 34, 146, 28, COLOR_PANEL, "History", COLOR_TEXT, 0.40f);
    // Status footer
    char footer[160];
    if (!app->config.host[0])
        snprintf(footer, sizeof(footer), "Setup: cog > Server IP:port");
    else
        snprintf(footer, sizeof(footer), "Wi-Fi:%s  %.120s",
                 osGetWifiStrength() > 0 ? "ok" : "off", app->status_line);
    C2D_DrawRectSolid(0, 224, 0, 320, 16, COLOR_BG2);
    draw_text(ui, 8, 227, 0.33f, COLOR_DIM, footer);
}

void ui_draw(Ui *ui, const AppState *app) {
    C2D_TextBufClear(ui->text_buf_left);
    C2D_TextBufClear(ui->text_buf_right);
    float depth = sync_3d_slider() * 2.0f;
    C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
    ui->text_buf = ui->text_buf_left;
    draw_top(ui, app, ui->top, depth);
    ui->text_buf = ui->text_buf_right;
    draw_top(ui, app, ui->top_right, -depth);
    ui->text_buf = ui->text_buf_left;
    draw_bottom(ui, app);
    C3D_FrameEnd(0);
}

void ui_draw_splash(Ui *ui, const char *status, unsigned progress) {
    if (progress > 100) progress = 100;
    sync_3d_slider();
    C2D_TextBufClear(ui->text_buf_left);
    C2D_TextBufClear(ui->text_buf_right);
    C3D_FrameBegin(C3D_FRAME_SYNCDRAW);

    for (int eye = 0; eye < 2; eye++) {
        C3D_RenderTarget *target = eye ? ui->top_right : ui->top;
        ui->text_buf = eye ? ui->text_buf_right : ui->text_buf_left;
        C2D_TargetClear(target, COLOR_BG);
        C2D_SceneBegin(target);
        C2D_DrawRectSolid(0, 0, 0, 400, 240, COLOR_BG);
        C2D_DrawRectSolid(0, 58, 0, 400, 2, COLOR_BORDER);
        if (ui->logo_sheet)
            C2D_DrawImageAt(ui->logo_image, 118, 94, 0, NULL, 1.0f, 1.0f);
        else
            draw_text(ui, 127, 105, 0.72f, COLOR_TEXT, "3dsLLM");
        draw_text(ui, 91, 163, 0.38f, COLOR_MUTED, "LOCAL AI CHAT CLIENT");
    }

    ui->text_buf = ui->text_buf_left;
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

static size_t keyboard_text_length(void) {
    return strnlen(g_keyboard_buffer, sizeof(g_keyboard_buffer));
}

static void keyboard_backspace(void) {
    size_t len = keyboard_text_length();
    if (!len) return;
    len--;
    while (len > 0 && (((unsigned char)g_keyboard_buffer[len] & 0xC0) == 0x80)) len--;
    g_keyboard_buffer[len] = '\0';
}

static void keyboard_append(const char *text, size_t max_len) {
    size_t len = keyboard_text_length();
    size_t add = strlen(text);
    if (len + add >= max_len || len + add >= sizeof(g_keyboard_buffer)) return;
    memcpy(g_keyboard_buffer + len, text, add + 1);
}

static void keyboard_button(Ui *ui, int x, int y, int w, int h,
                            const char *label, bool accent) {
    C2D_DrawRectSolid(x, y, 0, w, h, accent ? COLOR_ACCENT : COLOR_PANEL);
    C2D_DrawRectSolid(x, y, 0, w, 1, COLOR_BORDER);
    C2D_DrawRectSolid(x, y + h - 1, 0, w, 1, COLOR_BORDER);
    C2D_DrawRectSolid(x, y, 0, 1, h, COLOR_BORDER);
    C2D_DrawRectSolid(x + w - 1, y, 0, 1, h, COLOR_BORDER);
    float scale = w < 32 ? 0.34f : 0.30f;
    draw_text_centered(ui, (float)x, (float)y, (float)w, (float)h, scale,
                       accent ? COLOR_BG : COLOR_TEXT, label);
}

static void keyboard_draw(Ui *ui, const char *hint, bool symbols, bool uppercase) {
    sync_3d_slider();
    C2D_TextBufClear(ui->text_buf_left);
    C2D_TextBufClear(ui->text_buf_right);
    C3D_FrameBegin(C3D_FRAME_SYNCDRAW);

    for (int eye = 0; eye < 2; eye++) {
        C3D_RenderTarget *target = eye ? ui->top_right : ui->top;
        ui->text_buf = eye ? ui->text_buf_right : ui->text_buf_left;
        C2D_TargetClear(target, COLOR_BG);
        C2D_SceneBegin(target);
        draw_text(ui, 12, 12, 0.48f, COLOR_TEXT, "TEXT INPUT");
        draw_text(ui, 12, 34, 0.34f, COLOR_MUTED, hint ? hint : "Enter text");
        C2D_DrawRectSolid(8, 65, 0, 384, 1, COLOR_BORDER);
        draw_text_wrap(ui, 12, 82, 0.44f, COLOR_ACCENT, 376.0f, g_keyboard_buffer);
        draw_text(ui, 12, 207, 0.30f, COLOR_DIM, "Tap keys below. START cancels.");
    }

    ui->text_buf = ui->text_buf_left;
    C2D_TargetClear(ui->bottom, COLOR_BG2);
    C2D_SceneBegin(ui->bottom);
    char visible[52];
    size_t len = keyboard_text_length();
    size_t start = len > 46 ? len - 46 : 0;
    while (start < len && (((unsigned char)g_keyboard_buffer[start] & 0xC0) == 0x80)) start++;
    snprintf(visible, sizeof(visible), "%s", g_keyboard_buffer + start);
    C2D_DrawRectSolid(8, 5, 0, 304, 29, COLOR_PANEL);
    draw_text(ui, 13, 13, 0.36f, COLOR_TEXT, visible);

    if (!symbols) {
        const char *row1 = "qwertyuiop";
        const char *row2 = "asdfghjkl";
        const char *row3 = "zxcvbnm";
        for (int i = 0; i < 10; i++) {
            char label[2] = {row1[i], '\0'};
            keyboard_button(ui, 8 + i * 30, 40, 28, 28, label, false);
        }
        for (int i = 0; i < 9; i++) {
            char label[2] = {row2[i], '\0'};
            keyboard_button(ui, 22 + i * 31, 71, 28, 28, label, false);
        }
        keyboard_button(ui, 8, 102, 42, 28, "Shift", uppercase);
        for (int i = 0; i < 7; i++) {
            char label[2] = {row3[i], '\0'};
            keyboard_button(ui, 54 + i * 30, 102, 28, 28, label, false);
        }
        keyboard_button(ui, 268, 102, 44, 28, "Bksp", false);
    } else {
        const char *row1 = "1234567890";
        const char *row2 = "@#$&-+()'";
        const char *row3 = ".:/_?!;=";
        for (int i = 0; i < 10; i++) {
            char label[2] = {row1[i], '\0'};
            keyboard_button(ui, 8 + i * 30, 40, 28, 28, label, false);
        }
        for (int i = 0; i < 9; i++) {
            char label[2] = {row2[i], '\0'};
            keyboard_button(ui, 22 + i * 31, 71, 28, 28, label, false);
        }
        for (int i = 0; i < 8; i++) {
            char label[2] = {row3[i], '\0'};
            keyboard_button(ui, 8 + i * 34, 102, 32, 28, label, false);
        }
        keyboard_button(ui, 278, 102, 34, 28, "BS", false);
    }

    keyboard_button(ui, 8, 137, 58, 27, symbols ? "ABC" : "123", false);
    keyboard_button(ui, 70, 137, 170, 27, "Space", false);
    keyboard_button(ui, 244, 137, 68, 27, "Clear", false);
    keyboard_button(ui, 8, 170, 146, 31, "Cancel", false);
    keyboard_button(ui, 166, 170, 146, 31, "OK", true);
    C3D_FrameEnd(0);
}

bool ui_prompt_text(Ui *ui, const char *hint, const char *initial, char *out, size_t out_len) {
    if (!ui || !out || out_len == 0 || out_len > sizeof(g_keyboard_buffer)) return false;

    memset(g_keyboard_buffer, 0, sizeof(g_keyboard_buffer));
    if (initial && initial[0])
        snprintf(g_keyboard_buffer, sizeof(g_keyboard_buffer), "%s", initial);
    bool symbols = false;
    bool uppercase = false;
    bool accepted = false;

    while (aptMainLoop()) {
        hidScanInput();
        u32 keys_down = hidKeysDown();
        if (keys_down & KEY_START) break;

        touchPosition touch;
        hidTouchRead(&touch);
        if (keys_down & KEY_TOUCH) {
            int x = touch.px;
            int y = touch.py;
            if (y >= 170 && y < 202) {
                if (x < 160) break;
                snprintf(out, out_len, "%s", g_keyboard_buffer);
                accepted = true;
                break;
            } else if (y >= 137 && y < 164) {
                if (x < 68) symbols = !symbols;
                else if (x < 242) keyboard_append(" ", out_len);
                else g_keyboard_buffer[0] = '\0';
            } else if (y >= 102 && y < 130) {
                if (!symbols && x < 52) uppercase = !uppercase;
                else if (!symbols && x >= 268) keyboard_backspace();
                else if (!symbols && x >= 54 && x < 262) {
                    int i = (x - 54) / 30;
                    if (i >= 0 && i < 7) {
                        static const char row[] = "zxcvbnm";
                        char value[2] = {row[i], '\0'};
                        if (uppercase) value[0] = (char)(value[0] - 'a' + 'A');
                        keyboard_append(value, out_len);
                        uppercase = false;
                    }
                } else if (symbols && x >= 8 && x < 312) {
                    if (x >= 278) {
                        keyboard_backspace();
                    } else {
                        int i = (x - 8) / 34;
                        static const char row[] = ".:/_?!;=";
                        if (i >= 0 && i < 8) {
                            char value[2] = {row[i], '\0'};
                            keyboard_append(value, out_len);
                        }
                    }
                }
            } else if (y >= 71 && y < 99) {
                int i = (x - 22) / 31;
                if (i >= 0 && i < 9 && x >= 22 && x < 301) {
                    static const char row[] = "asdfghjkl";
                    if (!symbols) {
                        char value[2] = {row[i], '\0'};
                        if (uppercase) value[0] = (char)(value[0] - 'a' + 'A');
                        keyboard_append(value, out_len);
                        uppercase = false;
                    } else {
                        static const char symbols_row[] = "@#$&-+()'";
                        char value[2] = {symbols_row[i], '\0'};
                        keyboard_append(value, out_len);
                    }
                }
            } else if (y >= 40 && y < 68) {
                int i = (x - 8) / 30;
                if (i >= 0 && i < 10 && x >= 8 && x < 308) {
                    char value[2];
                    if (symbols) value[0] = i == 9 ? '0' : (char)('1' + i);
                    else {
                        value[0] = "qwertyuiop"[i];
                        if (uppercase) value[0] = (char)(value[0] - 'a' + 'A');
                    }
                    value[1] = '\0';
                    keyboard_append(value, out_len);
                    if (!symbols) uppercase = false;
                }
            }
        }

        keyboard_draw(ui, hint, symbols, uppercase);
        gspWaitForVBlank();
    }

    return accepted;
}

bool ui_prompt_int(Ui *ui, const char *hint, int initial, int min_val, int max_val, int *out) {
    char buf[32];
    snprintf(buf, sizeof(buf), "%d", initial);
    if (!ui_prompt_text(ui, hint, buf, buf, sizeof(buf))) return false;
    int val = atoi(buf);
    if (val < min_val) val = min_val;
    if (val > max_val) val = max_val;
    *out = val;
    return true;
}

bool ui_prompt_float(Ui *ui, const char *hint, float initial, float min_val, float max_val, float *out) {
    char buf[32];
    snprintf(buf, sizeof(buf), "%.2f", initial);
    if (!ui_prompt_text(ui, hint, buf, buf, sizeof(buf))) return false;
    float val = (float)atof(buf);
    if (val < min_val) val = min_val;
    if (val > max_val) val = max_val;
    *out = val;
    return true;
}
