#pragma once

#include "app.h"

bool net_init(AppState *app);
void net_exit(void);
bool net_fetch_models(AppState *app, char out_models[][MAX_MODEL_LEN], size_t max_models, size_t *out_count);
bool net_chat_completion(AppState *app);
void net_cancel_active(void);
u64 net_last_progress_ticks(void);
