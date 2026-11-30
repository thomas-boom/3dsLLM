# Host tests

These tests run on the host (macOS/Linux) with 3DS headers stubbed in `tests/stubs`.

```bash
make -C tests
```

Covers:
- JSON escaping and chat request building
- Non-streaming chat response parsing (content/model/usage)
- `/v1/models` response parsing
- SSE `data:` / `[DONE]` extraction helper
- Conversation history ring behavior
- Config save/load roundtrip (using temp paths)
- `IP:port` validation (including invalid/missing/out-of-range ports)
- Preflight checker model listing and bounded chat smoke request against mocked HTTP responses
