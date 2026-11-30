#pragma once

#include "app.h"

typedef struct {
    C3D_RenderTarget *top;
    C3D_RenderTarget *bottom;
    C2D_TextBuf text_buf;
    C2D_Font font;
    bool font_loaded;
} Ui;

bool ui_init(Ui *ui);
void ui_exit(Ui *ui);
void ui_draw(Ui *ui, const AppState *app);
bool ui_prompt_text(const char *hint, const char *initial, char *out, size_t out_len);
