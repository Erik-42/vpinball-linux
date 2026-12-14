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
  each with its own URL, key and model), **provider dropdown** (`Fournisseur` — local
  servers found on the machine plus hosted services), URL, API key, **model dropdown**
  (`Modèles détectés` — every model reachable on the machine, labelled `model — server`,
  with a **`Auto (le serveur choisit)`** entry), auto-analyze on game start
- **Auto model**: `Model = auto` lets the plugin pick a cheap/fast chat model from the
  provider catalogue (embeddings and media models are skipped); `fcc` resolves to
  `claude-haiku-5-5`, Ollama to the first local model
- **API key check**: typing a key probes the endpoint in the background; on success the
  `Modèles détectés` list is rebuilt from what the provider offers and re-registered
  with the host, on failure the notification carries the server message
- **Markdown report**: a successful analysis writes `<table name>.md` next to the table
  (metadata, provider/model, date, full answer)
- **Right-side display**: notifications are a right-hand column (max 38 % of the screen)
  and the in-game AI panel docks to the right edge (host UI, needs a VPX rebuild)
- **Local discovery** (`local_discovery.cpp`): probes known AI ports (Ollama 11434, fcc 8082,
  FreeLLMAPI 3001, LM Studio 1234, llama.cpp/LocalAI 8080, vLLM 8000, KoboldCpp 5001, Jan 1337,
  GPT4All 4891, Open WebUI 3000, SGLang 30000) plus the remaining listening ports as
  `custom:<port>`; picking a model sets its provider and API base URL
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
$BIN models                              # all models + the server serving each
$BIN discover                            # detected servers and their model counts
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

The model dropdown is built at plugin load: after starting a new server (or `ollama pull`),
restart VPX to refresh it. Picking a model also selects the profile/provider and sets the
API base URL of the server that serves it. Nothing to install for `fcc`/`freellmapi`: they
run locally (`127.0.0.1:8082` and `127.0.0.1:3001`). `discover_local: false` in the conf
disables the non-standard port scan.

### Réglages depuis l'éditeur

**Tools → IA Assistant → Preferences…** (éditeur) configure provider, point
d'accès, clé API, modèle, température, jetons, délai et profils dans le même
fichier que la page F12 (`~/.config/vpinball/iaassistant.conf`, 0600). Le chat
peut aussi appliquer ses actions à la table (bouton ⚡) : informations de table,
script, ajout/déplacement/renommage/suppression d'éléments et réglages.

### Providers

| Provider | Default endpoint | Notes |
|----------|------------------|--------|
| `local` | `http://127.0.0.1:11434` | Ollama `/api/tags` + `/api/generate`, no key |
| `fcc` | `http://127.0.0.1:8082/v1` | free-claude-code server, keyless locally |
| `freellmapi` | `http://127.0.0.1:3001/v1` | OpenAI-compatible router, key required |
| `lmstudio`, `llamacpp`, `vllm`, `kobold`, `jan`, `gpt4all`, `openwebui`, `sglang` | `http://127.0.0.1:<port>/v1` | local servers, port set by discovery |
| `openai` | `https://api.openai.com/v1` | key required |
| `groq` | `https://api.groq.com/openai/v1` | key required |
| `openrouter` | `https://openrouter.ai/api/v1` | key required |
| `mistral` | `https://api.mistral.ai/v1` | key required |
| `deepseek` | `https://api.deepseek.com/v1` | key required |
| `together` | `https://api.together.xyz/v1` | key required |
| `cerebras` | `https://api.cerebras.ai/v1` | key required |
| `xai` | `https://api.x.ai/v1` | key required |
| `gemini` | `https://generativelanguage.googleapis.com/v1beta/openai` | key required |

Aliases: `free-claude-code` / `claude-code` / `fcc-server` → `fcc`, `ollama` → `local`,
`freellm-api` → `freellmapi`. Discovered servers use `custom:<port>` (LM Studio, llama.cpp,
vLLM, KoboldCpp… all speak the same OpenAI-compatible `/chat/completions`).

<p align="right">(<a href="#readme-top">back to top</a>)</p>

## Architecture

- `ia_assistant.cpp` — MsgPlugin + settings + game-start hook
- `ai_client.cpp` — Config, HTTP clients, prompt building
- `table_analyzer.cpp` — turns a table file into `TableAnalysis`
- `table_reader.cpp` — OLE `.vpx/.vpt` (POLE) and `.vpz` packs (miniz)
- `plugin.cfg` — id `IAAssistant` → `IAAssistantPluginLoad`

Linux only — Windows Win32 UI path removed.

<p align="right">(<a href="#readme-top">back to top</a>)</p>
