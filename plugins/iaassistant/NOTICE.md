# NOTICE — IA Assistant plugin

## What this is

IA Assistant is an experimental AI helper for Visual Pinball X table work
(analysis, suggestions, generation helpers). It is shipped as source +
`plugin.cfg` in this Linux tree.

## Linux status

- **Included**: C++ sources, `plugin.cfg`, documentation.
- **Not guaranteed**: a ready-to-load `plugin-iaassistant.so` for the current
  Linux MsgPlugin ABI. Parts of the code still target a Windows plugin API
  (`__declspec(dllexport)`, Win32 HWND). Until a Linux build is produced and
  placed next to `plugin.cfg`, VPX will **not** load this plugin at runtime.
- Other Linux plugins in this repo (`pinmame`, `pup`, `flexdmd`, …) already
  ship as `plugin-*.so` and are the ones used by SS/VPM tables today.

## Third-party / remote services

When enabled, the plugin may call external AI HTTP APIs (FreeLLM, FCC, OpenAI,
or a local Ollama endpoint). You are responsible for:

- API keys and account terms of those providers;
- not sending confidential or copyrighted table assets to third parties unless
  you have the rights to do so;
- network privacy on your machine.

No API key is bundled with this repository.

## Attribution

- Visual Pinball X: Visual Pinball development team and contributors —
  see the root [LICENSE](../../LICENSE).
- Plugin packaging / docs in this fork: Erik / Basille_Corp (2026).

## Contact

- mesen.erik@gmail.com
- https://basillecorp.dev
