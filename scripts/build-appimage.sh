#!/usr/bin/env bash
# Build a redistributable AppImage from the portable Linux stage.
# Usage:
#   ./scripts/stage-linux-portable.sh
#   ./scripts/build-appimage.sh              # play (default)
#   VARIANT=editor ./scripts/build-appimage.sh

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
PORTABLE_DIR="${PORTABLE_DIR:-${ROOT}/dist/vpinball-linux}"
OUT_DIR="${OUT_DIR:-${ROOT}/dist}"
VERSION="${VERSION:-10.8.1-14}"
VARIANT="${VARIANT:-play}"
ARCH="$(uname -m)"
case "${ARCH}" in
   x86_64|amd64) ARCH=x86_64 ;;
   aarch64|arm64) ARCH=aarch64 ;;
esac

case "${VARIANT}" in
   play|editor) ;;
   *)
      echo "VARIANT invalide: ${VARIANT} (play|editor)"
      exit 1
      ;;
esac

if [[ "${VARIANT}" == "editor" ]]; then
   APP_NAME="VPinballX-Editor"
   DESKTOP_NAME="Visual Pinball X Editor"
   DESKTOP_COMMENT="Éditeur de tables Visual Pinball"
else
   APP_NAME="VPinballX"
   DESKTOP_NAME="Visual Pinball X"
   DESKTOP_COMMENT="Jouer une table Visual Pinball"
fi

APPDIR="${OUT_DIR}/${APP_NAME}.AppDir"
APPIMAGE_PATH="${OUT_DIR}/${APP_NAME}-${VERSION}-${ARCH}.AppImage"
TOOLS_DIR="${ROOT}/tools"
APPIMAGETOOL="${TOOLS_DIR}/appimagetool-${ARCH}.AppImage"

if [[ ! -x "${PORTABLE_DIR}/VPinballX_BGFX" && ! -x "${PORTABLE_DIR}/VPinballX_GL" ]]; then
   echo "Erreur: stage portable introuvable (${PORTABLE_DIR})"
   echo "Lance d'abord: ./scripts/stage-linux-portable.sh"
   exit 1
fi

BINARY_NAME="VPinballX_BGFX"
[[ -x "${PORTABLE_DIR}/VPinballX_BGFX" ]] || BINARY_NAME="VPinballX_GL"

mkdir -p "${TOOLS_DIR}"
if [[ ! -x "${APPIMAGETOOL}" ]]; then
   echo "Téléchargement appimagetool..."
   curl -fsSL \
      "https://github.com/AppImage/appimagetool/releases/download/continuous/appimagetool-${ARCH}.AppImage" \
      -o "${APPIMAGETOOL}"
   chmod +x "${APPIMAGETOOL}"
fi

echo "Préparation AppDir (${VARIANT}) -> ${APPDIR}"
rm -rf "${APPDIR}"
mkdir -p \
   "${APPDIR}/usr/bin" \
   "${APPDIR}/usr/lib/vpinball" \
   "${APPDIR}/usr/share/applications" \
   "${APPDIR}/usr/share/icons/hicolor/256x256/apps" \
   "${APPDIR}/usr/share/icons/hicolor/scalable/apps"

cp -a "${PORTABLE_DIR}/${BINARY_NAME}" "${APPDIR}/usr/lib/vpinball/"
ln -sfn "${BINARY_NAME}" "${APPDIR}/usr/lib/vpinball/vpinball"

shopt -s nullglob
for lib in \
   "${PORTABLE_DIR}"/libSDL3.so* \
   "${PORTABLE_DIR}"/libSDL3_ttf.so* \
   "${PORTABLE_DIR}"/libfreeimage.so* \
   "${PORTABLE_DIR}"/libhidapi-hidraw.so* \
   "${PORTABLE_DIR}"/libwinevbs.so* \
   "${PORTABLE_DIR}"/libbgfx.so* \
   "${PORTABLE_DIR}"/libopenxr_loader.so*
do
   cp -a "${lib}" "${APPDIR}/usr/lib/vpinball/"
done
shopt -u nullglob

cp -a "${PORTABLE_DIR}/assets" "${APPDIR}/usr/lib/vpinball/"
cp -a "${PORTABLE_DIR}/scripts" "${APPDIR}/usr/lib/vpinball/"
if [[ -d "${PORTABLE_DIR}/docs" ]]; then
   cp -a "${PORTABLE_DIR}/docs" "${APPDIR}/usr/lib/vpinball/"
fi
if [[ -d "${PORTABLE_DIR}/tables" ]]; then
   cp -a "${PORTABLE_DIR}/tables" "${APPDIR}/usr/lib/vpinball/"
fi
if [[ -d "${PORTABLE_DIR}/plugins" ]]; then
   cp -a "${PORTABLE_DIR}/plugins" "${APPDIR}/usr/lib/vpinball/"
elif [[ -d "${ROOT}/plugins" ]]; then
   bash "${ROOT}/scripts/bundle-plugins.sh" "${APPDIR}/usr/lib/vpinball/plugins" "${ROOT}/plugins"
fi
if [[ -d "${PORTABLE_DIR}/music" ]]; then
   cp -a "${PORTABLE_DIR}/music" "${APPDIR}/usr/lib/vpinball/"
elif [[ -d "${ROOT}/music" ]]; then
   mkdir -p "${APPDIR}/usr/lib/vpinball/music"
   rsync -a --exclude '.git' "${ROOT}/music/" "${APPDIR}/usr/lib/vpinball/music/"
fi
install -Dm644 "${ROOT}/scripts/vpinball-help.txt" "${APPDIR}/usr/lib/vpinball/docs/vpinball-help.txt"
install -Dm755 "${ROOT}/scripts/vpinball-play.sh" "${APPDIR}/usr/bin/vpinball-play"
install -Dm755 "${ROOT}/scripts/vpinball-picker.py" "${APPDIR}/usr/bin/vpinball-picker.py"
install -Dm755 "${ROOT}/scripts/vpinball-help.py" "${APPDIR}/usr/bin/vpinball-help.py"

cat > "${APPDIR}/usr/bin/vpinball" <<'EOF'
#!/bin/sh
HERE="$(dirname "$(readlink -f "$0")")"
exec "$HERE/../lib/vpinball/vpinball" "$@"
EOF
chmod 0755 "${APPDIR}/usr/bin/vpinball"

if [[ "${VARIANT}" == "editor" ]]; then
   cat > "${APPDIR}/AppRun" <<'EOF'
#!/bin/sh
HERE="$(dirname "$(readlink -f "$0")")"
export PATH="$HERE/usr/bin:${PATH:-}"
export LD_LIBRARY_PATH="$HERE/usr/lib/vpinball${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"

# Editor AppImage: default to live editor
if [ "$#" -eq 0 ]; then
  exec "$HERE/usr/lib/vpinball/vpinball" -LiveEdit
fi

case "$1" in
  -Play|-LiveEdit|-v|-h|-help|-?|--help)
    exec "$HERE/usr/lib/vpinball/vpinball" "$@"
    ;;
  *.vpx|*.vpz|*.VPX|*.VPZ)
    exec "$HERE/usr/lib/vpinball/vpinball" -LiveEdit "$@"
    ;;
  *)
    exec "$HERE/usr/lib/vpinball/vpinball" -LiveEdit "$@"
    ;;
esac
EOF
else
   cat > "${APPDIR}/AppRun" <<'EOF'
#!/bin/sh
HERE="$(dirname "$(readlink -f "$0")")"
export PATH="$HERE/usr/bin:${PATH:-}"
export LD_LIBRARY_PATH="$HERE/usr/lib/vpinball${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"

# Play AppImage: no args -> table picker
if [ "$#" -eq 0 ]; then
  exec "$HERE/usr/bin/vpinball-play"
fi

case "$1" in
  -Play|-LiveEdit|-v|-h|-help|-?|--help)
    exec "$HERE/usr/lib/vpinball/vpinball" "$@"
    ;;
  *.vpx|*.vpz|*.VPX|*.VPZ)
    exec "$HERE/usr/lib/vpinball/vpinball" -Play "$@"
    ;;
  *)
    exec "$HERE/usr/lib/vpinball/vpinball" "$@"
    ;;
esac
EOF
fi
chmod 0755 "${APPDIR}/AppRun"

# Desktop entry at AppDir root (required by appimagetool)
# Filename must match Icon name for some tools; keep vpinball.desktop / unique name
DESKTOP_FILE="${APPDIR}/vpinball.desktop"
if [[ "${VARIANT}" == "editor" ]]; then
   DESKTOP_FILE="${APPDIR}/vpinball-editor.desktop"
fi

cat > "${DESKTOP_FILE}" <<EOF
[Desktop Entry]
Type=Application
Name=${DESKTOP_NAME}
Comment=${DESKTOP_COMMENT}
Exec=AppRun %F
Icon=vpinball
Categories=Game;ArcadeGame;
Terminal=false
StartupNotify=true
MimeType=application/x-vpinball-table;
EOF

# appimagetool looks for *.desktop in AppDir root; if editor, also symlink generic name
if [[ "${VARIANT}" == "editor" ]]; then
   ln -sfn vpinball-editor.desktop "${APPDIR}/vpinball.desktop"
fi

cp "${ROOT}/apps/linux/vpinball.desktop" "${APPDIR}/usr/share/applications/vpinball.desktop"
cp "${ROOT}/apps/linux/vpinball-editor.desktop" "${APPDIR}/usr/share/applications/vpinball-editor.desktop"

if [[ -f "${ROOT}/apps/linux/vpinball-256.png" ]]; then
   cp "${ROOT}/apps/linux/vpinball-256.png" "${APPDIR}/vpinball.png"
   cp "${ROOT}/apps/linux/vpinball-256.png" "${APPDIR}/usr/share/icons/hicolor/256x256/apps/vpinball.png"
elif [[ -f "${PORTABLE_DIR}/assets/vpinball.png" ]]; then
   cp "${PORTABLE_DIR}/assets/vpinball.png" "${APPDIR}/vpinball.png"
fi
if [[ -f "${ROOT}/apps/linux/vpinball.svg" ]]; then
   cp "${ROOT}/apps/linux/vpinball.svg" "${APPDIR}/usr/share/icons/hicolor/scalable/apps/vpinball.svg"
fi

echo "Construction AppImage -> ${APPIMAGE_PATH}"
rm -f "${APPIMAGE_PATH}"

export ARCH="${ARCH}"
if "${APPIMAGETOOL}" --appimage-extract-and-run "${APPDIR}" "${APPIMAGE_PATH}" 2>/dev/null; then
   :
elif "${APPIMAGETOOL}" "${APPDIR}" "${APPIMAGE_PATH}"; then
   :
else
   echo "Échec appimagetool. Essaie: sudo apt install libfuse2t64 || libfuse2"
   exit 1
fi

chmod +x "${APPIMAGE_PATH}"
echo
echo "OK: ${APPIMAGE_PATH}"
ls -lh "${APPIMAGE_PATH}"
echo
echo "Lancer:"
echo "  \"${APPIMAGE_PATH}\""
