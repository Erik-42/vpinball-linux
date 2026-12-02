<a name="readme-top"></a>

<br />
<div align="center">
  <h1>IA Assistant</h1>
  <h4>Plugin Visual Pinball X — Version 1.0.0</h4>
</div>

## About

**IA Assistant** is an AI-powered helper plugin for Visual Pinball X. It targets table analysis, element suggestions, theme ideas, and improvement hints while editing or reviewing pinball tables.

Status on Linux: sources and `plugin.cfg` are present under `plugins/iaassistant/`. A loadable `plugin-*.so` may still be missing until the plugin is built for the Linux plugin API — see [NOTICE.md](NOTICE.md).

**Highlights**

- Table analysis and improvement suggestions
- Element / theme generation helpers
- Multiple AI providers (FreeLLM API, FCC, local Ollama, OpenAI)
- Shortcut intent: `Ctrl+I` (see `plugin.cfg`)

<p align="right">(<a href="#readme-top">back to top</a>)</p>

## Getting started

### Location

```text
plugins/iaassistant/
  plugin.cfg
  ia_assistant.cpp / .h
  ai_client.cpp
  table_analyzer.cpp
  common.h
```

### Configuration (`plugin.cfg`)

| Key | Meaning |
|-----|---------|
| Default provider | `freellmapi` |
| FreeLLM | `https://api.freellmapi.com/v1` |
| FCC | `https://api.fcc.dev` |
| Local | `http://localhost:11434` (Ollama) |

User config example (JSON):

```json
{
  "api_provider": "freellmapi",
  "api_key": "YOUR_KEY",
  "api_base_url": "https://api.freellmapi.com/v1",
  "temperature": 0.7,
  "max_tokens": 2048
}
```

Suggested path: `~/.config/vpinball/iaassistant.conf` (or next to tables under `…/iaassistant/config.json` depending on build).

### Usage (when the plugin is loaded)

1. Start Visual Pinball X with plugins enabled.
2. Open **Plugins → IA Assistant** (or use the configured shortcut).
3. Pick a provider, then analyze the current table or request suggestions.

Longer guide: [docs/IA_ASSISTANT_PLUGIN.md](../../docs/IA_ASSISTANT_PLUGIN.md).

<p align="right">(<a href="#readme-top">back to top</a>)</p>

## Architecture

- Entry / lifecycle: `ia_assistant.cpp`
- AI HTTP client: `ai_client.cpp`
- Table inspection helpers: `table_analyzer.cpp`
- Shared types / config: `ia_assistant.h`, `common.h`

Current sources still reflect a Windows-oriented plugin surface (`__declspec`, HWND). Linux packaging expects a MsgPlugin-style `plugin-iaassistant.so` + `plugin.cfg` like the other plugins in this tree.

<p align="right">(<a href="#readme-top">back to top</a>)</p>

## License / notice

See [NOTICE.md](NOTICE.md). Upstream Visual Pinball licensing applies to VPX itself ([LICENSE](../../LICENSE)).

<p align="right">(<a href="#readme-top">back to top</a>)</p>
