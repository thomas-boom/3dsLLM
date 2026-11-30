#include "config.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <errno.h>

#ifndef APP_CONFIG_DIR_PATH
#define APP_CONFIG_DIR_PATH APP_CONFIG_DIR
#endif
#ifndef APP_CONFIG_FILE_PATH
#define APP_CONFIG_FILE_PATH APP_CONFIG_PATH
#endif

static void ensure_parent(void) {
    mkdir("sdmc:/3ds", 0777);
    mkdir(APP_CONFIG_DIR_PATH, 0777);
}

bool config_ensure_dir(void) {
    ensure_parent();
    return true;
}

bool config_load(AppState *app) {
    ensure_parent();
    FILE *f = fopen(APP_CONFIG_FILE_PATH, "r");
    if (!f) {
        return config_save(app);
    }

    char line[512];
    while (fgets(line, sizeof(line), f)) {
        char key[64];
        char value[384];
        if (sscanf(line, "%63[^=]=%383[^\n]", key, value) != 2) continue;
        if (strcmp(key, "provider") == 0) app->config.provider = (ProviderKind)atoi(value);
        else if (strcmp(key, "host") == 0) snprintf(app->config.host, sizeof(app->config.host), "%.127s", value);
        else if (strcmp(key, "port") == 0) app->config.port = (uint16_t)atoi(value);
        else if (strcmp(key, "model") == 0) snprintf(app->config.model, sizeof(app->config.model), "%.95s", value);
        else if (strcmp(key, "api_key") == 0) snprintf(app->config.api_key, sizeof(app->config.api_key), "%.127s", value);
        else if (strcmp(key, "system_prompt") == 0) snprintf(app->config.system_prompt, sizeof(app->config.system_prompt), "%.255s", value);
        else if (strcmp(key, "stream") == 0) app->config.stream = atoi(value) != 0;
        else if (strcmp(key, "use_https") == 0) app->config.use_https = atoi(value) != 0;
        else if (strcmp(key, "max_tokens") == 0) app->config.max_tokens = atoi(value);
        else if (strcmp(key, "temperature") == 0) app->config.temperature = (float)atof(value);
    }

    fclose(f);
    if (app->config.provider >= PROVIDER_COUNT) app->config.provider = PROVIDER_OLLAMA;
    if (app->config.port == 0) app->config.port = provider_default_port(app->config.provider);
    // Clear values written by earlier builds as sample defaults, so they do
    // not look like user configuration on an existing SD card.
    if (strcmp(app->config.host, "192.168.1.50") == 0) app->config.host[0] = '\0';
    if (strcmp(app->config.model, "llama3.2:latest") == 0) app->config.model[0] = '\0';
    if (strcmp(app->config.system_prompt,
               "You are a helpful assistant running on a Nintendo 3DS client.") == 0)
        app->config.system_prompt[0] = '\0';
    if (app->config.max_tokens <= 0) app->config.max_tokens = 128;
    if (app->config.max_tokens > 2048) app->config.max_tokens = 2048;
    if (app->config.temperature < 0.f) app->config.temperature = 0.f;
    if (app->config.temperature > 2.f) app->config.temperature = 2.f;
    for (char *p = app->config.host; *p; p++) { if (*p==' ' || *p=='\n' || *p=='\r') { *p=0; break; } }
    for (char *p = app->config.model; *p; p++) { if (*p=='\n' || *p=='\r') { *p=0; break; } }
    config_save(app);
    return true;
}

bool config_save(const AppState *app) {
    ensure_parent();
    FILE *f = fopen(APP_CONFIG_FILE_PATH, "w");
    if (!f) return false;
    fprintf(f, "provider=%d\n", (int)app->config.provider);
    fprintf(f, "host=%s\n", app->config.host);
    fprintf(f, "port=%u\n", (unsigned)app->config.port);
    fprintf(f, "model=%s\n", app->config.model);
    fprintf(f, "api_key=%s\n", app->config.api_key);
    fprintf(f, "system_prompt=%s\n", app->config.system_prompt);
    fprintf(f, "stream=%d\n", app->config.stream ? 1 : 0);
    fprintf(f, "use_https=%d\n", app->config.use_https ? 1 : 0);
    fprintf(f, "max_tokens=%d\n", app->config.max_tokens);
    fprintf(f, "temperature=%.2f\n", app->config.temperature);
    fclose(f);
    return true;
}
