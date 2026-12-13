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

## Guide PinUp System (Windows)

Les données PUP (packs de vidéos, overlays, dossier `PUPVideos`) viennent de
PinUP System, installé sous Windows en suivant le guide officiel :
[install_guide — PinUP Virtual Pinball System](https://www.nailbuster.com/wikipinup/doku.php?id=install_guide)
(« Installing PinUP System v1.4 » : **STEP ONE** PinUP Player, **STEP TWO**
PinUP Popper FrontEnd, optionnel).

Sous Linux, seul le lecteur **PinUP Player** a un équivalent (`plugins/pup`) :
le guide sert à installer le pack côté Windows, puis à copier `PUPVideos` dans
l'arborescence Linux (voir ci-dessous). Les étapes propres à Windows (mise à
l'échelle DPI à 100 %, droits administrateur, `PinUpMenu.exe`, thèmes Popper)
ne s'appliquent pas ici.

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
