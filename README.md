# 3dsLLM

[![New 3DS][platform-badge]](#requirements) [![Build][build-badge]](#build) [![Controls][controls-badge]](#buttons) [![MIT][license-badge]](#license)

Chat with an OpenAI-compatible LLM server on your LAN from a **New Nintendo 3DS**. Tested in Azahar and on a physical 3DS.

![3dsLLM running in Azahar](assets/app-screenshot.png)

- **Two builds:** a New 3DS CIA using 124 MB application memory, and a `.3dsx` build that can be launched through the Homebrew Launcher or an emulator.
- **Top screen:** user and assistant messages in a scrollable conversation window. Press **L** for older text and **R** for newer text. The 3D slider controls the stereo effect. Uses the regular blocky 3DS font.
- **Bottom screen:** tap the large compose area to write; use **Send**, **Clear**, **Stop**, **Model**, and **History**. **New Chat** and the settings cog are beside the compose title. The full interface supports touch.
- **Settings:** enter the server IP and port in one field, discover models from `/v1/models`, and select a model. Settings also include API key, system prompt, streaming, HTTPS, token limit, temperature, history, and About.
- **Saved data:** configuration and chat log are stored on the SD card. Up to five history snapshots are kept in memory per session.

This is an early homebrew project. See [Status & limitations](#status--limitations) before testing on hardware.

## Buttons

Touch the labeled controls on the bottom screen or use the physical buttons:

```
┌────────────────────────────────────────────────┐
│             [New Chat]       [Settings]        │
│ [Y] Send   [X] Clear   [B] Stop               │
│ [Model]       [History]                       │
└────────────────────────────────────────────────┘
```

| Button | In chat | In settings / history |
|---|---|---|
| Tap compose / <kbd>A</kbd> | Open the in-app keyboard to edit the draft | Settings: edit the highlighted item. History: load the selected conversation |
| <kbd>Y</kbd> | Send the draft to the server | — |
| <kbd>X</kbd> | Clear the transcript | — |
| <kbd>B</kbd> | Stop / cancel generation | Close the settings or history screen |
| <kbd>L</kbd> / <kbd>R</kbd> | Scroll older / newer conversation lines | — |
| Settings cog | Open settings | — |
| <kbd>D-Pad</kbd> | <kbd>Right</kbd> opens history | Move the highlight up/down |
| <kbd>START</kbd> | Exit (saves current conversation to history first) | Close the history screen |

The history screen keeps up to five conversations for the current session. Tap a conversation or press <kbd>A</kbd> to load it; <kbd>B</kbd> closes the list. History is also available in Settings.

## Requirements

- **Hardware:** New 3DS / New 2DS for the 124 MB CIA build. The `.3dsx` build can be launched through the Homebrew Launcher or an emulator.
- **Network:** 3DS Wi-Fi is 2.4 GHz only. The 3DS and the LLM server must be on the same LAN.
- **Server:** Ollama, LM Studio, vLLM, or another server exposing the OpenAI-compatible chat API over plain HTTP.
- **Toolchain:** devkitPro with `devkitARM`, `libctru`, `citro2d`/`citro3d`.
- **Optional:** `bannertool` + `makerom` (CIA), `3dslink` (network install), `citra-qt` (emulator).

On macOS/Linux with devkitPro pacman:

```bash
sudo dkp-pacman -S 3ds-dev
```

## Build

Build with the built-in 3DS system font:

```bash
make           # builds CIA (default)
make cia       # build 3dsLLM.cia (New 3DS, 124 MB mode)
make 3dsx      # build 3dsLLM.3dsx for Homebrew Launcher
make dist      # copies CIA to dist/
make test      # host-side tests (no devkitPro required)
make clean     # remove build artifacts
```

| Target | What it does |
|---|---|
| `make` / `make cia` | Package New 3DS 124MB CIA using `resources/3dsLLM.rsf`, banner, and icon |
| `make 3dsx` | Build the `.3dsx` executable |
| `make 3dslink` | Build `.3dsx` and send it to a 3DS: `make 3dslink 3DS_IP=...` |
| `make citra` | Build `.3dsx` and launch in Citra, if installed |
| `make test` | Run host tests in `tests/` |

The CIA declares `SystemModeExt: 124MB`, `CpuSpeed: 804MHz`, and L2 cache in `resources/3dsLLM.rsf`. The CIA is used because `.3dsx` cannot select the New 3DS memory mode.

## Install & run

**CIA (New 3DS only):** copy `3dsLLM.cia` to the SD card, install it with FBI, then launch it from the HOME menu. The CIA requests the standard 124 MB New 3DS application-memory mode.

The CIA is built for New 3DS / New 2DS with 124 MB application memory. Launch the `.3dsx` from the Homebrew Launcher; it does not select a memory mode.

On first launch the app creates its config directory and default settings. Tap the cog beside **New Chat** to open Settings, then select **Server IP:port**. Enter the LAN address and port together, for example `192.168.1.20:1234`. Enter only the address and port; do not include `http://`, `/v1`, or the chat path. The app validates the address, then requests `/v1/models` so you can select a discovered model or enter one manually.

### Check the server before installing

On the computer running the server, use the included host-side preflight checker. It checks connectivity and lists models; `--chat` also sends a tiny non-streaming request to the selected model.

```bash
python3 tools/check_server.py http://192.168.1.20:11434
python3 tools/check_server.py http://192.168.1.20:11434 --model llama3.2:latest --chat
```

Use the actual server address and port. For authenticated endpoints, set `OPENAI_API_KEY` in the shell before running the command. A successful computer-side check confirms the endpoint works from that computer; the 3DS must still be able to reach that LAN address over Wi-Fi. `make test` also runs this check against a local mock server without contacting a real LLM.

### Installation safety

The CIA uses the standard New 3DS 124 MB application mode and does not declare NAND filesystem write access or system-title import permissions. Its service and kernel permissions have been reduced to remove unused privileged capabilities. This app is an ordinary user application; it does not install firmware or write system titles. No developer can guarantee literally zero risk from installing any CIA: FBI, the SD card, console firmware, or hardware can fail independently. Keep a current SD backup, install through FBI, and do not install on an Old 3DS.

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

In 3dsLLM, tap the cog beside **New Chat** → **Server IP:port** and enter the computer's LAN IP plus the listening port. The port is not restricted to a preset: any open port works when it serves the OpenAI-compatible API. Set **Model** by selecting a discovered model or entering its ID. For authenticated servers, set **API key**; it is sent as a Bearer token.

The initial server and model fields are blank. The built-in prompt asks for brief, playful replies in plain ASCII. The default generation cap is 128 tokens. Requests retain up to 25 user/assistant turns with bounded text per message; request, response, and message storage use fixed-size buffers.

## Configuration & files

Settings live at `sdmc:/3ds/3dsLLM/config.json` (plain `key=value` format despite the extension). This is an example of a populated config; a fresh install starts with blank server/model values:

```text
host=192.168.1.20
port=11434
model=llama3.2:latest
api_key=
system_prompt=
stream=0
use_https=0
max_tokens=128
temperature=0.70
```

Leave `system_prompt` blank to use the built-in short, playful assistant prompt. A fresh install starts with blank server and model values; change `host` and `port` only through the app's combined **Server IP:port** field.

Chat is appended to `sdmc:/3ds/3dsLLM/chat.log`. Conversation history snapshots (last 5) are in-memory for the current session.

## Status & limitations

- **CIA target:** New 3DS / New 2DS only. The `.3dsx` build runs through the Homebrew Launcher and does not select an extended memory mode.
- Streaming servers are supported, but streamed content is buffered and shown when the response completes; it is not rendered token-by-token.
- Chat and model discovery run on a worker while the UI polls input. <kbd>B</kbd> or the on-screen Stop button cancels the active request.
- HTTPS toggle exists but certificate/TLS behavior on 3DS is limited; prefer trusted LAN HTTP.
- History holds at most five snapshots in memory and resets when the app closes. The current conversation is checkpointed to SD periodically and on sleep/power events.
- Tested in Azahar and on a physical 3DS. Server compatibility and behavior can still vary by model and configuration.

## Troubleshooting

- **2.4 GHz Wi-Fi:** 3DS supports 2.4 GHz only.
- **Server bind address:** bind server to `0.0.0.0`/LAN IP, not only `127.0.0.1`.
- **HTTPS/certs:** local/self-signed HTTPS may fail on 3DS; use HTTP on trusted LAN.
- **Model not loaded:** confirm the chosen model appears in `/v1/models`; changing the server address triggers model discovery, and the cog menu > Model opens the model list.

### Touch controls and model discovery

Tap the large compose box to open the in-app keyboard. The top-screen conversation window renders for both eyes and follows the physical 3D slider. **New Chat** sits beside the settings cog. A **THINK** indicator appears while a request is running. Use **L** and **R** to scroll the transcript. The model picker offers discovery, manual entry, and refresh.

### Reporting an on-device error

Errors show a code and numeric value in the top-screen status bar; the message appears in the lower status area. Include both in a hardware bug report. `HTTP_STATUS` carries the server's HTTP status. Codes such as `HTTP_GET`, `HTTP_BEGIN`, and `SOC_INIT` carry the raw libctru result value. `MODEL_PARSE` means the `/v1/models` response contained no model IDs this client could read.

See `TODO.md` for the full roadmap.

## Project layout

| Path | Contents |
|---|---|
| `source/` | App state, input loop, UI, config, HTTP client, bundled JSON parser |
| `include/` | Headers |
| `resources/` | RSF, icon, and banner |
| `assets/` | Compiled splash wordmark packed into the executable |
| `resources/wordmark.png` | Retro wordmark cropped from the project banner and packed into both builds |
| `tools/` | Asset helpers and server preflight checker |
| `TODO.md` | Roadmap and hardware test checklist |

## License

MIT — see `LICENSE`. The bundled `jsmn` parser is MIT.

## AI authorship

If you don't like AI-made apps, don't use this one. The entire app was written with OpenCode and ChatGPT; none of its code lines were written by hand.

[platform-badge]: https://img.shields.io/badge/Platform-New%203DS-orange?style=for-the-badge
[build-badge]: https://img.shields.io/badge/Build-devkitARM-blue?style=for-the-badge
[controls-badge]: https://img.shields.io/badge/Controls-A%20%7C%20Y%20%7C%20X%20%7C%20B-brightgreen?style=for-the-badge
[license-badge]: https://img.shields.io/badge/License-MIT-purple?style=for-the-badge
