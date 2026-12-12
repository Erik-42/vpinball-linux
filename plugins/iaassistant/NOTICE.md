# NOTICE — IA Assistant plugin (Linux)

## Status

- **Linux MsgPlugin**: `plugin-iaassistant.so` + `plugin.cfg` (id `IAAssistant`).
- Windows Win32 dialogs / `__declspec` entry points were removed; this tree is **Linux-only**.

## Runtime dependencies

- System `curl` CLI for HTTP(S) to AI providers
- Optional: [Ollama](https://ollama.com) for provider `local`

## Privacy

Prompts may include table part names/positions and script excerpts. Do not send
tables you are not allowed to share to remote APIs.

## License

- Plugin sources in this folder: GPLv3+ (see `// license:GPLv3+` headers) unless noted.
- Visual Pinball X: see repository root [LICENSE](../../LICENSE).

## Contact

- mesen.erik@gmail.com
- https://basillecorp.dev
