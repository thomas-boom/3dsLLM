CC ?= cc
CFLAGS := -Wall -Wextra -Werror -std=c11 -I. -Istubs -I../include -DAPP_TEST
SRC_LLM := ../source/app.c ../source/llm.c test_llm.c
SRC_CFG := ../source/app.c ../source/config.c test_config.c
CFG_DEFS := -DAPP_CONFIG_DIR_PATH='"/tmp/3dsllm-test-cfg"' -DAPP_CONFIG_FILE_PATH='"/tmp/3dsllm-test-cfg/config.json"'

all: test_llm test_config
	./test_llm
	./test_config
	python3 test_server_check.py

test_llm: $(SRC_LLM)
	$(CC) $(CFLAGS) -o $@ $(SRC_LLM)

test_config: $(SRC_CFG)
	$(CC) $(CFLAGS) $(CFG_DEFS) -o $@ $(SRC_CFG)

clean:
	rm -f test_llm test_config
