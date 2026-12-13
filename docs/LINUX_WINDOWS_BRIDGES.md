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

## Utiliser un pack PUP dans VPinball

1. Paquet installé (section ci-dessus) : les packs vivent dans
   `plugins/PinUPSystem/PUPVideos/`.
2. Ranger le pack sous le nom que la table transmet au player — en pratique le nom de ROM
   PinMAME (`afm_113b`, `mb_106b`, …). Deux emplacements possibles, le premier trouvé gagne :
   - à côté de la table : `pupvideos/<rom>/` (pratique pour une seule table) ;
   - global : `plugins/PinUPSystem/PUPVideos/<rom>/` (ou `<namespace>/<rom>/`).
3. Lancer la table normalement (`vpinball-play`) : le plugin `pup` intercepte
   `PinUpPlayer.PinDisplay` dans le script, donc le pack est joué sans rien installer côté
   Windows. Il lit le fichier `.pup` du pack et affiche les vidéos dans ses propres fenêtres
   (backglass, écran DMD, topper).
4. Régler en jeu : **F12 → Plugins → PUP**
   - **PinUp Player Folder** (`PUPFolder`) : racine qui contient `pupvideos` — posée par le
     script sur `~/.config/vpinball/pup` ;
   - **Main Volume**, et les marges **Backglass / ScoreView / Topper** si les vidéos débordent
     de leur écran.
5. Vérifier dans `~/.local/share/VPinballX/10.8/vpinball.log` :

   | Ligne du log | Signification |
   |---|---|
   | `PUP path: …/pupvideos/<rom>` | pack trouvé et chargé |
   | `No global PUP folder configured` | `PUPFolder` vide : seul `pupvideos/` à côté de la table est lu |
   | `PUP folder was not found (settings is '…')` | chemin de `PUPFolder` invalide |

Un pack PUP n'est fait que de vidéos et d'un `.pup` : les packs prévus pour `PinUpPlayer.exe`
fonctionnent tels quels, sans Wine.

## Données locales (ROMs / PUPVideos)

Gardez les dossiers Windows **en local uniquement** (ignorés par git). Le script
`scripts/setup-linux-bridges.sh` branche :

- `~/.pinmame/roms` → `plugins/VPinMAME/roms` (défaut Linux du plugin PinMAME)
- un dossier PUP global pointant vers `plugins/PinUPSystem/PUPVideos`
  (ou utilisez un dossier `pupvideos/` à côté de chaque table)

## Tables Future Pinball (.fpt)

Les tables `.fpt` sont un autre moteur : Visual Pinball ne les ouvre pas. Le
lanceur (`vpinball-play`) les liste avec les autres tables et confie leur
exécution à **Future Pinball sous Wine** :

```bash
wine "<dossier>/Future Pinball/Future Pinball.exe" /open "<table>.fpt" /play
```

- Ajoutez le dossier `Tables Future Pinball` avec **Dossier…** : chaque table
  garde le nom de son dossier (`Super Spin (1977 Gottlieb) / Super Spin.fpt`).
- L'exécutable est cherché dans le dossier de la table puis dans les dossiers
  au-dessus (`<racine>/Future Pinball/Future Pinball.exe`).
- Surcharges : `VPINBALL_FP_EXE` (chemin de l'exécutable) et
  `VPINBALL_FP_WINE` (binaire Wine, `wine` par défaut).
- Wine absent ou exécutable introuvable : le lanceur l'annonce au lieu de
  démarrer une session vide.
- Les fichiers ne sont pas copiés dans `~/.local/share/VPinballX/tables` : le
  jeu attend ses dossiers d'origine. Favoris, tri, doublons et historique des
  parties fonctionnent comme pour les autres tables.

## Ce qui n’est pas porté

- `PinUpMenu.exe`, Popper, Capture, Google Home, etc. : UI Windows — non portées
- Drivers DirectOutput Windows : utilisez le plugin `dof` Linux
- UltraDMD.exe : utilisez FlexDMD / AlphaDMD

Pour tester une table SS/VPM : placez la ROM dans `~/.pinmame/roms`, lancez
`vpinball-play`, activez les plugins PinMAME / PUP si besoin (F12 → plugins).
