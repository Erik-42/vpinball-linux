# Installation Linux

Ce document couvre Visual Pinball X sous Linux (app + scripts VBS + plugins).

## Principe important

Le binaire Linux utilise :

- `RPATH=$ORIGIN` pour les bibliothèques embarquées
- `SDL_GetBasePath()` pour trouver `assets/`, `scripts/`, `plugins/` et `docs/`

Donc **binaire, libs, assets, scripts, plugins et music doivent rester dans le même dossier**.

Layout cible :

```text
/usr/local/lib/vpinball/          # ou /usr/lib/vpinball avec le .deb
  VPinballX_BGFX                  # binaire réel
  vpinball -> VPinballX_BGFX      # nom stable
  libSDL3.so* / libbgfx.so / ...
  assets/
  scripts/                        # Controller.vbs, core.vbs, …
  plugins/                        # PinMAME, B2S, FlexDMD, DOF, PUP, Serum, …
  music/                          # musiques partagées (PlayMusic)
  docs/
  tables/
/usr/local/bin/vpinball -> ../lib/vpinball/vpinball
/usr/local/bin/vpinball-play      # aide + choix de table
```

## 1. Dépendances système

```bash
./scripts/bootstrap-linux-deps.sh
```

Ce script demande ton mot de passe `sudo` et installe cmake, debhelper, headers GL/X11, etc.

## 2. Compilation complète

Prérequis et dépendances externes : voir `make/README.md` (section linux-x64).

```bash
platforms/linux-x64/external.sh
# si cmake système absent, utilise celui du dépôt :
export PATH="$PWD/tools:$PATH"
cmake -DCMAKE_BUILD_TYPE=Release -B build
cmake --build build --target vpinball -j"$(nproc)"
```

## 3. Archive portable

```bash
./scripts/stage-linux-portable.sh
cd dist/vpinball-linux
./vpinball -v
sudo ./install.sh
```

## 4. Paquet .deb redistribuable (recommandé)

Sans rebuild source, à partir du binaire portable :

```bash
./scripts/make-deb.sh
sudo dpkg -i dist/vpinball_*_amd64.deb
sudo apt-get install -f
vpinball -v
```

Ce `.deb` embarque le binaire, les libs (SDL3, bgfx, …), assets et scripts
sous `/usr/lib/vpinball/`. Compatible Debian / Ubuntu / Linux Mint (amd64).

Désinstaller :

```bash
sudo apt remove vpinball
```

## 5. AppImage

```bash
./scripts/make-appimage.sh
chmod +x dist/VPinballX-*.AppImage
./dist/VPinballX-*.AppImage
./dist/VPinballX-*.AppImage -LiveEdit
./dist/VPinballX-*.AppImage -Play /chemin/table.vpx
```

Aucune installation système. Compatible la plupart des distros Linux amd64.

## 6. Paquet .deb (via dpkg-buildpackage)

Nécessite les deps installées + `third-party` construit :

```bash
dpkg-buildpackage -us -uc -b
sudo dpkg -i ../vpinball_*.deb ../vpinball-common_*.deb
sudo apt-get install -f
```

## Lancer

```bash
vpinball-play                 # aide + choix de table
vpinball -LiveEdit
vpinball -Play /chemin/vers/table.vpx
```

Les tables embarquées sont dans `/usr/lib/vpinball/tables/` (`.deb`)
ou `…/usr/lib/vpinball/tables/` (AppImage).

Le sélecteur de `vpinball-play` propose un champ de recherche à côté de
« Tables », une colonne ★ pour les favorites, les colonnes « Highscore » et
« Joueur », les boutons « ★ Favoris » et « Infos », le menu « Tri » et les
boutons Aide / Quitter / Dossier… / Favori / Retirer / Autres fichiers /
Jouer.

- « Aide » rouvre la fenêtre d'aide depuis la liste : Continuer revient aux
  tables, Éditeur lance `vpinball -LiveEdit`, Quitter ferme tout.
- « Tri » change l'ordre de la liste : Défaut (ordre du lanceur), Nom A→Z,
  Nom Z→A, Fichier récent / Fichier ancien (date du fichier de la table),
  Dernière partie / Nb parties (d'après l'historique des parties), Flipper
  ancien / Flipper récent (année de la machine réelle, lue entre parenthèses
  dans le nom : `Attack from Mars (Bally 1995).vpx` donne 1995 ; les tables
  sans année passent à la fin). Les favorites restent toujours en tête et le
  choix est retenu dans `table-sort.txt`.
- « Highscore » et « Joueur » affichent le meilleur score enregistré par la
  table via `SaveValue` et le nom enregistré à côté, lus dans le
  `user/VPReg.ini` de la table ou dans la copie gardée par le lanceur. Un
  tiret signifie que la table n'enregistre rien ou n'a pas encore été jouée.

- Les tables ouvertes via « Autres fichiers » réapparaissent en tête de liste
  (`recent-tables.txt`, supprimer une ligne retire la table).
- Les favorites (clic sur ★ ou bouton « Favori ») passent en tête et sont
  stockées dans `favorite-tables.txt`.
- « Dossier… » ajoute toutes les tables d'un dossier (récursif, `cache/`
  ignoré) et mémorise le dossier dans `table-folders.txt` : les nouvelles
  tables qu'il contient apparaissent ensuite.
- « Retirer » (ou la touche Suppr) enlève la table sélectionnée de la liste ;
  son chemin est ajouté à `hidden-tables.txt` et la table revient si vous la
  rouvrez par « Autres fichiers ».
- Les doublons sont vérifiés automatiquement, sans bouton : à l'ouverture de la
  liste et après chaque ajout (bouton « Dossier… »), les tables qui ont le même
  nom et la même taille sont signalées par une fenêtre listant les groupes avec
  leurs chemins complets (une fois par série de copies). Le nombre reste
  visible dans la barre d'état. Un dossier ajouté indique aussi combien de
  tables étaient déjà dans la liste, et ouvrir par « Autres fichiers » une
  table déjà connue (ou sa copie) affiche une alerte.
- Le dialogue de fichiers se rouvre dans le dernier dossier utilisé.
- « Infos » affiche ce que la table a retenu : nombre de parties, dernière
  partie, temps de jeu total et moyen, dernières sessions (avec le code de
  sortie si la partie s'est mal terminée) et les valeurs enregistrées par la
  table via `SaveValue` (crédits, high scores…), lues dans le `user/VPReg.ini`
  voisin ou dans la copie gardée par le lanceur.
- Chaque table a son dossier dans `table-memory/` (clé = md5 du chemin réel) :
  `table.txt` (chemin), `games.tsv` (une ligne `fin<TAB>durée<TAB>code` par
  partie terminée) et une copie de `VPReg.ini` rafraîchie après chaque partie.
  La racine se change avec `VPINBALL_TABLE_MEMORY`.

La fenêtre d'aide affichée au lancement a trois boutons en bas : Continuer,
Éditeur (`vpinball -LiveEdit`) et Quitter (`scripts/vpinball-help.py`, repli
`zenity` / `yad`). `vpinball-play --help` imprime le texte dans le terminal.

## Chemins utilisateur

| Chemin | Rôle |
|--------|------|
| `~/.local/share/VPinballX/` | Préférences |
| `~/.local/share/VPinballX/recent-tables.txt` | Tables récentes du sélecteur (`vpinball-play`) |
| `~/.local/share/VPinballX/favorite-tables.txt` | Tables favorites (★) du sélecteur |
| `~/.local/share/VPinballX/table-folders.txt` | Dossiers de tables ajoutés via « Dossier… » |
| `~/.local/share/VPinballX/hidden-tables.txt` | Tables retirées de la liste (« Retirer ») |
| `~/.local/share/VPinballX/table-sort.txt` | Ordre choisi dans « Tri » |
| `~/.local/share/VPinballX/table-memory/` | Mémoire par table : parties jouées, durée, copie de `VPReg.ini` |
| `~/.local/share/VPinballX/last-table-dir.txt` | Dernier dossier ouvert par le sélecteur |
| Dossier Documents | Tables (par défaut) |
| `/usr/lib/vpinball/` ou `/usr/local/lib/vpinball/` | Installation lecture seule |

## Dépannage rapide

### Libs introuvables

Vérifier que les `.so` sont bien à côté du binaire :

```bash
ls "$(dirname "$(readlink -f "$(which vpinball)")")"
ldd "$(readlink -f "$(which vpinball)")"
```

### Assets / scripts manquants

Si VPX démarre mais se plaint d’assets absents, l’install a probablement
copié seulement le binaire dans `/usr/bin`. Réinstallez avec `./install.sh`
ou le paquet `.deb` pour restaurer le layout complet.

## VPinMAME / PinUP / XDMD sous Linux

Pas de port des EXE Windows : utilisez les plugins Linux (`pinmame`, `pup`,
`alphadmd`/`flexdmd`). Pour brancher vos ROMs / PUPVideos locales :

```bash
./scripts/setup-linux-bridges.sh
```

Détails : [LINUX_WINDOWS_BRIDGES.md](LINUX_WINDOWS_BRIDGES.md).

Les packs PUP viennent du paquet officiel PinUP System (Windows) : le script
le télécharge, l'extrait et le branche sur le plugin Linux `pup`.

```bash
./scripts/install-pinup-system.sh        # paquet officiel + réglages [Plugin.PUP]
./scripts/install-pinup-system.sh --check
```

Le front-end PinUP Popper reste un logiciel Windows (non porté) ; les packs PUP,
eux, sont joués nativement. Détails et lien du guide amont :
[LINUX_WINDOWS_BRIDGES.md](LINUX_WINDOWS_BRIDGES.md).

## Activer / désactiver les plugins depuis l'éditeur

Dans l'éditeur, **Tools → Manage Plugins…** liste les plugins trouvés au
démarrage (nom, identifiant, version, auteur, bibliothèque, état). Décocher un
plugin le décharge immédiatement ; le choix est enregistré dans les réglages de
la table (clé `Plugin.<id>.Enable`, la même que la page plugins du menu en jeu
F12) et s'applique donc aussi à la prochaine partie. Les réglages apportés par
un plugin restent dans le menu en jeu (F12).

Le rapport Markdown écrit par le plugin IA à côté de la table (`<nom>.md`) se
relit dans l'éditeur par **Tools → Table Report…** ; l'entrée est grisée tant
qu'aucun rapport n'existe. Détails : [IA_ASSISTANT_PLUGIN.md](IA_ASSISTANT_PLUGIN.md).

## Langue de l'éditeur

**Préférences → Interface → Langue** (menu **Éditeur → Préférences**) propose
English, Français, Español, Русский, 中文 et 日本語. Le choix est un réglage
applicatif (`Editor.Language` dans les réglages de l'éditeur) : il vaut pour
toutes les tables et est relu au démarrage.

Sont traduits aujourd'hui les titres de la barre de menus, tout le menu
**Outils**, la fenêtre **Préférences** et les fenêtres **Plugins** et
**Rapport de table** ; les autres libellés restent en anglais. Les chaînes
passent par la table de `src/core/I18n.cpp` : pour traduire un nouveau texte,
l'envelopper avec `Tr("texte anglais")` puis ajouter sa ligne dans la table
(sans ligne, le texte anglais s'affiche).

Le chinois et le japonais demandent une police CJK système (Noto CJK, Droid
Sans Fallback, WenQuanYi…) : elle est fusionnée dans la police de l'éditeur au
démarrage, d'où la demande de redémarrer l'éditeur après le changement.
