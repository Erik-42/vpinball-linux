<a name="readme-top"></a>

<br />
<!-- PROJECT LOGO -->
<br />
<div align="center">
  <h1>VPinball Linux</h1>
  <h4>Version 10.8.1-14</h4>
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
- **PinUP ready**: `scripts/install-pinup-system.sh` installs the official PinUP Player package
  and wires its PUP packs to the native `pup` plugin.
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
./dist/VPinballX-10.8.1-14-x86_64.AppImage
```

### Run

```bash
vpinball-play              # help + table picker (Esc returns to the list)
vpinball -LiveEdit
vpinball -Play /path/to/table.vpx      # .vpx, .vpz and .vpt tables
./scripts/install-pinup-system.sh   # PinUP Player package → pup plugin (once)
```

Before a table starts, the launcher reads the ROM set its script declares
(`cGameName = "mtl_164c"`): when PinMAME has no such set in `~/.pinmame/roms`
(`PINMAME_HOME`), in `roms/` next to the table or in `VPINBALL_PINMAME_ROMS`,
it says so and offers **Lancer quand même** or **Retour à la liste**. Without
that ROM, PinMAME starts anyway with an empty image and its ARM emulation
crashes the engine a second later (`SIGSEGV` in `at91_execute`). The answer is
remembered per table in `~/.local/share/VPinballX/table-roms.tsv`, so a table
is only read once.

A table whose file is not a complete VPX container is reported too: an
interrupted copy or download is not a multiple of the container's sector size,
so the launcher offers **Retour à la liste**, and the engine refuses the file
instead of opening an empty playfield (`vpinball -Play` then exits with code 1
and logs what is wrong). Copy the table again to fix it.

The companion scripts a table loads (`GetTextFile("KISSCore.vbs")`) are checked
the same way, in the same read of the table file: when one is nowhere to be
found — table folder, its `user/` and `scripts/` subfolders, then the app and
`~/.local/share/VPinballX/10.8` ones, names matched without case — the launcher
names the missing files and offers **Lancer quand même** or **Retour à la
liste**. A `.vpx` alone is not the table's package: the `.vbs` files ship with
it, and without them the table starts with part of its code missing and repeats
the same script error on every timer tick. Both answers are cached per table in
`~/.local/share/VPinballX/table-roms.tsv`.

The picker lists known tables next to a search field, with a star column for
favorites, a **Type** column (**FP** for a Future Pinball table, **VPX** for a
Visual Pinball one), the **Highscore** and **Joueur** columns, the **★ Favoris**
and **Infos** buttons and the type and sort menus above the list, and the
buttons **Aide**, **Quitter**, **Dossier…**, **Favori**, **Doublons**,
**Retirer**, **Autres fichiers**, **Jouer** below it.
It uses a GTK3 dialog (`scripts/vpinball-picker.py`, needs `python3-gi`) and
falls back to `yad` or `zenity` (without favorites, removal, memory, sorting,
type filter, help or folder import).
The list handed to the picker is built once per run and reused while the state
files stay the same (folder added, table removed, favorite toggled, file opened
through **Autres fichiers**), so the list comes back at once after a game: no
folder scan, no path resolution and no read of a thousand `VPReg.ini` between
the end of a table and the list.
The picker is also started while the table loads (`--hold`): its GTK start-up
(~1 s) and the list build are paid during the game, and the window only has to
be shown when the table closes (~0.1 s). The row of the table you just played
is read again at that moment, so a new highscore or game count shows up
immediately.

- **Type** marks the kind of every table: **FP** in amber for a Future Pinball
  table, **VPX** in grey for a Visual Pinball one. The menu next to
  **★ Favoris** keeps a single kind: **Toutes**, **Visual Pinball** or
  **Future Pinball**; it works together with the search field and the
  favorites filter, and the status bar counts what is left. The choice is not
  remembered between runs.
- **Tri** orders the list: **Défaut** (order handed by the launcher),
  **Nom A→Z**, **Nom Z→A**, **Fichier récent** / **Fichier ancien** (date of
  the table file), **Dernière partie** / **Nb parties** (from the play
  history), **Flipper ancien** / **Flipper récent** (year of the real machine,
  read between parentheses in the name: `Attack from Mars (Bally 1995).vpx` →
  1995; tables without a year go last) and **Highscore ↑ / ↓** / **Joueur
  A→Z / Z→A** (the score and the player name the table saved). Favorites
  always stay on top, tables with nothing saved for the chosen column go
  last, and the choice is remembered in
  `~/.local/share/VPinballX/table-sort.txt` (`VPINBALL_TABLE_SORT`).
  A click on a column header (**Table**, **Highscore**, **Joueur**) orders the
  list by that column: ascending first, then descending, then back to
  **Défaut**; the ↑ / ↓ arrow in the header shows where it stands and the
  **Tri** menu follows. The star column is not sortable.
- **Highscore** / **Joueur** show the best score the table saved through
  `SaveValue` and the name stored with it, read from the copy the launcher
  keeps next to the play history (filled from the table's `user/VPReg.ini` the
  first time it is seen, refreshed after each game). A dash means the table
  saves nothing or was never played. **Infos** reads the live `user/VPReg.ini`.
- **Aide** reopens the help window from the list: **Continuer** comes back to
  the tables, **Éditeur** opens the editor (`vpinball -LiveEdit`), **Quitter**
  closes everything.
- Favorites: click the star, or select a row and press **Favori**. Favorite
  tables come first and are remembered in
  `~/.local/share/VPinballX/favorite-tables.txt`.
- **Dossier…** adds every `.vpx` / `.vpz` / `.vpt` / `.fpt` of a folder
  (recursive, `cache/` skipped) to the list and remembers the folder in
  `~/.local/share/VPinballX/table-folders.txt`, so new tables there show up on
  the next run.
- **Retirer** (or the Delete key) first asks for confirmation, with the table
  path and two answers: **Retirer de la liste** hides the table (remembered in
  `~/.local/share/VPinballX/hidden-tables.txt`, it comes back if you open it
  again through **Autres fichiers**) and **Supprimer du disque** erases the
  table file. That second choice needs a second confirmation naming the file,
  and says what is *not* deleted (backglass, PUP pack, `user/VPReg.ini`, play
  history). A `.vpz` pack folder left empty is removed with it.
- Duplicates: tables sharing a file name and a size (likely copies) are looked
  for when the list opens and after each addition (**Dossier…**), without
  asking. The count sits in the status bar and, when new ones show up, a
  warning lists the groups with their full paths; it appears once per set of
  copies. The **Doublons** button reruns the search on demand and lists the
  groups again, or says there is none. Importing a folder also says how many
  tables were already listed, and opening an already known table (or a copy of
  one) through **Autres fichiers** raises a warning.
- **Infos** starts with the table itself, read by the engine through
  `vpinball -TableInfo`: the **F12 → Table Info** metadata (name, author,
  version, release date, email, website, blurb, description, rules, date saved
  and revision, screenshot, parts / images / sounds / fonts / collections, script
  lines, custom information), then the **paths** related to the table (table,
  folder, table `.ini` settings, `user/VPReg.ini`, backglass `.directb2s`,
  `pupvideos` pack, assistant report `.md`), flagged `(absent)` when missing.
  It then shows what the table remembers: the **five best scores with the name
  of the player** who made them, number of games, last game, total and average
  play time, the latest sessions (with the exit code when a game ended badly),
  and the values the table saved through `SaveValue` (credits, high scores, …)
  from the `user/VPReg.ini` next to it or from the copy kept by the launcher.
  The window opens at once with the play history and the saved values; the
  engine part is read in the background and fills in when it lands (`Lecture de
  la table par le moteur…` until then). `-TableInfo` only reads the table
  definition, not its images or sounds, so it answers in a fraction of a second
  even on a 300 Mo table, and its answer is kept in
  `table-memory/<key>/tableinfo.json` (next to a `tableinfo.stamp` holding the
  size and date of the file): a table that did not change is shown from there,
  without starting the engine.
- Per-table memory lives in `~/.local/share/VPinballX/table-memory/`, one
  folder per table (key = md5 of its real path) holding `table.txt`,
  `games.tsv` (`end<TAB>duration<TAB>exit code`, one line per finished game)
  and a `VPReg.ini` copy refreshed after each game. `table-keys.tsv` at the
  root remembers each path's key (and the tables known to have no
  `user/VPReg.ini`), so the picker does not resolve every path again. Override
  the root with `VPINBALL_TABLE_MEMORY`.
- Override the state files with `VPINBALL_FAVORITES`, `VPINBALL_TABLE_FOLDERS`,
  `VPINBALL_HIDDEN_TABLES` and `VPINBALL_TABLE_SORT`.

### Future Pinball tables

`.fpt` tables are not Visual Pinball tables: the picker lists them like the
others (`Super Spin (1977 Gottlieb) / Super Spin.fpt`), flagged **FP** in its
**Type** column, and the launcher hands them to Future Pinball itself, under
Wine, with `/open <table> /play`. The Visual Pinball engine is never asked to
open them, and they are not copied to `~/.local/share` so the folders the game
expects stay intact. Add the `Tables Future Pinball` folder with **Dossier…**.

Future Pinball is searched in the table folder and in the folders above it
(usually `<root>/Future Pinball/Future Pinball.exe`, next to the tables). Point
to it explicitly when it lives elsewhere:

```bash
VPINBALL_FP_EXE="/media/.../Future Pinball/Future Pinball.exe" vpinball-play
VPINBALL_FP_WINE=wine                                   # another Wine binary
```

When neither the game nor Wine is found, the launcher says so instead of
starting an empty session. Everything else still applies to these tables:
favorites, sorting, duplicates and the play history.

The help window shown at start-up has three buttons at the bottom:
**Continuer**, **Éditeur** (`vpinball -LiveEdit`), **Quitter**
(`scripts/vpinball-help.py`). It is laid out like a playfield: a header with the
logo and a row of inserts, each part of the help as a card, numbered steps on
amber insert badges and the key bindings as key caps. The palette follows the
desktop theme (indigo cabinet in a dark theme, cream playfield in a light one);
`VPINBALL_HELP_THEME=dark|light` forces one. `vpinball-play --help` still
prints the text as plain text.

Two tabs sit under the header, **Aide** and **Plugins et add-ons**. The second
one lists what is installed next to the engine, read from the tree the launcher
runs from (`<app>/plugins`, `../plugins`, `../lib/vpinball/plugins`,
`../share/vpinball/plugins`):

- every `plugins/*/plugin.cfg` with its name, id, version, author and the
  description the plugin gives, and a dot that is blue when its Linux library
  (`linux.x64`, `linux.aarch64`) is present and red when it is not — the card
  header counts them (`16 plugin(s) sur 17 avec leur bibliothèque Linux`) and
  names the folder the list came from;
- the add-ons those plugins feed: the **PinUP System** packs found in
  `plugins/PinUPSystem/PUPVideos` (a pointer to
  `scripts/install-pinup-system.sh` when there is none), the **ROM sets
  PinMAME** seen in `VPINBALL_PINMAME_ROMS`, `${PINMAME_HOME:-~/.pinmame}/roms`
  and `${PINMAME_HOME}`, and **AltSound** only when its folder exists.

The page is built the first time the tab is opened, so it costs nothing before
the help appears, and the tab bar keeps one tab selected at a time (a click on
the current one just re-selects it). The text printed by `vpinball-play --help`
is unchanged: the tabs only hold the window.

Before that window, the same script shows a short welcome card: the logo in a
rounded emblem, the title, a row of lamps running in chase and a pulsing bar, so
the desktop has time to open the real window instead of showing an empty screen
for a second. It stays up 0.9 s and the help window is built while it is on
screen; a click or a key skips it. `VPINBALL_SPLASH=0` removes it and
`VPINBALL_SPLASH_MS=<ms>` changes its duration.

In the editor, **Tools → Manage Plugins…** lists the plugins found at start-up
(name, id, version, author, library, loaded state). Unchecking one unloads it
immediately and stores the choice in the table's settings (same
`Plugin.<id>.Enable` setting as the in-game plugin page), so it also applies
next time the table is played. Plugin contributed settings stay in the in-game
UI (**F12**).

**Tools → Table Report…** opens the markdown report the IA Assistant writes
next to the table (`<table name>.md`), rendered in a window with a **Reload**
button. The entry is greyed out until a report exists.

**Preferences → Interface → Language** switches the editor between English,
Français, Español, Русский, 中文 and 日本語. The choice is an application
setting (`Editor.Language` in the editor settings), so it follows every table
and is remembered between runs. Translated today: the menu bar titles, the
whole **Tools** menu, the **Preferences** window and the **Plugins** and
**Table Report** windows. Untranslated labels stay in English.
Chinese and Japanese need a system CJK font (Noto CJK, Droid Sans Fallback,
WenQuanYi…): it is merged into the editor font at start-up, so restart the
editor after switching to one of them (a notice says so). Other labels use the
`Tr()` table in `src/core/I18n.cpp`: to translate a new string, wrap it with
`Tr("English text")` and add its row to the tables (a missing row shows the
English text).

**Tools → IA Assistant → Open Chat…** opens the assistant as a chat window:
the messages are bubbles (you on the right, the assistant on the left, with
the time), the field below takes several lines and **Enter** sends a message
while **Shift+Enter** starts a new line (nothing is sent while you type). The
toolbar attaches the table or the current selection to the next message, asks
for an analysis or for improvement suggestions, copies the last reply, runs it
as a table script, **applies its actions to the table**, or clears the
conversation. The window renders in the editor and in game.

The first message attaches the table on its own (metadata, parts, script, once
per chat): a system line says how much was sent, so a plain question no longer
comes back with "I can't see the table". While a request runs, nothing looks
idle: the window title counts the seconds (`Assistant IA — 12 s…`), a bubble on
the assistant side reads **The assistant is writing** with moving dots and the
provider and model that answer, a status line under the chat gives the provider
and how many characters were sent, the field is disabled and its button reads
**Waiting for the reply**. Every reply carries its header — duration, provider,
model (`4,2 s · fcc · claude-haiku-4-5`) — and keeps it after the fact. A
failure shows in a red bubble with the reason and is also pushed as a
notification, as the other editor messages are; a reply that lands while the
chat is closed announces itself the same way. The configured **Max tokens** is
used as is (a value under 128 is raised to 512): replies are not cut short any
more.

**Tools → IA Assistant → Preferences…** chooses the connection: provider
(Ollama, LM Studio, llama.cpp, OpenAI, Groq, OpenRouter, Mistral, DeepSeek, …),
endpoint, **API key**, model (with a **List models** button that queries the
endpoint), temperature, max tokens, timeout and the local-server discovery.
Connections are stored as named **profiles** in
`~/.config/vpinball/iaassistant.conf` (mode 0600, key included); the editor and
the in-game page (**F12 → Plugins → IA Assistant**) read the same file, and a
saved change applies to the next message without restarting.

The assistant can work on the whole table, not just answer questions: every
request carries the table metadata, the parts (name, type, position), the
collections and the script, and the model is asked to answer with a
`json` block when it changes something. **Apply** (⚡ in the toolbar) then runs
those actions on the open table:

- `set_table_info` — name, author, version, release date, email, website, blurb,
  description, rules and custom information (the **F12 → Table Info** page);
- `set_script` — the whole VBScript of the table;
- `add_part`, `move_part`, `rename_part`, `delete_part` — any editor part type
  (`bumper`, `light`, `trigger`, `surface`, `flipper`, `target`, `kicker`, …),
  created, moved or removed through the editor itself;
- `set_table_setting` — a table setting by group and property
  (`{"group":"Physics","prop":"Gravity","value":9.8}`).

The applied changes mark the table as modified, so **Save** writes them; the
chat reports how many actions ran and lists the ones that failed (no table
open, unknown part, locked table, …).

### Measure a table

The binary measures a session itself, so the table script no longer needs a
timer that calls `QuitPlayer` (which changed what was measured):

```bash
vpinball -Play tables/exampleTable.vpz -RunFrames 600 -exit -DumpMetrics metrics.json
vpinball -AuditJson tables/exampleTable.vpz audit.json   # exit code 1 when errors are found
vpinball -TableInfo tables/exampleTable.vpz info.json    # F12 metadata + related paths
```

- **-RunFrames N** ends the session through the normal shutdown path after `N`
  rendered frames; **-exit** leaves it without the pause menu (frontends).
- **-DumpMetrics file.json** writes one sample per rendered frame (`frame_us`,
  `physics_us`, `script_us`, `prepare_us`, `render_us`, `sleep_us`), the
  averages (`summary`) and the session events (`first_frame`,
  `game_loop_start`, `run_frames_reached`) as JSON.
- **-AuditJson** answers the same checks as `-Audit` as JSON: one `issues`
  entry per finding (`severity`, `part`, `message`) plus the `stats` of the
  table (sound, image, primitive sizes).
- **-TableInfo** writes the information the in-game **F12 → Table Info** page
  shows, plus the paths related to the table: `paths` holds one entry per file
  or folder (`what`, `path`, `exists`). Standard output when the file is
  omitted; the picker's **Infos** window uses it. It reads only the table
  definition and stops there, so a table of several hundred Mo answers in a
  fraction of a second instead of loading all its images and sounds; the item
  counts are then the ones the file declares (groups a legacy table derives
  from its layers are only added by a full load). VPZ packs are still loaded in
  full.

In-game: **F12** = options / menu, **Esc** = leave table.

### Bundled layout

| Path | Role |
|------|------|
| `plugins/` | Linux plugins (`plugin-*.so` + `plugin.cfg`) |
| `music/` | Shared music (`PlayMusic()` / legacy paths) |
| `docs/` | Linux install, changelog, physics, hotkeys, … |
| `scripts/` | `Controller.vbs`, `core.vbs`, system VBS |
| `tables/` | Sample tables (e.g. `exampleTable`) |
| `plugins/PinUPSystem/` | PinUP Player data installed by `install-pinup-system.sh` (`PUPVideos/`), local only |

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
- PinUP System: `./scripts/install-pinup-system.sh` installs the official
  [PinUP Player package](https://www.nailbuster.com/wikipinup/doku.php?id=pinup_player_install)
  (`--check`, `--full`, `--offline`) into `plugins/PinUPSystem`, wires the packs to
  the native `pup` plugin and fills `[Plugin.PUP]`. Usage: one folder per game named
  after its ROM under `PUPVideos/` (or `pupvideos/` next to the table), then
  **F12 → Plugins → PUP** for the global folder, volume and screen margins — the
  start-up log prints `PUP path: …` when a pack is picked up. Details:
  [docs/LINUX_WINDOWS_BRIDGES.md](docs/LINUX_WINDOWS_BRIDGES.md). The front-end
  PinUP Popper and the Windows binaries are not ported.
- Community wiki (unofficial): [dekay/vpinball-wiki](https://github.com/dekay/vpinball-wiki).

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
