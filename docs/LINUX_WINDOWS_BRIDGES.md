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
