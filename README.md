# 3dsLLM

A New Nintendo 3DS client for local LLM servers: **Ollama**, **LM Studio**, and **vLLM**.

## Design

- **Top screen:** read-only chat transcript (dark grey / white-grey, hacker vibe).
- **Bottom screen:** compose/input area. Press **A** to open the built-in 3DS software keyboard (`swkbd`).
- **Font:** JetBrains Mono (BCFNT generated from TTF, SIL OFL 1.1).

## Status

Early scaffold. Core UI, config, and HTTP request skeleton are in place; networking and streaming need hardware validation.

## Controls

| Button | Action |
|---|---|
| A | Open keyboard / edit draft |
| Y | Send prompt |
| X | Clear draft |
| B | Stop/cancel |
| L | Edit model |
| R | Edit host |
| SELECT | Cycle provider preset |
| START | Exit |

## Build (devkitPro)

Requires devkitARM + libctru + citro2d/citro3d. On macOS:

```bash
# install devkitPro pacman, then:
sudo dkp-pacman -S 3ds-dev
```

Generate the JetBrains Mono BCFNT (requires `mkbcfnt`):

```bash
make font
```

Build:

```bash
make 3dsx      # dev build for Homebrew Launcher / 3dslink
make cia       # New 3DS 178MB extended-memory CIA (needs bannertool + makerom)
make 3dslink   # send over network to HBL (set 3DS_IP)
make citra     # run in emulator (UI iteration only)
```

## New 3DS memory

The 178 MB extended memory mode is declared in the CIA extended header (`resources/3dsLLM.rsf`):

```yaml
SystemModeExt : 178MB
CpuSpeed      : 804MHz
EnableL2Cache : true
```

`.3dsx` homebrew launched from Homebrew Launcher cannot request this memory mode; use the CIA on a real New 3DS.

## Server setup

- **Ollama:** bind LAN `OLLAMA_HOST=0.0.0.0:11434 ollama serve`, use `/v1/chat/completions`.
- **LM Studio:** enable local server / Serve on LAN, default `:1234`.
- **vLLM:** `vllm serve <model> --host 0.0.0.0 --port 8000`.

3DS Wi-Fi is 2.4 GHz only; the server must be reachable on the same LAN.

## Files

- `source/` - app, UI, network, config
- `include/` - headers
- `resources/` - RSF, icon/banner assets
- `romfs/fonts/` - generated BCFNT font
- `tools/` - asset/font helpers
- `TODO.md` - detailed roadmap

## License

MIT (project). JetBrains Mono is SIL OFL 1.1; jsmn is MIT. See `LICENSE`.
