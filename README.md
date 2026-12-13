<a name="readme-top"></a>

<br />
<!-- PROJECT LOGO -->
<br />
<div align="center">
  <h1>VPinball Linux</h1>
  <h4>Version 10.8.1-3</h4>
  <a href="https://github.com/Erik-42">
    <img src="assets/img/logo/vpinball-linux-logo.png" alt="VPinball Linux" width="280">
  </a>
</div>


## About

[![Contributors][contributors-shield]][contributors-url]
[![Forks][forks-shield]][forks-url]
[![Issues][issues-shield]][issues-url]
<br/>

**VPinball Linux** is a Linux packaging and tooling tree for [Visual Pinball X](https://github.com/vpinball/vpinball): simulator, live editor, VBS scripts, plugins, shared music, docs, and sample tables — shipped as portable archive, `.deb`, and AppImage.

Upstream Visual Pinball was started by Randy Davis, open-sourced in 2010, and is continued by the Visual Pinball development team. This repository focuses on a **coherent Linux runtime** (`RPATH=$ORIGIN` + `SDL_GetBasePath()`): binary, libraries, `assets/`, `scripts/`, `plugins/`, and `music/` stay in the same folder.

**Highlights**

- **Play & edit on Linux**: BGFX build, `vpinball-play` table picker, live edit (`-LiveEdit`).
- **Plugins ready**: PinMAME, B2S, FlexDMD, DOF, AltSound, PUP, Serum, AlphaDMD, and more (`plugin-*.so`).
- **Packaging**: portable stage, `.deb`, play/editor AppImages published on GitHub Releases.
- **Windows bridges**: local ROMs / PUPVideos wired to Linux plugins (see [docs/LINUX_WINDOWS_BRIDGES.md](docs/LINUX_WINDOWS_BRIDGES.md)).

<p align="right">(<a href="#readme-top">back to top</a>)</p>

## Getting started

### Download

- Linux packages: [github.com/Erik-42/vpinball-linux/releases](https://github.com/Erik-42/vpinball-linux/releases)
- Upstream VPX: [github.com/vpinball/vpinball/releases](https://github.com/vpinball/vpinball/releases)

Detailed install notes: [docs/LINUX_INSTALL.md](docs/LINUX_INSTALL.md).

### Dependencies

```bash
./scripts/bootstrap-linux-deps.sh   # asks for sudo
```

### Build

```bash
platforms/linux-x64/external.sh
export PATH="$PWD/tools:$PATH"      # local cmake if needed
cmake -DCMAKE_BUILD_TYPE=Release -B build
cmake --build build --target vpinball -j"$(nproc)"
```

Full build notes: [make/README.md](make/README.md).

### Portable archive

```bash
./scripts/stage-linux-portable.sh
./dist/vpinball-linux/vpinball-play   # help + table picker
./dist/vpinball-linux/vpinball -v
```

### Install (system)

```bash
sudo ./install.sh
# or
sudo dpkg -i dist/vpinball_*_amd64.deb && sudo apt-get install -f
```

### AppImage

```bash
./scripts/stage-linux-portable.sh
VARIANT=play ./scripts/build-appimage.sh
VARIANT=editor ./scripts/build-appimage.sh
chmod +x dist/VPinballX-*.AppImage
./dist/VPinballX-10.8.1-3-x86_64.AppImage
```

### Run

```bash
vpinball-play              # help + table picker (Esc returns to the list)
vpinball -LiveEdit
vpinball -Play /path/to/table.vpx
```

The picker lists known tables next to a search field, with a star column for
favorites, a **★ Favoris** filter, and the buttons **Quitter**, **Dossier…**,
**Favori**, **Retirer**, **Autres fichiers**, **Jouer**. It uses a GTK3 dialog
(`scripts/vpinball-picker.py`, needs `python3-gi`) and falls back to `yad` or
`zenity` (without favorites, removal or folder import).

- Favorites: click the star, or select a row and press **Favori**. Favorite
  tables come first and are remembered in
  `~/.local/share/VPinballX/favorite-tables.txt`.
- **Dossier…** adds every `.vpx` / `.vpz` of a folder (recursive, `cache/`
  skipped) to the list and remembers the folder in
  `~/.local/share/VPinballX/table-folders.txt`, so new tables there show up on
  the next run.
- **Retirer** (or the Delete key) drops the selected table from the list; it
  is remembered in `~/.local/share/VPinballX/hidden-tables.txt` and comes
  back if you open it again through **Autres fichiers**.
- Override the state files with `VPINBALL_FAVORITES`,
  `VPINBALL_TABLE_FOLDERS` and `VPINBALL_HIDDEN_TABLES`.

The help window shown at start-up has three buttons at the bottom:
**Continuer**, **Éditeur** (`vpinball -LiveEdit`), **Quitter**
(`scripts/vpinball-help.py`). `vpinball-play --help` still prints the text.

In-game: **F12** = options / menu, **Esc** = leave table.

### Bundled layout

| Path | Role |
|------|------|
| `plugins/` | Linux plugins (`plugin-*.so` + `plugin.cfg`) |
| `music/` | Shared music (`PlayMusic()` / legacy paths) |
| `docs/` | Linux install, changelog, physics, hotkeys, … |
| `scripts/` | `Controller.vbs`, `core.vbs`, system VBS |
| `tables/` | Sample tables (e.g. `exampleTable`) |

Windows-only packs (`PinUPSystem`, `VPinMAME` EXE/DLL, `XDMD`) are **not** in git or packages. Use Linux plugins + `./scripts/setup-linux-bridges.sh` for local ROMs / PUPVideos.

<p align="right">(<a href="#readme-top">back to top</a>)</p>

## Architecture

- **Engine**: Visual Pinball X (BGFX) for Linux x86_64.
- **Runtime colocation**: binary + `.so` + `assets/` + `scripts/` + `plugins/` + `music/` under one tree.
- **Scripting**: Visual Basic Script tables; COM overrides for `VPinMAME.Controller` / `PinUpPlayer.PinDisplay` via plugins.
- **Packaging scripts**: `stage-linux-portable.sh`, `build-deb-from-portable.sh`, `build-appimage.sh`, `bundle-plugins.sh`.
- **Docs**: [docs/](docs) — install, Windows bridges, IA Assistant, hotkeys, physics.

<p align="right">(<a href="#readme-top">back to top</a>)</p>

## Documentation

- [docs/LINUX_INSTALL.md](docs/LINUX_INSTALL.md)
- [docs/LINUX_WINDOWS_BRIDGES.md](docs/LINUX_WINDOWS_BRIDGES.md)
- [docs/IA_ASSISTANT_PLUGIN.md](docs/IA_ASSISTANT_PLUGIN.md)
- Plugin IA Assistant: [plugins/iaassistant/README.md](plugins/iaassistant/README.md) · [NOTICE.md](plugins/iaassistant/NOTICE.md)

Community wiki (unofficial): [dekay/vpinball-wiki](https://github.com/dekay/vpinball-wiki).

<p align="right">(<a href="#readme-top">back to top</a>)</p>

## Participate

Read the [contribution](CONTRIBUTING.md) guidelines before opening PRs.

<p align="right">(<a href="#readme-top">back to top</a>)</p>

## License

Visual Pinball X source follows the upstream Visual Pinball license model (GPLv3+ for marked files; otherwise the historical MAME-derived terms). See [LICENSE](LICENSE) and [docs/license.txt](docs/license.txt).

Third-party libraries under `third-party/` keep their own licenses.

Linux packaging, scripts, and branding assets in this fork: **Copyright © 2026 Erik / Basille_Corp** unless noted otherwise. For packaging reuse questions: [mesen.erik@gmail.com](mailto:mesen.erik@gmail.com) or [contact@basillecorp.dev](mailto:contact@basillecorp.dev).

<p align="right">(<a href="#readme-top">back to top</a>)</p>

## Contact

<div align="center">

[![GitHub followers][github followers-shield]][github followers-url]
[![Stars][stars-shield]][stars-url]
[![Repositories][github repo-shield]][github repo-url]

[![wakatime](https://wakatime.com/badge/user/f84d00d8-fee3-4ca3-803d-3daa3c7053a5.svg)](https://wakatime.com/@f84d00d8-fee3-4ca3-803d-3daa3c7053a5)

[![Github Badge][github badge-shield]][github badge-url]
[![LinkedIn][linkedin-shield]][linkedin-url]

[https://buymeacoffee.com/meseneriko](https://buymeacoffee.com/meseneriko)

<a href="https://buymeacoffee.com/meseneriko">
    <img src="./assets/img/bmc_qr.png" alt="Buy My Coffee" width="20%" style="background-color:grey">
</a>  
<p></p>
<p></p>
<a href = 'https://basillecorp.dev'> <img width = '32px' align= 'center' src="./assets/logos/corp/logo-basille_corp.svg"/> basillecorp.dev</a>

mesen.erik@gmail.com

</div>

<p align="right">(<a href="#readme-top">back to top</a>)</p>

<!-- MARKDOWN LINKS & IMAGES -->

[wakatime-shield]: https://wakatime.com/badge/user/f84d00d8-fee3-4ca3-803d-3daa3c7053a5.svg
[wakatime-url]: https://wakatime.com/@f84d00d8-fee3-4ca3-803d-3daa3c7053a5
[github badge-shield]: https://img.shields.io/badge/Github-Erik--42-155?style=for-the-badge&logo=github
[github badge-url]: https://github.com/Erik-42
[github repo-shield]: https://img.shields.io/badge/dynamic/json?color=blue&label=Repositories&query=$.public_repos&url=https://api.github.com/users/Erik-42&style=flat&logo=github
[github repo-url]: https://github.com/Erik-42?tab=repositories
[github followers-shield]: https://img.shields.io/github/followers/Erik-42
[github followers-url]: https://github.com/followers/Erik-42
[contributors-shield]: https://img.shields.io/github/contributors/Erik-42/vpinball-linux
[contributors-url]: https://github.com/Erik-42/vpinball-linux/graphs/contributors
[forks-shield]: https://img.shields.io/github/forks/Erik-42/vpinball-linux
[forks-url]: https://github.com/Erik-42/vpinball-linux/forks
[issues-shield]: https://img.shields.io/github/issues-raw/Erik-42/vpinball-linux
[issues-url]: https://github.com/Erik-42/vpinball-linux/issues
[stars-shield]: https://img.shields.io/github/stars/Erik-42?style=flat
[stars-url]: https://github.com/Erik-42
[linkedin-shield]: https://img.shields.io/badge/-LinkedIn-black.svg?style=for-the-badge&logo=linkedin&colorB=555
[linkedin-url]: https://www.linkedin.com/in/erik-mesen/
