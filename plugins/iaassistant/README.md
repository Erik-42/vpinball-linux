<a name="readme-top"></a>

<br />
<div align="center">
  <h1>IA Assistant</h1>
  <h4>Plugin Visual Pinball X Linux — Version 1.0.0</h4>
</div>

## About

**IA Assistant** is a Linux MsgPlugin for Visual Pinball X: table context analysis and AI suggestions via local Ollama or remote OpenAI-compatible APIs.

**Highlights**

- MsgPlugin load/unload (`IAAssistantPluginLoad`)
- Settings: provider, URL, API key, model, auto-analyze on game start
- VPZ folder analysis (`table.json` + `parts/`)
- HTTP via system `curl` (no libcurl-dev)

Roadmap: [ROADMAP.md](ROADMAP.md) · Notice: [NOTICE.md](NOTICE.md)

<p align="right">(<a href="#readme-top">back to top</a>)</p>

## Getting started

### Test without VPX (CLI)

```bash
./plugins/iaassistant/tools/build-cli.sh
./plugins/iaassistant/tools/iaassistant-cli analyze src/assets/exampleTable.vpz
# AI (needs Ollama or remote provider):
ollama serve   # other terminal
IA_PROVIDER=local ./plugins/iaassistant/tools/iaassistant-cli ask "Ping"
IA_PROVIDER=local ./plugins/iaassistant/tools/iaassistant-cli suggest src/assets/exampleTable.vpz
```

### Build plugin (.so)

```bash
cmake -DCMAKE_BUILD_TYPE=Release -B build
cmake --build build --target IAAssistantPlugin -j"$(nproc)"
# → build/plugins/iaassistant/plugin-iaassistant.so
```

Copy next to the VPX `plugins/iaassistant/` tree (with `plugin.cfg`).

### Enable

1. Launch VPX → F12 / settings → Plugins → enable **IA Assistant**
2. Set **Provider** (`local` default = Ollama on `http://127.0.0.1:11434`)
3. Optional: `~/.config/vpinball/iaassistant.conf` JSON
4. Start a table → notification « IA Assistant ready »
5. Enable **AutoAnalyze** to run analysis on game start

### Providers

| Provider | Notes |
|----------|--------|
| `local` | Ollama `/api/chat` (default) |
| `freellmapi` | OpenAI-compatible chat completions |
| `openai` | `https://api.openai.com/v1` |
| `fcc` | FCC-compatible base URL |

<p align="right">(<a href="#readme-top">back to top</a>)</p>

## Architecture

- `ia_assistant.cpp` — MsgPlugin + settings + game-start hook
- `ai_client.cpp` — Config + HTTP clients
- `table_analyzer.cpp` — VPZ path analysis
- `plugin.cfg` — id `IAAssistant` → `IAAssistantPluginLoad`

Linux only — Windows Win32 UI path removed.

<p align="right">(<a href="#readme-top">back to top</a>)</p>
