#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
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
    assert(strstr(buf, "pocket-sized 3DS AI"));
}

static void test_repeated_prompt_keeps_current_and_prior_turn(void) {
    AppState app;
    app_state_init(&app);
    snprintf(app.config.model, sizeof(app.config.model), "test-model");
    app_push_message(&app, ROLE_USER, "whatsup");
    app_push_message(&app, ROLE_ASSISTANT, "first reply");
    app_push_message(&app, ROLE_USER, "whatsup");
    char buf[4096];
    int n = llm_build_chat_request(&app, "whatsup", buf, sizeof(buf));
    assert(n > 0);
    const char *first_user = strstr(buf, "\"role\":\"user\"");
    assert(first_user != NULL);
    const char *second_user = strstr(first_user + 1, "\"role\":\"user\"");
    assert(second_user != NULL);
    assert(strstr(buf, "first reply") != NULL);
    assert(strstr(second_user, "whatsup") != NULL);
}

static void test_request_retains_twenty_five_replies(void) {
    AppState app;
    app_state_init(&app);
    snprintf(app.config.model, sizeof(app.config.model), "test-model");
    for (int i = 0; i < 25; i++) {
        app.messages[app.message_count].role = ROLE_USER;
        snprintf(app.messages[app.message_count++].text, MAX_MESSAGE_LEN, "question-%d", i);
        app.messages[app.message_count].role = ROLE_ASSISTANT;
        snprintf(app.messages[app.message_count++].text, MAX_MESSAGE_LEN, "answer-%d", i);
    }
    app.messages[app.message_count].role = ROLE_USER;
    snprintf(app.messages[app.message_count++].text, MAX_MESSAGE_LEN, "next question");

    char *buf = malloc(MAX_REQUEST_LEN);
    assert(buf != NULL);
    int n = llm_build_chat_request(&app, "next question", buf, MAX_REQUEST_LEN);
    assert(n > 0 && (size_t)n < MAX_REQUEST_LEN);
    assert(strstr(buf, "answer-0") != NULL);
    assert(strstr(buf, "answer-24") != NULL);
    assert(strstr(buf, "next question") != NULL);

    // Worst-case JSON escaping doubles quotes and backslashes. Verify the
    // bounded 25-turn context still fits the smaller fixed request buffer.
    app_state_init(&app);
    snprintf(app.config.model, sizeof(app.config.model), "test-model");
    char quoted[385];
    memset(quoted, '"', sizeof(quoted) - 1);
    quoted[sizeof(quoted) - 1] = '\0';
    for (int i = 0; i < 25; i++) {
        app.messages[app.message_count].role = ROLE_USER;
        snprintf(app.messages[app.message_count++].text, MAX_MESSAGE_LEN, "%s", quoted);
        app.messages[app.message_count].role = ROLE_ASSISTANT;
        snprintf(app.messages[app.message_count++].text, MAX_MESSAGE_LEN, "%s", quoted);
    }
    app.messages[app.message_count].role = ROLE_USER;
    snprintf(app.messages[app.message_count++].text, MAX_MESSAGE_LEN, "next question");
    n = llm_build_chat_request(&app, "next question", buf, MAX_REQUEST_LEN);
    assert(n > 0 && (size_t)n < MAX_REQUEST_LEN);
    free(buf);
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

static void test_parse_chat_response_ignores_unrelated_content_and_accepts_parts(void) {
    const char *json = "{\"metadata\":{\"content\":null},\"model\":\"m2\","
                       "\"choices\":[{\"message\":{\"content\":["
                       "{\"type\":\"text\",\"text\":\"Hello \"},"
                       "{\"type\":\"text\",\"text\":\"again\"}]}}]}";
    LlmResponse r;
    assert(llm_parse_chat_response(json, &r));
    assert(strcmp(r.model, "m2") == 0);
    assert(strcmp(r.content, "Hello again") == 0);
}

static void test_parse_chat_response_decodes_unicode(void) {
    const char *json = "{\"choices\":[{\"message\":{\"content\":\"caf\\u00e9 \\ud83d\\ude42\"}}]}";
    LlmResponse r;
    assert(llm_parse_chat_response(json, &r));
    assert(strcmp(r.content, "caf\xC3\xA9 \xF0\x9F\x99\x82") == 0);
}

static void test_lm_studio_chat_completion_shape(void) {
    const char *json = "{\"id\":\"chatcmpl-test\",\"object\":\"chat.completion\","
        "\"model\":\"liquid/lfm2.5-1.2b\",\"choices\":[{\"index\":0,"
        "\"message\":{\"role\":\"assistant\",\"content\":"
        "\"Hmm, I didn't hear you! Just here to chat and be helpful. What's on your mind?\","
        "\"reasoning_content\":\"\",\"tool_calls\":[]},\"finish_reason\":\"stop\"}],"
        "\"usage\":{\"prompt_tokens\":97,\"completion_tokens\":24,\"total_tokens\":121}}";
    LlmResponse r;
    assert(llm_parse_chat_response(json, &r));
    assert(strcmp(r.content, "Hmm, I didn't hear you! Just here to chat and be helpful. What's on your mind?") == 0);
    assert(strcmp(r.model, "liquid/lfm2.5-1.2b") == 0);
}

static void test_strip_non_ascii_output(void) {
    char text[] = "Favorite color? \xF0\x9F\x8E\xA8 yep!";
    llm_strip_non_ascii(text);
    assert(strcmp(text, "Favorite color?  yep!") == 0);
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

    const char *escaped = "data: {\"choices\":[{\"delta\":{\"content\":\"say \\\"hi\\\"\\nnow \\u263a\"}}]}\n\n";
    n = llm_sse_extract_content(escaped, out, sizeof(out), &done);
    assert(n > 0);
    assert(strcmp(out, "say \"hi\"\nnow \xE2\x98\xBA") == 0);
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
    char host[MAX_HOST_LEN];
    uint16_t port = 0;
    assert(llm_parse_server_address("192.168.1.20:11434", host, sizeof(host), &port));
    assert(strcmp(host, "192.168.1.20") == 0 && port == 11434);
    assert(llm_parse_server_address("my-pc.local:1234", host, sizeof(host), &port));
    assert(strcmp(host, "my-pc.local") == 0 && port == 1234);
    assert(!llm_parse_server_address("192.168.1.20", host, sizeof(host), &port));
    assert(!llm_parse_server_address("192.168.1.20:0", host, sizeof(host), &port));
    assert(!llm_parse_server_address("192.168.1.20:65536", host, sizeof(host), &port));
    assert(!llm_parse_server_address("http://192.168.1.20:1234", host, sizeof(host), &port));
}

int main(void) {
    test_json_escape();
    test_build_request();
    test_repeated_prompt_keeps_current_and_prior_turn();
    test_request_retains_twenty_five_replies();
    test_parse_chat_response();
    test_parse_chat_response_ignores_unrelated_content_and_accepts_parts();
    test_parse_chat_response_decodes_unicode();
    test_lm_studio_chat_completion_shape();
    test_strip_non_ascii_output();
    test_parse_models();
    test_sse();
    test_history();
    test_validation();
    printf("ok\n");
    return 0;
}
