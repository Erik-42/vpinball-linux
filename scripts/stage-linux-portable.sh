#!/usr/bin/env bash
# Build a portable Linux directory: binary + libs + assets + scripts + docs.
# Does not package plugins (intentionally deferred).

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
OUT_DIR="${1:-${ROOT}/dist/vpinball-linux}"

find_binary() {
   local candidates=(
      "${ROOT}/VPinballX_BGFX"
      "${ROOT}/VPinballX_GL"
      "${ROOT}/build/VPinballX_BGFX"
      "${ROOT}/build/VPinballX_GL"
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
SCRIPTS_SRC="${BINARY_DIR}/scripts"
DOCS_SRC="${BINARY_DIR}/docs"
[[ -d "${ASSETS_SRC}" ]] || ASSETS_SRC="${ROOT}/src/assets"
[[ -d "${SCRIPTS_SRC}" ]] || SCRIPTS_SRC="${ROOT}/src/scripts"
[[ -d "${DOCS_SRC}" ]] || DOCS_SRC="${ROOT}/docs"

echo "Staging portable Linux build -> ${OUT_DIR}"
rm -rf "${OUT_DIR}"
mkdir -p "${OUT_DIR}"

install -Dm755 "${BINARY_SRC}" "${OUT_DIR}/${BINARY_NAME}"
ln -sfn "${BINARY_NAME}" "${OUT_DIR}/vpinball"

shopt -s nullglob
for lib in \
   "${BINARY_DIR}"/libSDL3.so* \
   "${BINARY_DIR}"/libSDL3_ttf.so* \
   "${BINARY_DIR}"/libfreeimage.so* \
   "${BINARY_DIR}"/libhidapi-hidraw.so* \
   "${BINARY_DIR}"/libwinevbs.so* \
   "${BINARY_DIR}"/libbgfx.so* \
   "${BINARY_DIR}"/libopenxr_loader.so*
do
   cp -a "${lib}" "${OUT_DIR}/"
done
shopt -u nullglob

mkdir -p "${OUT_DIR}/assets" "${OUT_DIR}/scripts" "${OUT_DIR}/docs"
cp -a "${ASSETS_SRC}/." "${OUT_DIR}/assets/"
cp -a "${SCRIPTS_SRC}/." "${OUT_DIR}/scripts/"
cp -a "${DOCS_SRC}/." "${OUT_DIR}/docs/"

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
Visual Pinball X - portable Linux package (base app)

Run in place:
  ./vpinball
  ./vpinball -LiveEdit
  ./vpinball -Play /path/to/table.vpx

Install system-wide:
  sudo ./install.sh

Plugins are not included in this base package.
EOF

echo "OK: ${OUT_DIR}"
echo "Binary: ${BINARY_NAME}"
ls -la "${OUT_DIR}" | head -30
