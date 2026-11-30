#pragma once

#include "app.h"

typedef struct {
    C3D_RenderTarget *top;
    C3D_RenderTarget *top_right;
    C3D_RenderTarget *bottom;
    C2D_TextBuf text_buf;
    C2D_TextBuf text_buf_left;
    C2D_TextBuf text_buf_right;
    C2D_SpriteSheet logo_sheet;
    C2D_Image logo_image;
} Ui;

bool ui_init(Ui *ui);
void ui_exit(Ui *ui);
void ui_draw(Ui *ui, const AppState *app);
size_t ui_conversation_max_scroll(const AppState *app);
void ui_draw_splash(Ui *ui, const char *status, unsigned progress);
bool ui_prompt_text(Ui *ui, const char *hint, const char *initial, char *out, size_t out_len);
bool ui_prompt_int(Ui *ui, const char *hint, int initial, int min_val, int max_val, int *out);
bool ui_prompt_float(Ui *ui, const char *hint, float initial, float min_val, float max_val, float *out);
