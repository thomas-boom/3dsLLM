# TODO — 3dsLLM

Goal: a **New Nintendo 3DS** client for local LLM servers (Ollama, LM Studio, vLLM) that uses the New 3DS's extra memory, with a 3DS-native UI.

> Key finding: the extra RAM is **not** available to `.3dsx` homebrew launched from the Homebrew Launcher. The memory mode is fixed at FIRM launch, and larger application regions must be declared in the title's **NCCH extended header**. Target deliverable is therefore an installable **`.cia`** built with `makerom` (plus a small `.3dsx` fallback build for development/compat).

---

## 0. Scope and decisions

- [x] Pick primary protocol: **OpenAI-compatible `/v1/chat/completions`** (works on all three servers; lowest implementation cost).
- [x] Support OpenAI-compatible targets using a user-entered `IP:port` address (no server-vendor selector in the app):
  - [x] Ollama: `http://<host>:11434/v1/chat/completions` (no API key needed locally; set `OLLAMA_HOST=0.0.0.0:11434`).
  - [x] LM Studio: `http://<host>:1234/v1/chat/completions` (enable "Serve on LAN" / API server).
  - [x] vLLM: `http://<host>:8000/v1/chat/completions` (`vllm serve <model> --host 0.0.0.0 --port 8000`; optional `--api-key`).
- [x] Decide MVP feature set: single chat, streaming tokens, server/model selection, editable system prompt, save/load chat log. *(Single chat, server/model selection, editable system prompt, in-memory 5-chat history, SD chat log append, and best-effort stream handling implemented; hardware/live validation pending.)*
- [x] Decide fallback matrix:
  - [x] Primary: New 3DS only, CIA, `SystemModeExt: 124MB`, 804 MHz + L2 cache enabled. *(Use the standard production allocation; 178MB is unnecessary for current fixed buffers and may reduce emulator compatibility.)*
  - [x] Secondary: none (user requested no Old 3DS fallback).
  - [x] Dev/fallback: none for release; `.3dsx` dev-only iteration target retained internally.

## 1. Toolchain and project skeleton

- [x] Install devkitPro (`3ds-dev` group via `dkp-pacman -S 3ds-dev`) → devkitARM + libctru + citro3d/citro2d. *(Installed under `/opt/devkitpro`; set `DEVKITPRO=/opt/devkitpro` and `DEVKITARM=/opt/devkitpro/devkitARM` in build shells.)*
- [x] Install packaging tools: `makerom`, `bannertool`, `tex3ds`/`mkbcfnt`, and `3dslink`. *(Available under `/Users/thomasboom/.local/bin` and `/opt/devkitpro/tools/bin`; Citra is still not installed.)*
- [x] Create project layout:
  - [x] `source/main.c` — app loop, services init/exit.
  - [x] `source/net.c` — Wi-Fi/httpc wrapper.
  - [ ] `source/api.c` — request build + SSE/JSON response parsing. *(Currently in `net.c`; split later.)*
  - [x] `source/ui.c` — citro2d screens, text layout, input.
  - [x] `source/config.c` — settings from `sdmc:/3ds/3dsLLM/config.json`.
  - [x] `resources/*.rsf`, `resources/icon.png`, `resources/banner.png`, `resources/banner.wav` for CIA.
- [x] Start from `devkitPro/3ds-examples` patterns (`network/http`, `graphics/citro2d`, `input`, `sdmc`, `applets/swkbd`).
- [x] Makefile targets: `3dsx` (fast dev), `cia` (extended memory release), `citra`, `3dslink`, `clean`, `font`, `dist`.
- [x] Library link order: `-lcitro2d -lcitro3d -lctru -lm` (highest abstraction first).

## 2. New 3DS memory configuration (critical path)

- [x] Understand the hardware reality (3dbrew memory layout):
  - [x] Old 3DS: 64 MB APPLICATION (APPMEMTYPE 0); "extended" 96/80/72 MB modes exist but require a FIRM launch with that mode.
  - [x] New 3DS: default 124 MB (APPMEMTYPE 6); **178 MB is APPMEMTYPE 7 / exheader Flag2 = 2 ("Dev1")**.
  - [x] Access to the larger region is granted **only when the extended header says so**.
  - [x] `.3dsx` under HBL cannot request it — all homebrew share the launcher's process/memory mode.
- [x] Build CIA with `makerom` + RSF containing: *(Built successfully with the installed devkitPro toolchain; CIA packaging now tracks RSF, banner, and icon changes.)*
  - [x] `SystemModeExt : 124MB` (standard New 3DS production mode; reject/fallback on Old 3DS).
  - [x] `CpuSpeed : 804MHz`, `EnableL2Cache : true`, optionally `CanAccessCore2 : true`.
  - [x] Service access includes at least `http:C`, `soc:U`, `ssl:C`, plus UI/FS services (`apt:u`, `hid:USER`, `gsp:crt0`, `fs:USER` as needed).
  - [x] Valid unique Title ID / product code / SMDH icon and banner. *(Assets/RSF present; bannertool/makerom/hardware validation still required.)*
- [x] Add a runtime model check with `APT_CheckNew3DS()` (libctru): show a clear "New 3DS required" message/warning instead of crashing on Old 3DS. *(Warning shown at startup; hard block/fallback build still optional.)*
- [~] Budget memory explicitly (124 MB is the region, not all usable heap): *(Linked code/data/BSS is about 1.6 MB including the 1 MB socket arena; full runtime audit on New 3DS still required.)*
  - [ ] Reserve space for code/rodata/bss, stack, citro3d LINEAR/VRAM framebuffers, and httpc/socket buffers.
  - [x] Fixed-size arenas for: JSON token pool, response buffer, conversation history, UI text cache. *(Fixed-size arrays/buffers; no dynamic JSON token pool yet.)*
  - [x] Cap history and response buffers (e.g. 32–64 KB visible scrollback, optional SD-card log) to avoid unbounded growth during long generations. *(History capped to 5 in-memory, response fixed, SD chat log append added.)*
  - [ ] Log peak heap / linear allocation in debug builds and assert against a chosen ceiling.
- [ ] Verify on real New 3DS hardware that allocations above ~64 MB actually succeed (Citra does not faithfully emulate exheader memory modes).

## 3. Network layer (libctru)

- [x] Init sequence: `socInit(linearBuffer, size)` → `httpcInit(0)` (default proxy) → `sslcInit(0)` only if HTTPS is used; reverse on exit. *(HTTP only; sslc not used yet.)*
- [x] Note 3DS Wi-Fi is 2.4 GHz 802.11b/g/n — server must be on the same LAN; WPA3-only / 5 GHz-only networks won't work. *(Documented.)*
- [~] Implement `http_request()` with: *(Basic httpc GET/POST, cancel flag, status codes, HTTPS toggle path; robust timeout/watchdog/threading still pending.)*
  - [x] `httpcOpenContext(&ctx, HTTPC_METHOD_POST, url, 0/1)`.
  - [x] Headers: `Content-Type: application/json`, optional `Authorization: Bearer <key>` for vLLM/API key.
  - [~] `httpcBeginRequest()` → `httpcGetResponseStatusCodeTimeout()` (non-blocking/timeout path, no infinite hangs). *(Polling/download loop with cancel/sleep; explicit timeout API/hard watchdog still needed.)*
  - [x] Error mapping for DNS/Wi-Fi down/timeout/4xx/5xx with readable on-screen messages. *(Basic mapping implemented; real-network validation pending.)*
- [ ] Streaming path: poll `httpcGetDownloadSizeState()` and read newly available bytes with `httpcReceiveData()` / `httpcDownloadData()` into a small ring buffer; never block the UI thread for a whole response.
- [x] Settings screen: combined custom server `IP:port`, model name, API key (optional), system prompt, HTTPS toggle, stream toggle, max tokens, temperature, history.
- [x] Security: default to LAN HTTP; document HTTPS caveats (3DS TLS/root-CA age, cert bundle), never hardcode real cloud keys.
- [ ] Optional: vendor a tiny CA bundle for HTTPS and test with a local server; keep HTTP as the documented simple path.

## 4. API client

- [x] Build request JSON with a fixed buffer + escaped strings (user prompt, system prompt, model name):
  - [x] `POST /v1/chat/completions`
  - [x] `{"model":"...", "messages":[{"role":"system","content":"..."},{"role":"user","content":"..."}], "stream":..., "max_tokens":N, "temperature":T}` *(Builder in `llm.c`; stream flag wired in request builder, runtime SSE handling still pending.)*
- [x] Parse streaming SSE responses: *(Best-effort implemented: collects SSE response, extracts `data:` content and `[DONE]`, appends final content. Live incremental UI rendering is limited by current blocking loop.)*
  - [x] Split on `\n\n`/lines, handle `data: {...}` frames and `data: [DONE]`.
  - [x] Extract `choices[0].delta.content` and append to the output. *(Incremental on-screen token-by-token rendering not fully implemented due single-threaded httpc loop; final streamed content is shown.)*
  - [~] Handle fragmented frames across reads and multiple servers' tiny formatting differences. *(Basic line parsing and [DONE] detection; needs broader live-server validation.)*
- [x] Parse non-streaming responses as fallback: `choices[0].message.content`. *(Basic parser in `llm.c`; can be hardened with jsmn.)*
- [x] Implement `/v1/models` fetch for a model picker (Ollama, LM Studio, vLLM all expose it). *(Fetch+parse wired; basic picker prompt uses fetched first model/edit flow.)*
- [x] Show usage/error info when returned (`usage.prompt_tokens`, `usage.completion_tokens`, `error.message`). *(Parsed/displayed when present.)*
- [x] Capture server-reported `model` from response and display in conversation header.
- [ ] Optional later: Ollama-native `/api/tags`, `/api/generate`, `/api/show`; LM Studio native `/api/v1/models/load` for loading a model remotely.

## 5. JSON handling

- [~] Vendor a small C JSON parser (e.g. **jsmn**, single file, no dynamic allocation) and a minimal string builder/escaping helper. *(jsmn vendored; helpers added; full jsmn DOM/token parsing not yet replacing string scans.)*
- [~] Token pool sizing: enough for a streaming chunk + chat history; reset per frame, avoid `realloc` churn. *(Fixed buffers used; explicit jsmn token pool/reset not implemented.)*
- [x] Write unit/host tests for escaping quotes/newlines/UTF-8 and for malformed/truncated JSON. *(Host tests in `tests/` for escape/build/parse/SSE/history/config/validation.)*
- [x] Validate model names/paths from config before injecting into JSON (avoid broken requests).

## 6. UI/UX (citro2d)

**Screen layout contract:** top screen is **read-only conversation**; bottom screen is **input/compose only**.

- [x] Top screen: scrolling conversation with word wrap, role labels, live token output while streaming. Never place editable controls here. *(Scrolling transcript/roles/wrap/header done; true token-by-token live render limited by blocking network loop.)*
- [~] Bottom screen: compose area showing the draft prompt, a large **Type** button, and Send / Clear / Stop controls. Status (Wi-Fi, server, model, tokens/s, memory) is a thin footer here, not mixed into the transcript. *(Compose/buttons/status present; touch areas added; real tokens/s/memory metrics pending.)*
- [x] Text input uses an **in-app touch keyboard** drawn with Citro2D:
  - [x] Tap **Type** or a settings row to open QWERTY/symbol keys with Shift, Space, Backspace, Clear, Cancel, and OK.
  - [x] Keep rendering the input preview while polling touch/HOME/power events; do not call the system keyboard applet.
  - [x] Bound input to the field's output buffer, then return to chat/settings on submit.
  - [x] Handle cancel/empty input without clearing the existing draft or setting.
- [x] Avoid dependence on the system `swkbd` applet. *(Azahar diagnostic shows its LLE keyboard title `000400300000c802` is missing from the emulated NAND immediately before the emulator service crash.)*
- [x] Fonts: use the built-in blocky 3DS system font; no custom BCFNT asset is required.
- [~] Touch + button navigation, "busy" spinner, cancel/stop generation button (drop the httpc context). *(Button+basic touch navigation and cancel flag implemented; spinner/true interruptible httpc context cancellation still limited.)*
- [x] Persist config and chat logs under `sdmc:/3ds/3dsLLM/` with error handling for missing/unwritable SD. *(Config save/load + chat log append implemented; persistent history snapshots still in-memory only.)*

## 7. Performance and stability

- [~] Move network/JSON work off the render thread if needed (libctru threads example); protect shared buffers with locks. *(Chat requests run on a worker with a private `AppState` snapshot; results are copied to the render thread after join. Model-list fetch remains synchronous.)*
- [x] Avoid large `malloc`/`free` cycles; prefer preallocated pools and reuse. *(The network socket arena is statically allocated and aligned; app code has no explicit malloc/free cycles.)*
- [x] Poll input during streaming so the app stays responsive and HOME button/applet rules are respected. *(The main loop keeps drawing and checking APT/input while the network worker receives data; B cancels the active request.)*
- [~] Add watchdog timeouts for connect, first token, and inter-token stalls. *(15-second response-header timeout, 60-second first-data watchdog, and 30-second no-data watchdog; these track received bytes rather than parsed tokens.)*
- [x] Gracefully handle sleep/power loss: checkpoint conversation to SD periodically. *(Text snapshot written through a temporary file every 30 seconds and on APT suspend/sleep/exit hooks; completed messages are also appended to chat.log.)*

## 8. Test plan

- [~] Host-side harness: compare requests/responses against `curl` examples from Ollama/LM Studio/vLLM docs. *(Host unit tests added; live curl/backend matrix still pending in this env.)*
- [ ] Citra: UI iteration, 3dsx build, mock server responses. *(Blocked: devkitPro/Citra not installed here.)*
- [ ] Real New 3DS: CIA install via FBI, confirm 124 MB mode, Wi-Fi handshake, streaming, long conversation (memory leak check). *(Blocked: no hardware.)*
- [x] Real Old 3DS/2DS: confirm graceful "unsupported" message (if distributing fallback builds). *(No fallback build by request; app shows New 3DS-required warning at startup.)*
- [ ] Test against all three backends: Ollama (LAN bind), LM Studio (server enabled), vLLM (host bind + optional API key). *(Blocked: no local servers/network test setup.)*
- [~] Test failure cases: server offline, wrong port, model not loaded, 404/401, truncated SSE, very long prompt. *(Some error handling + host parser tests; live failure matrix pending.)*

## 9. Packaging and docs

- [x] Produce `3dsLLM.cia` (release, 124 MB New 3DS) in the Makefile; `.3dsx` is dev-only, not a release artifact. *(CIA and `.3dsx` builds succeed with the installed toolchain; hardware validation remains outstanding.)*
- [x] Generate icon/banner with `bannertool`; validate SMDH. *(CIA packaging completed successfully with the installed bannertool/makerom.)*
- [x] Expand `README.md`:
  - [x] "New 3DS required for 124 MB CIA" warning and why.
  - [x] Server setup commands for Ollama / LM Studio / vLLM.
  - [x] How to install CIA (FBI), where config/logs live, controls.
  - [x] Troubleshooting: 2.4 GHz Wi-Fi, API server bind address, HTTPS/certs, model not loaded.
- [x] Keep the existing MIT `LICENSE`; note vendored parser license in `THIRD_PARTY.md`.
- [ ] Tag a first release with both artifacts + checksums.

## 10. Stretch goals (post-MVP)

- [ ] Compress/bridge mode: small PC proxy that translates OpenAI SSE into a simpler 3DS-friendly protocol when memory is tight.
- [ ] Vision input (3DS camera → base64 image) against vision-capable models.
- [ ] SD-card RAG / document viewer that feeds local text into the prompt.
- [ ] Native Ollama API parity: pull/list models from the 3DS.
- [ ] TLS 1.2 with pinned/local CA and optional API-key storage.
- [ ] Use New 3DS core 2 for background JSON parsing / prefetch.

---

## References consulted

- [3dbrew — Memory layout (FCRAM regions; APPMEMTYPE 6=124 MB, 7=178 MB)](https://www.3dbrew.org/wiki/Memory_layout)
- [3dbrew — NCCH Extended Header (New3DS System Mode values; Flag1 CPU/cache bits)](https://www.3dbrew.org/wiki/NCCH/Extended_Header)
- [3dbrew — Makerom / RSF packaging](https://www.3dbrew.org/wiki/Makerom)
- [devkitPro — Getting Started (devkitARM, `3ds-dev`)](https://devkitpro.org/wiki/Getting_Started)
- [devkitPro — 3ds-examples (network, graphics, swkbd, sdmc)](https://github.com/devkitPro/3ds-examples)
- [libctru — HTTPC API](https://github.com/devkitPro/libctru)
- [Ollama — OpenAI compatibility](https://docs.ollama.com/api/openai-compatibility)
- [LM Studio — REST API / OpenAI-compatible endpoints](https://lmstudio.ai/docs/developer/rest-api)
- [vLLM — OpenAI-compatible server](https://docs.vllm.ai/en/latest/serving/online_serving/)
- [Luma3DS issue #1862 — why 3dsx can't switch memory mode after launch](https://github.com/LumaTeam/Luma3DS/issues/1862)
