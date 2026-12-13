# Pont Windows → Linux (VPinMAME / PinUP / XDMD)

Les packs Windows `plugins/VPinMAME`, `plugins/PinUPSystem` et `plugins/XDMD`
(EXE/DLL/vidéos/ROMs) **ne tournent pas nativement sous Linux**. Sous VPX Linux
on utilise les plugins déjà fournis :

| Pack Windows | Plugin Linux | Remplace |
|--------------|--------------|----------|
| Visual PinMAME (`VPinMAME.Controller`) | `plugins/pinmame` | Emulation ROM + DMD |
| PinUP System / PinUpPlayer | `plugins/pup` | Vidéos PUP / overlays |
| XDMD / UltraDMD / pinDMD | `plugins/alphadmd`, `flexdmd`, `dmdutil` | Affichages DMD |

Les scripts VBS qui font `CreateObject("VPinMAME.Controller")` ou
`CreateObject("PinUpPlayer.PinDisplay")` sont interceptés par ces plugins
(`SetCOMObjectOverride`) — pas besoin de Wine pour le cas normal.

## Installer PinUP System (PinUP Player)

Le lecteur PUP vient du paquet officiel Windows. Pages amont :
[install_guide](https://www.nailbuster.com/wikipinup/doku.php?id=install_guide) et, pour la
version maintenue, [pinup_player_install](https://www.nailbuster.com/wikipinup/doku.php?id=pinup_player_install).
`scripts/install-pinup-system.sh` télécharge ce paquet, l'extrait et le branche sur VPinball :

```bash
./scripts/install-pinup-system.sh                  # paquet officiel, données PUP
./scripts/install-pinup-system.sh --full           # + binaires Windows et VLC (usage Wine)
./scripts/install-pinup-system.sh --check          # ce qui est installé, sans rien changer
./scripts/install-pinup-system.sh --offline ~/Téléchargements/PinUPPlayer_v150_2025.zip
```

Ce qui est posé :

- `plugins/PinUPSystem/PUPVideos/<jeu>/` : les packs lus par le plugin `pup`. La fusion ne
  supprime rien, les packs déjà présents (vos données locales) restent en place ;
- `~/.config/vpinball/pup/pupvideos` → lien vers ce dossier, et les réglages `[Plugin.PUP]` de
  `VPinballX.ini` (`Enable = 1`, `PUPFolder = ~/.config/vpinball/pup`) remplis uniquement s'ils
  sont vides — une valeur existante qui fonctionne est conservée, une sauvegarde
  `VPinballX.ini.pup-bak` est écrite avant toute modification ;
- `plugins/PinUPSystem/README.linux.txt` : rappel de ce qui sert sous Linux.

`vpinball-play` refait ce branchement en silence à chaque démarrage : un pack déposé à la main
dans `PUPVideos/` est donc pris en compte sans relancer quoi que ce soit. Réglages : menu en jeu
**F12 → Plugins → PUP**.

Non repris : `PinUpPlayer.exe`, `PinUpDisplay.exe`, le VLC embarqué, les pilotes VPinMAME/B2S et
le front-end **PinUP Popper** — ce sont des logiciels Windows. Les packs PUP sont joués
nativement par `plugins/pup` ; `--full` installe malgré tout ces fichiers si vous voulez les
lancer sous Wine.

## Données locales (ROMs / PUPVideos)

Gardez les dossiers Windows **en local uniquement** (ignorés par git). Le script
`scripts/setup-linux-bridges.sh` branche :

- `~/.pinmame/roms` → `plugins/VPinMAME/roms` (défaut Linux du plugin PinMAME)
- un dossier PUP global pointant vers `plugins/PinUPSystem/PUPVideos`
  (ou utilisez un dossier `pupvideos/` à côté de chaque table)

## Ce qui n’est pas porté

- `PinUpMenu.exe`, Popper, Capture, Google Home, etc. : UI Windows — non portées
- Drivers DirectOutput Windows : utilisez le plugin `dof` Linux
- UltraDMD.exe : utilisez FlexDMD / AlphaDMD

Pour tester une table SS/VPM : placez la ROM dans `~/.pinmame/roms`, lancez
`vpinball-play`, activez les plugins PinMAME / PUP si besoin (F12 → plugins).
