#!/usr/bin/env bash
# Install Visual Pinball X (base app) on Linux.
# Layout keeps binary + bundled libs + assets + scripts together ($ORIGIN / SDL_GetBasePath).

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
INSTALL_PREFIX="${INSTALL_PREFIX:-/usr/local}"
LIB_DIR="${INSTALL_PREFIX}/lib/vpinball"
BIN_DIR="${INSTALL_PREFIX}/bin"
DESKTOP_DIR="${XDG_DATA_HOME:-${HOME}/.local/share}/applications"
ICON_BASE="${XDG_DATA_HOME:-${HOME}/.local/share}/icons/hicolor"

find_binary() {
   local candidates=(
      "${SCRIPT_DIR}/build/VPinballX_BGFX"
      "${SCRIPT_DIR}/build/VPinballX_GL"
      "${SCRIPT_DIR}/VPinballX_BGFX"
      "${SCRIPT_DIR}/VPinballX_GL"
      "${SCRIPT_DIR}/obj-x86_64-linux-gnu/VPinballX_BGFX"
      "${SCRIPT_DIR}/obj-x86_64-linux-gnu/VPinballX_GL"
   )
   local c
   for c in "${candidates[@]}"; do
      if [[ -f "${c}" && -x "${c}" ]]; then
         printf '%s\n' "${c}"
         return 0
      fi
   done
   return 1
}

copy_tree() {
   local src="$1"
   local dst="$2"
   if [[ ! -d "${src}" ]]; then
      return 1
   fi
   mkdir -p "${dst}"
   cp -a "${src}/." "${dst}/"
}

echo "Installation de Visual Pinball X (base Linux)..."
echo "Préfixe: ${INSTALL_PREFIX}"

BINARY_SRC="$(find_binary)" || {
   echo "Erreur: binaire VPinballX_BGFX / VPinballX_GL introuvable."
   echo "Compilez d'abord, ou placez le binaire à la racine du dépôt."
   exit 1
}

BINARY_NAME="$(basename "${BINARY_SRC}")"
BINARY_DIR="$(cd "$(dirname "${BINARY_SRC}")" && pwd)"

echo "Binaire source: ${BINARY_SRC}"

# Prefer assets/scripts next to the binary (post-build layout), else source tree.
ASSETS_SRC="${BINARY_DIR}/assets"
DOCS_SRC="${BINARY_DIR}/docs"
if [[ -d "${SCRIPT_DIR}/src/scripts" ]]; then
   SCRIPTS_SRC="${SCRIPT_DIR}/src/scripts"
elif [[ -d "${BINARY_DIR}/scripts" ]]; then
   SCRIPTS_SRC="${BINARY_DIR}/scripts"
else
   SCRIPTS_SRC="${SCRIPT_DIR}/scripts"
fi
[[ -d "${ASSETS_SRC}" ]] || ASSETS_SRC="${SCRIPT_DIR}/src/assets"
[[ -d "${ASSETS_SRC}" ]] || ASSETS_SRC="${SCRIPT_DIR}/assets"
[[ -d "${DOCS_SRC}" ]] || DOCS_SRC="${SCRIPT_DIR}/docs"
PLUGINS_SRC="${BINARY_DIR}/plugins"
if [[ ! -d "${PLUGINS_SRC}" ]] || ! compgen -G "${PLUGINS_SRC}/*/plugin-*.so" >/dev/null; then
   PLUGINS_SRC="${SCRIPT_DIR}/plugins"
fi

if [[ ! -d "${ASSETS_SRC}" || ! -d "${SCRIPTS_SRC}" ]]; then
   echo "Erreur: dossiers assets/ et scripts/ requis à côté du binaire ou dans le dépôt."
   exit 1
fi

echo "Installation vers ${LIB_DIR}..."
sudo mkdir -p "${LIB_DIR}" "${BIN_DIR}"
sudo install -Dm755 "${BINARY_SRC}" "${LIB_DIR}/${BINARY_NAME}"
sudo ln -sfn "${BINARY_NAME}" "${LIB_DIR}/vpinball"
sudo ln -sfn "../lib/vpinball/vpinball" "${BIN_DIR}/vpinball"
sudo install -Dm755 "${SCRIPT_DIR}/scripts/vpinball-play.sh" "${BIN_DIR}/vpinball-play"
sudo install -Dm755 "${SCRIPT_DIR}/scripts/vpinball-picker.py" "${LIB_DIR}/vpinball-picker.py"
sudo install -Dm755 "${SCRIPT_DIR}/scripts/vpinball-help.py" "${LIB_DIR}/vpinball-help.py"
sudo install -Dm755 "${SCRIPT_DIR}/scripts/setup-linux-bridges.sh" "${LIB_DIR}/setup-linux-bridges.sh"
sudo install -Dm755 "${SCRIPT_DIR}/scripts/install-pinup-system.sh" "${LIB_DIR}/install-pinup-system.sh"

# Bundled runtime libs (same directory as binary for $ORIGIN). The vendored runtime libraries keep
# the versioned sonames the binary is linked against, the build tree only holds flat copies.
shopt -s nullglob
LIBS_DIR="${SCRIPT_DIR}/third-party/runtime-libs/linux-x64"
[[ -d "${LIBS_DIR}" ]] || LIBS_DIR="${BINARY_DIR}"
RUNTIME_LIBS=(
   "${LIBS_DIR}"/libSDL3.so*
   "${LIBS_DIR}"/libSDL3_ttf.so*
   "${LIBS_DIR}"/libfreeimage.so*
   "${LIBS_DIR}"/libhidapi-hidraw.so*
   "${LIBS_DIR}"/libwinevbs.so*
   "${LIBS_DIR}"/libbgfx.so*
   "${LIBS_DIR}"/libopenxr_loader.so*
)
if ((${#RUNTIME_LIBS[@]} == 0)); then
   echo "Attention: aucune lib embarquée trouvée à côté du binaire."
   echo "Le lancement dépendra des libs système / LD_LIBRARY_PATH."
else
   for lib in "${RUNTIME_LIBS[@]}"; do
      sudo cp -a "${lib}" "${LIB_DIR}/"
   done
fi
shopt -u nullglob

echo "Copie assets / scripts / plugins / docs / music / tables..."
sudo mkdir -p "${LIB_DIR}/assets" "${LIB_DIR}/scripts"
sudo cp -a "${ASSETS_SRC}/." "${LIB_DIR}/assets/"
# Logo of the help window: it comes from the repository assets, not the engine's
if [[ -f "${SCRIPT_DIR}/assets/img/logo/vpinball-linux-logo.png" ]]; then
   sudo install -Dm644 "${SCRIPT_DIR}/assets/img/logo/vpinball-linux-logo.png" \
      "${LIB_DIR}/assets/img/logo/vpinball-linux-logo.png"
fi
if compgen -G "${SCRIPTS_SRC}/*.vbs" >/dev/null; then
   sudo cp -a "${SCRIPTS_SRC}/"*.vbs "${LIB_DIR}/scripts/"
else
   sudo cp -a "${SCRIPTS_SRC}/." "${LIB_DIR}/scripts/"
fi
PLUGINS_BUNDLE_SRC="${SCRIPT_DIR}/plugins"
[[ -d "${PLUGINS_BUNDLE_SRC}" ]] || PLUGINS_BUNDLE_SRC="${PLUGINS_SRC}"
if [[ -d "${PLUGINS_BUNDLE_SRC}" ]]; then
   sudo bash "${SCRIPT_DIR}/scripts/bundle-plugins.sh" "${LIB_DIR}/plugins" "${PLUGINS_BUNDLE_SRC}"
fi
# Sample plugins that are no longer part of the project: drop them from an older install
for stale in helloscript helloworld; do
   if [[ -d "${LIB_DIR}/plugins/${stale}" ]]; then
      sudo rm -rf "${LIB_DIR}/plugins/${stale}"
      echo "Retiré (plugin obsolète): ${LIB_DIR}/plugins/${stale}"
   fi
done
DOCS_BUNDLE_SRC="${SCRIPT_DIR}/docs"
[[ -d "${DOCS_BUNDLE_SRC}" ]] || DOCS_BUNDLE_SRC="${DOCS_SRC}"
if [[ -d "${DOCS_BUNDLE_SRC}" ]]; then
   sudo mkdir -p "${LIB_DIR}/docs"
   sudo cp -a "${DOCS_BUNDLE_SRC}/." "${LIB_DIR}/docs/"
fi
if [[ -f "${SCRIPT_DIR}/scripts/vpinball-help.txt" ]]; then
   sudo install -Dm644 "${SCRIPT_DIR}/scripts/vpinball-help.txt" "${LIB_DIR}/docs/vpinball-help.txt"
fi
if [[ -d "${SCRIPT_DIR}/music" ]]; then
   sudo mkdir -p "${LIB_DIR}/music"
   sudo cp -a "${SCRIPT_DIR}/music/." "${LIB_DIR}/music/"
fi
if [[ -d "${SCRIPT_DIR}/tables" ]]; then
   sudo mkdir -p "${LIB_DIR}/tables"
   if command -v rsync >/dev/null 2>&1; then
      sudo rsync -a --exclude 'cache/' --exclude '*/cache/' "${SCRIPT_DIR}/tables/" "${LIB_DIR}/tables/"
   else
      sudo cp -a "${SCRIPT_DIR}/tables/." "${LIB_DIR}/tables/"
      sudo rm -rf "${LIB_DIR}/tables/cache" "${LIB_DIR}/tables/"*/cache 2>/dev/null || true
   fi
elif [[ -d "${BINARY_DIR}/tables" ]]; then
   sudo mkdir -p "${LIB_DIR}/tables"
   sudo cp -a "${BINARY_DIR}/tables/." "${LIB_DIR}/tables/"
fi

echo "Raccourcis menu..."
mkdir -p "${DESKTOP_DIR}" \
   "${ICON_BASE}/scalable/apps" \
   "${ICON_BASE}/256x256/apps"

if [[ -f "${SCRIPT_DIR}/apps/linux/vpinball.desktop" ]]; then
   cp "${SCRIPT_DIR}/apps/linux/vpinball.desktop" "${DESKTOP_DIR}/vpinball.desktop"
   cp "${SCRIPT_DIR}/apps/linux/vpinball-editor.desktop" "${DESKTOP_DIR}/vpinball-editor.desktop"
else
   cp "${SCRIPT_DIR}/vpinball-play.desktop" "${DESKTOP_DIR}/vpinball.desktop"
   cp "${SCRIPT_DIR}/vpinball-editor.desktop" "${DESKTOP_DIR}/vpinball-editor.desktop"
fi

if [[ -f "${SCRIPT_DIR}/apps/linux/vpinball.svg" ]]; then
   cp "${SCRIPT_DIR}/apps/linux/vpinball.svg" "${ICON_BASE}/scalable/apps/vpinball.svg"
fi
if [[ -f "${SCRIPT_DIR}/apps/linux/vpinball-256.png" ]]; then
   cp "${SCRIPT_DIR}/apps/linux/vpinball-256.png" "${ICON_BASE}/256x256/apps/vpinball.png"
elif [[ -f "${ASSETS_SRC}/vpinball.png" ]]; then
   cp "${ASSETS_SRC}/vpinball.png" "${ICON_BASE}/256x256/apps/vpinball.png"
fi

if command -v update-desktop-database >/dev/null 2>&1; then
   update-desktop-database "${DESKTOP_DIR}" 2>/dev/null || true
fi
if command -v gtk-update-icon-cache >/dev/null 2>&1; then
   gtk-update-icon-cache -f -t "${ICON_BASE}" 2>/dev/null || true
fi

echo
echo "Installation terminée."
echo "  Commande : vpinball"
echo "  Éditeur  : vpinball -LiveEdit"
echo "  Jouer    : vpinball-play   (sélecteur de table)"
echo "  Jouer    : vpinball -Play /chemin/table.vpx"
echo "  Fichiers : ${LIB_DIR}"
