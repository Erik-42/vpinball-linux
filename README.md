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

All releases are available on the [releases page](https://github.com/vpinball/vpinball/releases).

## Documentation

Documentation is currently sparse. Check the [docs](docs) directory for various guides and references.

An [unofficial wiki](https://github.com/dekay/vpinball-wiki) is currently being developed. Community contributions, suggestions, and help are welcome to improve the resource for all users.

## How to build

Build instructions are available in the [make directory README](make/README.md).

## Installation sur Linux

### Via le paquet .deb (recommandé)

Téléchargez le dernier paquet `.deb` depuis la [page des releases](https://github.com/vpinball/vpinball/releases) et installez-le :

```bash
sudo dpkg -i vpinball_<version>_amd64.deb
sudo apt-get install -f  # au cas où des dépendances manqueraient
```

Cela installe :
- Le binaire `vpinball` dans `/usr/bin/`
- Les bibliothèques embarquées dans `/usr/lib/vpinball/`
- Les entrées de menu **Visual Pinball X**
- L'icône de l'application

> **Note** : Les bibliothèques externes (SDL3, bgfx, freeimage, openxr, winevbs, hidapi, etc.) sont embarquées dans le package pour une compatibilité maximale avec Debian 12/13, Ubuntu 22.04/24.04, et Linux Mint 21/22.

### Installer des plugins (optionnel)

VPX supporte des plugins pour étendre les fonctionnalités. Les plugins peuvent être installés indépendamment du package principal :

```bash
# Installer un plugin depuis un fichier .deb
sudo dpkg -i vpinball-plugin-<name>_*_amd64.deb

# Ou depuis un archive portable
tar -xzf vpinball-plugin-<name>_*_linux-x64.tar.gz -C ~/.config/vpinball/plugins/
```

Pour une liste complète des plugins disponibles, voyez [docs/PLUGINS.md](docs/PLUGINS.md).

Exemples de plugins populaires :
- **IAAssistant** : Génération et analyse de tables par IA
- **PinMAME** : Émulation de machines réelles
- **BAM** : Suivi de tête et effets visuels avancés
- **DOF** : Feedback physique (succession, etc.)

### Via l'AppImage (alternative simple)

1. Téléchargez le fichier `VPinballX-*.AppImage` depuis les releases
2. Rendez-le exécutable : `chmod +x VPinballX-*.AppImage`
3. Lancez : `./VPinballX-*.AppImage`

L'AppImage contient tout le nécessaire et n'installe rien dans le système.

### Via le script d'installation manuel

Si vous avez téléchargé l'archive `vpinball-linux.tar.gz` ou `VPinballX-*.AppImage` depuis les releases :

```bash
# Pour le tarball
tar xzf vpinball-linux.tar.gz
cd vpinball-linux
sudo ./install.sh
```

**Note** : L'AppImage est autonome et ne nécessite pas d'installation.

### Lancer une table spécifique

```bash
# Jouer à une table
vpinball -play /chemin/vers/table.vpz

# Ouvrir l'éditeur
vpinball -LiveEdit /chemin/vers/table.vpz
```

Si aucune table n'est spécifiée avec `-play`, le jeu démarre et vous permet de choisir une table.

## IA Assistant Plugin

Visual Pinball X inclut un **plugin IA Assistant** qui permet d'utiliser des modèles d'intelligence artificielle pour :

- **Analyser les tables existantes** et suggérer des améliorations
- **Générer des éléments de table** (bumpers, targets, flippers, etc.) à partir de thèmes
- **Créer des scripts VBS** personnalisés pour les tables

### Providers IA Supportés

- **Ollama Local** (par défaut) : Modèles locaux via http://localhost:11434 - Aucun token API requis
- **FreeLlmApi** : API gratuite pour les modèles Llama
- **FCC** : API Free Code Camp
- **OpenAI** : GPT-4 et autres modèles OpenAI
- **OpenAI-Compatible** : Tout endpoint compatible OpenAI

### Configuration

```bash
# Copier le fichier d'exemple de configuration
cp /usr/share/doc/vpinball-plugin-iaassistant/iaassistant.conf.example ~/.config/vpinball/iaassistant.conf

# Modifier la configuration pour votre provider IA préféré
nano ~/.config/vpinball/iaassistant.conf
```

**Sécurité** : Le fichier de configuration est créé avec des permissions 0600 (lecture/écriture uniquement par le propriétaire). La variable d'environnement `VPX_IA_API_KEY` peut être utilisée pour fournir la clé API sans la mettre dans le fichier.

### Utilisation dans l'éditeur

1. Lancez Visual Pinball X
2. Allez dans **Plugins > IA Assistant**
3. L'assistant peut être utilisé pour :
   - Analyser la table active
   - Générer des éléments à partir d'un thème
   - Obtenir des suggestions d'amélioration
   - Exécuter des prompts personnalisés

Voir [docs/IA_ASSISTANT_PLUGIN.md](docs/IA_ASSISTANT_PLUGIN.md) pour plus de détails.

## Plugin Packaging Status

Les plugins ont été adaptés pour la distribution par paquets `.deb` standalone avec:
- Configuration RPATH (`$ORIGIN/../..;$ORIGIN`) pour la découverte des bibliothèques système
- Directives `install()` pour les fichiers `.so` et `plugin.cfg`
- Support des dépendances partagées (VNI, Serum, etc.)

### Plugins adaptés
| Plugin | Installation Linux |
|--------|-------------------|
| UpscaleDMD | ✅ `/usr/lib/vpinball/plugins/upscaledmd/` |
| Nixie | ✅ `/usr/lib/vpinball/plugins/nixie/` (avec layouts/) |
| RemoteControl | ✅ `/usr/lib/vpinball/plugins/remote-control/` |
| HelloScript | ✅ `/usr/lib/vpinball/plugins/helloscript/` |
| HelloWorld | ✅ `/usr/lib/vpinball/plugins/helloworld/` |
| IAAssistant | ✅ `/usr/lib/vpinball/plugins/iaassistant/` |
| Inspector | ✅ `/usr/lib/vpinball/plugins/inspector/` (avec assets/) |
| WMP | ✅ `/usr/lib/vpinball/plugins/wmp/` |
| B2S | ✅ `/usr/lib/vpinball/plugins/b2s/` |
| AlphaDMD | ✅ `/usr/lib/vpinball/plugins/alphadmd/` |
| FlexDMD | ✅ `/usr/lib/vpinball/plugins/flexdmd/` (avec assets/) |
| PUP | ✅ `/usr/lib/vpinball/plugins/pup/` (avec libpupdmd.so) |
| VNI | ✅ `/usr/lib/vpinball/plugins/vni/` (avec libvni.so) |
| Serum | ✅ `/usr/lib/vpinball/plugins/serum/` (avec libserum.so) |
| DOF | ✅ `/usr/lib/vpinball/plugins/dof/` (avec libdof.so) |
| DMDUtil | ✅ `/usr/lib/vpinball/plugins/dmdutil/` (avec libdmdutil.so) |
| PinMAME | ✅ `/usr/lib/vpinball/plugins/pinmame/` (avec libpinmame.so) |
| AltSound | ✅ `/usr/lib/vpinball/plugins/altsound/` (avec libaltsound.so) |
| BAM | ✅ `/usr/lib/vpinball/plugins/bam/` (nécessite un fournisseur shm POSIX) |

## Participate

Read through our [contribution](CONTRIBUTING.md) rules carefully before opening PRs, please.