# 3dsLLM

[![New 3DS][platform-badge]](#requirements) [![Build][build-badge]](#build) [![Controls][controls-badge]](#buttons) [![MIT][license-badge]](#license)

Chat with a local LLM server from a **New Nintendo 3DS**. 3dsLLM talks to **Ollama**, **LM Studio**, **vLLM**, or any OpenAI-compatible server on your LAN using `/v1/chat/completions` — no cloud account required.

- **CIA-only target:** built for New 3DS extended memory (178MB). No Old 3DS fallback, no `.3dsx` release target.
- **Top screen:** read-only conversation transcript in JetBrains Mono. Header shows configured model and server-reported loaded model.
- **Bottom screen:** compose box plus on-screen button shortcuts for Type / Send / Clear / Stop.
- **Settings:** `SELECT` opens a settings screen for provider, host, port, model, API key, system prompt, streaming, HTTPS toggle, max tokens, temperature, and history.
- **History:** remembers the last 5 conversations in the current session; open with `D-Pad Right` or Settings > History.
- **Config:** saved to SD card, so settings survive a reboot.

> Early-stage scaffold: the UI and blocking HTTP chat flow work; streaming and cancellation still need hardware validation. See [Status & limitations](#status--limitations).

## Buttons

The bottom screen shows two rows of clickable-looking shortcuts. Physical 3DS buttons do the same thing:

```
┌────────────────────────────────────────────────┐
│ [A] Type   [Y] Send   [X] Clear   [B] Stop     │
│ [L] Model  [R] Host   [SEL] Set   [D>] Hist    │
└────────────────────────────────────────────────┘
```

| Button | In chat | In settings / history |
|---|---|---|
| <kbd>A</kbd> | Open the 3DS software keyboard to edit the draft | Settings: edit the highlighted item. History: load the selected conversation |
| <kbd>Y</kbd> | Send the draft to the server | — |
| <kbd>X</kbd> | **New chat**: save current conversation to history and clear the transcript | — |
| <kbd>B</kbd> | Stop / cancel generation | Close the settings or history screen |
| <kbd>L</kbd> | Edit the model name with the keyboard | — |
| <kbd>R</kbd> | Edit the server host/IP with the keyboard | — |
| <kbd>SELECT</kbd> | Open settings | Close settings |
| <kbd>D-Pad</kbd> | <kbd>Right</kbd> opens history (shortcut) | Move the highlight up/down |
| <kbd>START</kbd> | Exit (saves current conversation to history first) | Close the history screen |

The history screen keeps up to 5 conversations for the current session; <kbd>A</kbd> loads one, <kbd>B</kbd> closes the list. It can also be opened from **SELECT → History**.

## Requirements

- **Hardware:** New 3DS / New 2DS for the 178 MB CIA build. The `.3dsx` build runs from Homebrew Launcher (useful for UI testing) but cannot request extended memory.
- **Network:** 3DS Wi-Fi is 2.4 GHz only. The 3DS and the LLM server must be on the same LAN.
- **Server:** Ollama, LM Studio, vLLM, or another server exposing the OpenAI-compatible chat API over plain HTTP.
- **Toolchain:** devkitPro with `devkitARM`, `libctru`, `citro2d`/`citro3d`.
- **Optional:** `bannertool` + `makerom` (CIA), `3dslink` (network install), `citra-qt` (emulator).

On macOS/Linux with devkitPro pacman:

```bash
sudo dkp-pacman -S 3ds-dev
```

## Build

Generate the bundled JetBrains Mono font once (needs `mkbcfnt` and the downloaded TTF):

```bash
make font
```

Then build:

```bash
make           # builds CIA (default)
make cia       # release build: 3dsLLM.cia (New 3DS, 178 MB mode)
make dist      # copies CIA to dist/
make test      # host-side tests (no devkitPro required)
make clean     # remove build artifacts
```

| Target | What it does |
|---|---|
| `make` / `make cia` | Package New 3DS 178MB CIA using `resources/3dsLLM.rsf`, banner, and icon |
| `make 3dslink` | Build dev 3dsx and send to 3DS (dev convenience only): `make 3dslink 3DS_IP=...` |
| `make citra` | Build dev 3dsx and launch in Citra (UI iteration only) |
| `make font` | Download/convert JetBrains Mono to `romfs/fonts/JetBrainsMono-Regular.bcfnt` |
| `make test` | Run host tests in `tests/` |

The CIA declares `SystemModeExt: 178MB`, `CpuSpeed: 804MHz`, and L2 cache in `resources/3dsLLM.rsf`. That mode is why the release artifact is a CIA rather than a `.3dsx`.

## Install & run

**CIA (New 3DS only):** copy `3dsLLM.cia` to the SD card, install it with FBI, then launch it from the HOME menu. A New 3DS is required for the 178 MB extended memory mode.

`.3dsx` is not a supported release artifact for this project (no Old 3DS fallback). Dev targets remain for iteration only.

On first launch the app creates its config directory and default settings. Set the server host before sending a prompt.

## Server setup

Start the server on your LAN (replace `<model>` with a loaded model name):

```bash
# Ollama — OpenAI-compatible endpoint on port 11434
OLLAMA_HOST=0.0.0.0:11434 ollama serve
ollama pull llama3.2

# LM Studio — enable "Serve on LAN" / local server (default port 1234)
# Then load a model in the app.

# vLLM
vllm serve <model> --host 0.0.0.0 --port 8000
```

In 3dsLLM, press <kbd>SELECT</kbd> → **Provider** to pick a preset (Ollama `:11434`, LM Studio `:1234`, vLLM `:8000`) and set **Host**, **Model**, and **Port** to match. For vLLM or other authenticated servers, set **API key**; it is sent as a Bearer token.

Defaults: provider Ollama, host `192.168.1.50`, port `11434`, model `llama3.2:latest`.

## Configuration & files

Settings live at `sdmc:/3ds/3dsLLM/config.json` (plain `key=value` format despite the extension):

```text
provider=0
host=192.168.1.50
port=11434
model=llama3.2:latest
api_key=
system_prompt=You are a helpful assistant running on a Nintendo 3DS client.
stream=0
use_https=0
max_tokens=256
temperature=0.70
```

Chat is appended to `sdmc:/3ds/3dsLLM/chat.log`. Conversation history snapshots (last 5) are in-memory for the current session.

## Status & limitations

- **CIA-only, New 3DS only.** No Old 3DS fallback.
- Streaming is best-effort: SSE responses are parsed, but true token-by-token live rendering is limited because the HTTP request path is still synchronous.
- <kbd>B</kbd> sets a cancel flag checked during download; it is not a fully preemptive socket interrupt.
- HTTPS toggle exists but certificate/TLS behavior on 3DS is limited; prefer trusted LAN HTTP.
- History holds at most 5 snapshots in memory and resets on app close (current chat saved to history on New chat/exit flow).
- Build/hardware validation is blocked in this environment (no devkitPro/Citra/New 3DS/live LLM servers).

## Troubleshooting

- **2.4 GHz Wi-Fi:** 3DS supports 2.4 GHz only.
- **Server bind address:** bind server to `0.0.0.0`/LAN IP, not only `127.0.0.1`.
- **HTTPS/certs:** local/self-signed HTTPS may fail on 3DS; use HTTP on trusted LAN.
- **Model not loaded:** confirm model name matches `/v1/models`; in Settings > Model, leave blank to fetch first model.

See `TODO.md` for the full roadmap.

## Project layout

| Path | Contents |
|---|---|
| `source/` | App state, input loop, UI, config, HTTP client, bundled JSON parser |
| `include/` | Headers |
| `resources/` | RSF, icon, banner, font source |
| `romfs/fonts/` | Generated BCFNT font loaded at runtime |
| `tools/` | Font and asset helpers |
| `TODO.md` | Roadmap and hardware test checklist |

## License

MIT — see `LICENSE`. JetBrains Mono is licensed under SIL OFL 1.1; the bundled `jsmn` parser is MIT.

[platform-badge]: https://img.shields.io/badge/Platform-New%203DS-orange?style=for-the-badge
[build-badge]: https://img.shields.io/badge/Build-devkitARM-blue?style=for-the-badge
[controls-badge]: https://img.shields.io/badge/Controls-A%20%7C%20Y%20%7C%20X%20%7C%20B-brightgreen?style=for-the-badge
[license-badge]: https://img.shields.io/badge/License-MIT-purple?style=for-the-badge
