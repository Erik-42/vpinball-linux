# Installation Linux (application de base)

Ce document couvre uniquement l’application Visual Pinball X sous Linux.
Les plugins (PinMAME, DMD, B2S, IA Assistant, etc.) seront traités ensuite.

## Principe important

Le binaire Linux utilise :

- `RPATH=$ORIGIN` pour les bibliothèques embarquées
- `SDL_GetBasePath()` pour trouver `assets/`, `scripts/` et `docs/`

Donc **binaire, libs, assets et scripts doivent rester dans le même dossier**.

Layout cible :

```text
/usr/local/lib/vpinball/          # ou /usr/lib/vpinball avec le .deb
  VPinballX_BGFX                  # binaire réel
  vpinball -> VPinballX_BGFX      # nom stable
  libSDL3.so* / libbgfx.so / ...
  assets/
  scripts/
  docs/
/usr/local/bin/vpinball -> ../lib/vpinball/vpinball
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

## Lancement

```bash
vpinball
vpinball -LiveEdit
vpinball -Play /chemin/vers/table.vpx
```

## Chemins utilisateur

| Chemin | Rôle |
|--------|------|
| `~/.local/share/VPinballX/` | Préférences |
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
