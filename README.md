# Visual Pinball

*An open source pinball table editor and simulator.*

This project was started by Randy Davis, open sourced in 2010 and continued by the Visual Pinball development team. This is the official repository.

## Features

- Simulates pinball table physics and renders the table with DirectX, OpenGL or [bgfx](https://bkaradzic.github.io/bgfx/overview.html)
- Simple editor to (re-)create any kind of pinball table
- Live editing of most content within the rendered viewport
- Table logic (and game rules) can be controlled via Visual Basic Script
- Over 1050 real/unique pinball machines from ~100 manufacturers, plus over 550 original creations were rebuilt/designed using the Visual Pinball X editor (over 3000 if one counts all released tables, incl. MODs and different variants), and even more when including its predecessor versions (Visual Pinball 9.X)
- Emulation of real pinball machines via [PinMAME](https://github.com/vpinball/pinmame) is possible via Visual Basic Script (Visual PinMAME), or via the libPinMAME-API/plugin
- Supports configurable camera views (e.g. to allow for correct display in virtual pinball cabinets)
- Support for Tablet/Touch input, Joypads, or specialized pinball controllers
- Support for Stereo3D output
- Support for Head tracking via BAM
- Support for VR/XR HMD rendering (including [PUP](https://www.nailbuster.com/wikipinup), [B2S](https://github.com/vpinball/b2s-backglass) backglass and DMD output support)
- Support for WCG/HDR rendering (for now only via the BGFX (D3D11/12) build)
- Support for Windows (x86), Linux (x86/Arm, incl. Raspberry Pi and RK3588), macOS, iOS/iPadOS, Android and Meta Quest (the iOS and Android builds are also available via the respective app stores for free)
- Plugin system to drive/fuel all kinds of displays (DMD, backglass, etc), add custom/dynamically-changed content (PUP, Serum, etc), direct output framework (DOF), sensors, and much more (WIP)

## Download

Releases Linux (`.deb` / AppImage) : [github.com/Erik-42/vpinball-linux/releases](https://github.com/Erik-42/vpinball-linux/releases).

Upstream Visual Pinball : [github.com/vpinball/vpinball/releases](https://github.com/vpinball/vpinball/releases).

## Documentation

Documentation is currently sparse. Check the [docs](docs) directory for various guides and references.

An [unofficial wiki](https://github.com/dekay/vpinball-wiki) is currently being developed. Community contributions, suggestions, and help are welcome to improve the resource for all users.

## How to build

Build instructions are available in the [make directory README](make/README.md).

## Installation sur Linux

Paquets `.deb` / AppImage : binaire + libs + assets + scripts VBS + **plugins**
(PinMAME, B2S, FlexDMD, DOF, AltSound, PUP, Serum, …) + **music/** + **docs/** + tables d’exemple.

> **Contrainte runtime** : binaire, `.so`, `assets/`, `scripts/`, `plugins/` et `music/`
> doivent rester dans le **même dossier** (`RPATH=$ORIGIN` + `SDL_GetBasePath()`).

Guide détaillé : [docs/LINUX_INSTALL.md](docs/LINUX_INSTALL.md).

### Contenu embarqué

| Dossier | Rôle |
|---------|------|
| `plugins/` | Plugins Linux (`plugin-*.so` + `plugin.cfg`) pour tables SS / VPM |
| `music/` | Musiques partagées (`PlayMusic()` et chemins legacy) |
| `docs/` | Doc Linux, changelog, physique, hotkeys, … |
| `scripts/` | `Controller.vbs`, `core.vbs`, scripts système VBS |
| `tables/` | Tables d’exemple (ex. `exampleTable`) |

Les packs Windows-only (`PinUPSystem`, `VPinMAME` EXE/DLL, `XDMD`) ne sont **pas** dans git ni dans les paquets.
Sous Linux : plugins `pinmame`, `pup`, `alphadmd` / `flexdmd` (voir [docs/LINUX_WINDOWS_BRIDGES.md](docs/LINUX_WINDOWS_BRIDGES.md)).
Données locales (ROMs / PUPVideos) : `./scripts/setup-linux-bridges.sh`.

### Dépendances

```bash
./scripts/bootstrap-linux-deps.sh   # demande sudo
```

### Compilation

```bash
platforms/linux-x64/external.sh
export PATH="$PWD/tools:$PATH"      # cmake local si besoin
cmake -DCMAKE_BUILD_TYPE=Release -B build
cmake --build build --target vpinball -j"$(nproc)"
```

### Archive portable

```bash
./scripts/stage-linux-portable.sh
./dist/vpinball-linux/vpinball-play   # aide + choix de table
./dist/vpinball-linux/vpinball -v
```

### Installation manuelle

```bash
sudo ./install.sh
```

Cela installe sous `${INSTALL_PREFIX:-/usr/local}` :

- `/lib/vpinball/` : binaire, libs, assets, scripts, plugins, music, docs, tables
- `/bin/vpinball` + `/bin/vpinball-play`
- menus `.desktop` + icônes utilisateur

### AppImage

```bash
./scripts/stage-linux-portable.sh
VARIANT=play ./scripts/build-appimage.sh
VARIANT=editor ./scripts/build-appimage.sh
chmod +x dist/VPinballX-*.AppImage
./dist/VPinballX-10.8.1-x86_64.AppImage
```

### Paquet .deb

```bash
./scripts/stage-linux-portable.sh
./scripts/build-deb-from-portable.sh
sudo dpkg -i dist/vpinball_*_amd64.deb
sudo apt-get install -f
```

### Lancer

```bash
vpinball-play              # aide + sélection de table (boucle après Échap)
vpinball -LiveEdit
vpinball -Play /chemin/vers/table.vpx
```

Touches utiles en jeu : **F12** = options / menu, **Échap** = quitter la table (retour au choix avec `vpinball-play`).

## Participate

Read through our [contribution](CONTRIBUTING.md) rules carefully before opening PRs, please.
