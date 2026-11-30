#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>

#define APP_CONFIG_DIR_PATH "/tmp/3dsllm-test-cfg"
#define APP_CONFIG_FILE_PATH "/tmp/3dsllm-test-cfg/config.json"
#include "config.h"

int main(void) {
    mkdir("/tmp/3dsllm-test-cfg", 0777);
    unlink(APP_CONFIG_FILE_PATH);
    AppState app;
    app_state_init(&app);
    snprintf(app.config.host, sizeof(app.config.host), "1.2.3.4");
    app.config.port = 1234;
    snprintf(app.config.model, sizeof(app.config.model), "m");
    app.config.max_tokens = 99;
    app.config.temperature = 1.25f;
    snprintf(app.config.system_prompt, sizeof(app.config.system_prompt), "sys");
    app.config.use_https = true;
    assert(config_save(&app));
    AppState loaded;
    app_state_init(&loaded);
    assert(config_load(&loaded));
    assert(strcmp(loaded.config.host, "1.2.3.4") == 0);
    assert(loaded.config.port == 1234);
    assert(strcmp(loaded.config.model, "m") == 0);
    assert(loaded.config.max_tokens == 99);
    assert(loaded.config.use_https == true);
    assert(strcmp(loaded.config.system_prompt, "sys") == 0);
    printf("ok\n");
    return 0;
}
