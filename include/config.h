#pragma once

#include "app.h"

bool config_ensure_dir(void);
bool config_load(AppState *app);
bool config_save(const AppState *app);
