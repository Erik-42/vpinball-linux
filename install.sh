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
      "${SCRIPT_DIR}/VPinballX_BGFX"
      "${SCRIPT_DIR}/VPinballX_GL"
      "${SCRIPT_DIR}/build/VPinballX_BGFX"
      "${SCRIPT_DIR}/build/VPinballX_GL"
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
SCRIPTS_SRC="${BINARY_DIR}/scripts"
DOCS_SRC="${BINARY_DIR}/docs"
[[ -d "${ASSETS_SRC}" ]] || ASSETS_SRC="${SCRIPT_DIR}/src/assets"
[[ -d "${ASSETS_SRC}" ]] || ASSETS_SRC="${SCRIPT_DIR}/assets"
[[ -d "${SCRIPTS_SRC}" ]] || SCRIPTS_SRC="${SCRIPT_DIR}/src/scripts"
[[ -d "${SCRIPTS_SRC}" ]] || SCRIPTS_SRC="${SCRIPT_DIR}/scripts"
[[ -d "${DOCS_SRC}" ]] || DOCS_SRC="${SCRIPT_DIR}/docs"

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

# Bundled runtime libs (same directory as binary for $ORIGIN)
shopt -s nullglob
RUNTIME_LIBS=(
   "${BINARY_DIR}"/libSDL3.so*
   "${BINARY_DIR}"/libSDL3_ttf.so*
   "${BINARY_DIR}"/libfreeimage.so*
   "${BINARY_DIR}"/libhidapi-hidraw.so*
   "${BINARY_DIR}"/libwinevbs.so*
   "${BINARY_DIR}"/libbgfx.so*
   "${BINARY_DIR}"/libopenxr_loader.so*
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

echo "Copie assets / scripts / docs..."
sudo mkdir -p "${LIB_DIR}/assets" "${LIB_DIR}/scripts"
sudo cp -a "${ASSETS_SRC}/." "${LIB_DIR}/assets/"
sudo cp -a "${SCRIPTS_SRC}/." "${LIB_DIR}/scripts/"
if [[ -d "${DOCS_SRC}" ]]; then
   sudo mkdir -p "${LIB_DIR}/docs"
   sudo cp -a "${DOCS_SRC}/." "${LIB_DIR}/docs/"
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
