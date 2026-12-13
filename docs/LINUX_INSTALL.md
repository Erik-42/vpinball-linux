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
« Tables », une colonne ★ pour les favorites, le filtre « ★ Favoris » et les
boutons Quitter / Dossier… / Favori / Retirer / Autres fichiers / Jouer.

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
- Le dialogue de fichiers se rouvre dans le dernier dossier utilisé.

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
