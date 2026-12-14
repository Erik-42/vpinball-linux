#!/usr/bin/env bash
# Build a portable Linux directory: binary + libs + assets + scripts + plugins + docs.

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OUT_DIR="${1:-${ROOT}/dist/vpinball-linux}"

find_binary() {
   local candidates=(
      "${ROOT}/build/VPinballX_BGFX"
      "${ROOT}/build/VPinballX_GL"
      "${ROOT}/VPinballX_BGFX"
      "${ROOT}/VPinballX_GL"
      "${ROOT}/obj-x86_64-linux-gnu/VPinballX_BGFX"
      "${ROOT}/obj-x86_64-linux-gnu/VPinballX_GL"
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

BINARY_SRC="$(find_binary)" || {
   echo "Erreur: binaire introuvable. Compilez d'abord."
   exit 1
}

BINARY_NAME="$(basename "${BINARY_SRC}")"
BINARY_DIR="$(cd "$(dirname "${BINARY_SRC}")" && pwd)"

ASSETS_SRC="${BINARY_DIR}/assets"
# Prefer project docs/scripts (complete tree) over whatever sits next to a stale binary.
DOCS_SRC="${ROOT}/docs"
[[ -d "${DOCS_SRC}" ]] || DOCS_SRC="${BINARY_DIR}/docs"
# Prefer clean VBS tree (src/scripts). Avoid packaging shell helpers from ROOT/scripts.
if [[ -d "${ROOT}/src/scripts" ]]; then
   SCRIPTS_SRC="${ROOT}/src/scripts"
elif [[ -d "${BINARY_DIR}/scripts" ]]; then
   SCRIPTS_SRC="${BINARY_DIR}/scripts"
else
   SCRIPTS_SRC="${ROOT}/scripts"
fi
[[ -d "${ASSETS_SRC}" ]] || ASSETS_SRC="${ROOT}/src/assets"

# Always prefer the project plugins tree (includes newly added Linux plugins).
PLUGINS_SRC="${ROOT}/plugins"
if [[ ! -d "${PLUGINS_SRC}" ]] || ! compgen -G "${PLUGINS_SRC}/*/plugin-*.so" >/dev/null; then
   PLUGINS_SRC="${BINARY_DIR}/plugins"
fi

MUSIC_SRC="${ROOT}/music"

echo "Staging portable Linux build -> ${OUT_DIR}"
rm -rf "${OUT_DIR}"
mkdir -p "${OUT_DIR}"

install -Dm755 "${BINARY_SRC}" "${OUT_DIR}/${BINARY_NAME}"

# The vendored runtime libraries keep the versioned sonames the binary is linked against
LIBS_DIR="${ROOT}/third-party/runtime-libs/linux-x64"
[[ -d "${LIBS_DIR}" ]] || LIBS_DIR="${BINARY_DIR}"
ln -sfn "${BINARY_NAME}" "${OUT_DIR}/vpinball"

shopt -s nullglob
for lib in \
   "${LIBS_DIR}"/libSDL3.so* \
   "${LIBS_DIR}"/libSDL3_ttf.so* \
   "${LIBS_DIR}"/libfreeimage.so* \
   "${LIBS_DIR}"/libhidapi-hidraw.so* \
   "${LIBS_DIR}"/libwinevbs.so* \
   "${LIBS_DIR}"/libbgfx.so* \
   "${LIBS_DIR}"/libopenxr_loader.so*
do
   cp -a "${lib}" "${OUT_DIR}/"
done
shopt -u nullglob

mkdir -p "${OUT_DIR}/assets" "${OUT_DIR}/scripts" "${OUT_DIR}/docs" "${OUT_DIR}/tables" "${OUT_DIR}/plugins" "${OUT_DIR}/music"
cp -a "${ASSETS_SRC}/." "${OUT_DIR}/assets/"
# Logo of the help window: it comes from the repository assets, not the engine's
if [[ -f "${ROOT}/assets/img/logo/vpinball-linux-logo.png" ]]; then
   install -Dm644 "${ROOT}/assets/img/logo/vpinball-linux-logo.png" \
      "${OUT_DIR}/assets/img/logo/vpinball-linux-logo.png"
fi
# VBS table scripts only (needed by Controller.vbs / VPM tables)
if compgen -G "${SCRIPTS_SRC}/*.vbs" >/dev/null; then
   cp -a "${SCRIPTS_SRC}/"*.vbs "${OUT_DIR}/scripts/"
   # Optional helper scripts shipped next to VBS
   shopt -s nullglob
   for extra in "${SCRIPTS_SRC}/"*.py "${SCRIPTS_SRC}/"*.txt; do
      cp -a "${extra}" "${OUT_DIR}/scripts/"
   done
   shopt -u nullglob
else
   cp -a "${SCRIPTS_SRC}/." "${OUT_DIR}/scripts/"
fi
if [[ -d "${DOCS_SRC}" ]]; then
   if command -v rsync >/dev/null 2>&1; then
      rsync -a \
         --exclude '* (copie *' \
         --exclude '*copie*' \
         "${DOCS_SRC}/" "${OUT_DIR}/docs/"
   else
      cp -a "${DOCS_SRC}/." "${OUT_DIR}/docs/"
   fi
fi
cp "${ROOT}/scripts/vpinball-help.txt" "${OUT_DIR}/docs/vpinball-help.txt"
install -Dm755 "${ROOT}/scripts/vpinball-play.sh" "${OUT_DIR}/vpinball-play"
install -Dm755 "${ROOT}/scripts/vpinball-picker.py" "${OUT_DIR}/vpinball-picker.py"
install -Dm755 "${ROOT}/scripts/vpinball-help.py" "${OUT_DIR}/vpinball-help.py"
# Windows data pack wiring (PinMAME ROMs, PUPVideos) and the PinUP System installer
install -Dm755 "${ROOT}/scripts/setup-linux-bridges.sh" "${OUT_DIR}/setup-linux-bridges.sh"
install -Dm755 "${ROOT}/scripts/install-pinup-system.sh" "${OUT_DIR}/install-pinup-system.sh"

# Plugins next to the binary ($ORIGIN/plugins) — required by SS / VPM tables
# Windows-only trees (PinUPSystem, VPinMAME EXE/DLL, XDMD) are skipped (no plugin-*.so).
bash "${ROOT}/scripts/bundle-plugins.sh" "${OUT_DIR}/plugins" "${PLUGINS_SRC}"

# Global music folder next to the binary (PlayMusic / table scripts look here first)
if [[ -d "${MUSIC_SRC}" ]]; then
   if command -v rsync >/dev/null 2>&1; then
      rsync -a "${MUSIC_SRC}/" "${OUT_DIR}/music/"
   else
      cp -a "${MUSIC_SRC}/." "${OUT_DIR}/music/"
   fi
fi

# Bundle sample/community tables (skip heavy cache dirs)
if [[ -d "${ROOT}/tables" ]]; then
   if command -v rsync >/dev/null 2>&1; then
      rsync -a --exclude 'cache/' --exclude '*/cache/' --exclude 'user/' \
         "${ROOT}/tables/" "${OUT_DIR}/tables/"
   else
      cp -a "${ROOT}/tables/." "${OUT_DIR}/tables/"
   fi
   find "${OUT_DIR}/tables" -type d -name cache -prune -exec rm -rf {} + 2>/dev/null || true
fi

cp "${ROOT}/install.sh" "${OUT_DIR}/install.sh"
chmod +x "${OUT_DIR}/install.sh"
cp "${ROOT}/apps/linux/vpinball.desktop" "${OUT_DIR}/vpinball-play.desktop"
cp "${ROOT}/apps/linux/vpinball-editor.desktop" "${OUT_DIR}/vpinball-editor.desktop"
mkdir -p "${OUT_DIR}/apps/linux"
cp "${ROOT}/apps/linux/vpinball.desktop" "${OUT_DIR}/apps/linux/"
cp "${ROOT}/apps/linux/vpinball-editor.desktop" "${OUT_DIR}/apps/linux/"
cp "${ROOT}/apps/linux/vpinball.svg" "${OUT_DIR}/apps/linux/"
cp "${ROOT}/apps/linux/vpinball-256.png" "${OUT_DIR}/apps/linux/" 2>/dev/null || true

cat > "${OUT_DIR}/README-LINUX.txt" <<'EOF'
Visual Pinball X - portable Linux package

Run in place:
  ./vpinball-play          # aide + choix de table
  ./vpinball -LiveEdit
  ./vpinball -Play tables/Bumper\ \(1977\).vpx

Install system-wide:
  sudo ./install.sh

Bundled:
  ./tables/   sample tables
  ./scripts/  VBS helpers (Controller.vbs, core.vbs, …)
  ./plugins/  PinMAME, B2S, FlexDMD, DOF, AltSound, PUP, Serum, …
  ./music/    shared music for tables using PlayMusic()
  ./docs/     documentation (Linux install, changelog, physics, …)
EOF

echo "OK: ${OUT_DIR}"
echo "Binary: ${BINARY_NAME}"
ls -la "${OUT_DIR}" | head -30
ls "${OUT_DIR}/plugins" | head -30
