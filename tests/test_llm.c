#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "llm.h"

static void test_json_escape(void) {
    char out[64];
    llm_json_escape("a\"b\\c\n\r\t", out, sizeof(out));
    assert(strcmp(out, "a\\\"b\\\\c\\n\\r\\t") == 0);
}

static void test_build_request(void) {
    AppState app;
    app_state_init(&app);
    snprintf(app.config.model, sizeof(app.config.model), "llama3.2:latest");
    app.config.max_tokens = 128;
    app.config.temperature = 0.5f;
    app.config.stream = false;
    char buf[2048];
    int n = llm_build_chat_request(&app, "hello \"3ds\"", buf, sizeof(buf));
    assert(n > 0);
    assert(strstr(buf, "\"model\":\"llama3.2:latest\""));
    assert(strstr(buf, "\"stream\":false"));
    assert(strstr(buf, "hello \\\"3ds\\\""));
    assert(strstr(buf, "\"max_tokens\":128"));
}

static void test_parse_chat_response(void) {
    const char *json = "{\"model\":\"m1\",\"choices\":[{\"message\":{\"role\":\"assistant\",\"content\":\"hi\\nthere\"}}],\"usage\":{\"prompt_tokens\":3,\"completion_tokens\":2}}";
    LlmResponse r;
    assert(llm_parse_chat_response(json, &r));
    assert(strcmp(r.model, "m1") == 0);
    assert(strcmp(r.content, "hi\nthere") == 0);
    assert(r.has_usage);
    assert(r.prompt_tokens == 3);
    assert(r.completion_tokens == 2);
}

static void test_parse_models(void) {
    const char *json = "{\"data\":[{\"id\":\"a\"},{\"id\":\"b\"}]}";
    char models[4][MAX_MODEL_LEN];
    size_t count = 0;
    assert(llm_parse_models_response(json, models, 4, &count));
    assert(count == 2);
    assert(strcmp(models[0], "a") == 0);
    assert(strcmp(models[1], "b") == 0);
}

static void test_sse(void) {
    const char *sse = "data: {\"choices\":[{\"delta\":{\"content\":\"Hel\"}}]}\n\n"
                      "data: {\"choices\":[{\"delta\":{\"content\":\"lo\"}}]}\n\n"
                      "data: [DONE]\n\n";
    char out[64];
    bool done = false;
    size_t n = llm_sse_extract_content(sse, out, sizeof(out), &done);
    assert(n == 5);
    assert(strcmp(out, "Hello") == 0);
    assert(done);
}

static void test_history(void) {
    AppState app;
    app_state_init(&app);
    app_push_message(&app, ROLE_USER, "u1");
    app_push_message(&app, ROLE_ASSISTANT, "a1");
    app_history_save_current(&app);
    assert(app.history_count == 1);
    app.message_count = 0;
    app_history_load(&app, 0);
    assert(app.message_count == 2);
    assert(strcmp(app.messages[0].text, "u1") == 0);
}

static void test_validation(void) {
    assert(llm_validate_model_name("llama3.2:latest"));
    assert(llm_validate_model_name("gpt-4o-mini"));
    assert(!llm_validate_model_name(""));
    assert(!llm_validate_model_name("bad\"quote"));
    assert(llm_validate_host("192.168.1.2"));
    assert(llm_validate_host("my-host.local"));
    assert(!llm_validate_host(""));
    assert(!llm_validate_host("bad host"));
}

int main(void) {
    test_json_escape();
    test_build_request();
    test_parse_chat_response();
    test_parse_models();
    test_sse();
    test_history();
    test_validation();
    printf("ok\n");
    return 0;
}
