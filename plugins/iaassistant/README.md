<a name="readme-top"></a>

<br />
<div align="center">
  <h1>IA Assistant</h1>
  <h4>Plugin Visual Pinball X Linux — Version 1.0.0</h4>
</div>

## About

**IA Assistant** is a Linux MsgPlugin for Visual Pinball X: reads the table that is
actually loaded and asks a local (Ollama) or OpenAI-compatible model for development advice.

**Highlights**

- MsgPlugin load/unload (`IAAssistantPluginLoad`)
- Settings: **profile dropdown** (`Profil` — several providers configured side by side,
  each with its own URL, key and model), provider, URL, API key, **model dropdown**
  (`Modèles détectés`, filled from the active profile: Ollama `/api/tags` or remote `/models`),
  auto-analyze on game start
- Real table reading (`table_reader.cpp`):
  - `.vpx` / `.vpt`: OLE container — `TableInfo/*` metadata, `CODE` VBS script,
    `GameItem*` parts (type + name), image/sound/collection counts
  - `.vpz`: zip pack or unpacked folder — `table.json`, `parts/`, `script.vbs`
  - protected/encrypted scripts detected and excluded from the prompt
- Prompts built from the real table: metadata, element distribution, element names,
  bounded script excerpt (1200 chars local / 8000 remote)
- HTTP via system `curl` (no libcurl-dev); OLE/zip via bundled POLE and miniz

Roadmap: [ROADMAP.md](ROADMAP.md) · Notice: [NOTICE.md](NOTICE.md)

<p align="right">(<a href="#readme-top">back to top</a>)</p>

## Getting started

### Test without VPX (CLI)

```bash
./plugins/iaassistant/tools/build-cli.sh
BIN=./plugins/iaassistant/tools/iaassistant-cli

$BIN dump   "tables/Bumper (1977).vpx"    # what the plugin reads: metadata, parts, script
$BIN analyze tables/exampleTable.vpz
$BIN prompt "tables/Bumper (1977).vpx"    # exact prompt, no model call
$BIN models                              # models of the active profile
$BIN profiles                            # configured profiles (active marked *)
$BIN ask "Ping"

IA_PROFILE=fcc $BIN ask "Ping"           # free-claude-code profile
IA_PROFILE=local $BIN suggest "tables/Bumper (1977).vpx"
IA_PROFILE=freellmapi IA_API_KEY=… $BIN ask "Ping"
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
2. Pick a **Profil** (`local`, `freellmapi`, `fcc`, `openai` are created on first run);
   switching it reloads that profile's provider, URL, key and model
3. Edit `Provider` / `API Base URL` / `API Key` / `Model` — saved back into the active profile
4. Optional: `~/.config/vpinball/iaassistant.conf` JSON (profiles array)
5. Start a table → notification « IA Assistant ready »
6. Enable **AutoAnalyze** to run analysis on game start

The model dropdown is built at plugin load: after switching profile (or `ollama pull`),
restart VPX to refresh it. Nothing to install for `fcc`/`freellmapi`: they run locally
(`127.0.0.1:8082` and `127.0.0.1:3001`).

### Providers

| Provider | Default endpoint | Notes |
|----------|------------------|--------|
| `local` | `http://127.0.0.1:11434` | Ollama `/api/tags` + `/api/generate`, no key |
| `freellmapi` | `http://127.0.0.1:3001/v1` | OpenAI-compatible router, key required |
| `fcc` | `http://127.0.0.1:8082/v1` | free-claude-code server, keyless locally |
| `openai` | `https://api.openai.com/v1` | key required |

Aliases: `free-claude-code` / `claude-code` / `fcc-server` → `fcc`, `ollama` → `local`,
`freellm-api` → `freellmapi`. Any other value is used as a custom provider name with an
OpenAI-compatible `/chat/completions` endpoint.

<p align="right">(<a href="#readme-top">back to top</a>)</p>

## Architecture

- `ia_assistant.cpp` — MsgPlugin + settings + game-start hook
- `ai_client.cpp` — Config, HTTP clients, prompt building
- `table_analyzer.cpp` — turns a table file into `TableAnalysis`
- `table_reader.cpp` — OLE `.vpx/.vpt` (POLE) and `.vpz` packs (miniz)
- `plugin.cfg` — id `IAAssistant` → `IAAssistantPluginLoad`

Linux only — Windows Win32 UI path removed.

<p align="right">(<a href="#readme-top">back to top</a>)</p>
