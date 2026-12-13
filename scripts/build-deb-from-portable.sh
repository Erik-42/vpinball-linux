#!/usr/bin/env bash
# Build a base .deb from a portable Linux stage (no full source rebuild required).
# Usage:
#   ./scripts/stage-linux-portable.sh
#   ./scripts/build-deb-from-portable.sh
# Optional:
#   PORTABLE_DIR=dist/vpinball-linux VERSION=10.8.1-14 ./scripts/build-deb-from-portable.sh

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
PORTABLE_DIR="${PORTABLE_DIR:-${ROOT}/dist/vpinball-linux}"
OUT_DIR="${OUT_DIR:-${ROOT}/dist}"
VERSION="${VERSION:-10.8.1-14}"
ARCH="$(dpkg --print-architecture 2>/dev/null || echo amd64)"
PKG_NAME="vpinball_${VERSION}_${ARCH}"
STAGE="${OUT_DIR}/${PKG_NAME}"

if [[ ! -x "${PORTABLE_DIR}/VPinballX_BGFX" && ! -x "${PORTABLE_DIR}/VPinballX_GL" ]]; then
   echo "Erreur: portable stage introuvable dans ${PORTABLE_DIR}"
   echo "Lance d'abord: ./scripts/stage-linux-portable.sh"
   exit 1
fi

BINARY_NAME="VPinballX_BGFX"
[[ -x "${PORTABLE_DIR}/VPinballX_BGFX" ]] || BINARY_NAME="VPinballX_GL"

rm -rf "${STAGE}"
mkdir -p \
   "${STAGE}/DEBIAN" \
   "${STAGE}/usr/lib/vpinball" \
   "${STAGE}/usr/bin" \
   "${STAGE}/usr/share/applications" \
   "${STAGE}/usr/share/icons/hicolor/scalable/apps" \
   "${STAGE}/usr/share/icons/hicolor/256x256/apps" \
   "${STAGE}/usr/share/doc/vpinball"

echo "Packaging ${PKG_NAME} from ${PORTABLE_DIR}"

# Runtime payload (must stay co-located)
cp -a "${PORTABLE_DIR}/${BINARY_NAME}" "${STAGE}/usr/lib/vpinball/"
ln -sfn "${BINARY_NAME}" "${STAGE}/usr/lib/vpinball/vpinball"
ln -sfn "../lib/vpinball/vpinball" "${STAGE}/usr/bin/vpinball"
install -Dm755 "${ROOT}/scripts/vpinball-play.sh" "${STAGE}/usr/bin/vpinball-play"
install -Dm755 "${ROOT}/scripts/vpinball-picker.py" "${STAGE}/usr/bin/vpinball-picker.py"
install -Dm755 "${ROOT}/scripts/vpinball-help.py" "${STAGE}/usr/bin/vpinball-help.py"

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
   cp -a "${lib}" "${STAGE}/usr/lib/vpinball/"
done
shopt -u nullglob

cp -a "${PORTABLE_DIR}/assets" "${STAGE}/usr/lib/vpinball/"
cp -a "${PORTABLE_DIR}/scripts" "${STAGE}/usr/lib/vpinball/"
if [[ -d "${PORTABLE_DIR}/docs" ]]; then
   cp -a "${PORTABLE_DIR}/docs" "${STAGE}/usr/lib/vpinball/"
fi
if [[ -d "${PORTABLE_DIR}/tables" ]]; then
   cp -a "${PORTABLE_DIR}/tables" "${STAGE}/usr/lib/vpinball/"
fi
if [[ -d "${PORTABLE_DIR}/plugins" ]]; then
   cp -a "${PORTABLE_DIR}/plugins" "${STAGE}/usr/lib/vpinball/"
elif [[ -d "${ROOT}/plugins" ]]; then
   bash "${ROOT}/scripts/bundle-plugins.sh" "${STAGE}/usr/lib/vpinball/plugins" "${ROOT}/plugins"
fi
if [[ -d "${PORTABLE_DIR}/music" ]]; then
   cp -a "${PORTABLE_DIR}/music" "${STAGE}/usr/lib/vpinball/"
elif [[ -d "${ROOT}/music" ]]; then
   cp -a "${ROOT}/music" "${STAGE}/usr/lib/vpinball/"
fi
install -Dm644 "${ROOT}/scripts/vpinball-help.txt" "${STAGE}/usr/share/doc/vpinball/vpinball-help.txt"
install -Dm644 "${ROOT}/scripts/vpinball-help.txt" "${STAGE}/usr/lib/vpinball/docs/vpinball-help.txt"

# Desktop / icons
if [[ -f "${ROOT}/apps/linux/vpinball.desktop" ]]; then
   cp "${ROOT}/apps/linux/vpinball.desktop" "${STAGE}/usr/share/applications/"
   cp "${ROOT}/apps/linux/vpinball-editor.desktop" "${STAGE}/usr/share/applications/"
fi
if [[ -f "${ROOT}/apps/linux/vpinball.svg" ]]; then
   cp "${ROOT}/apps/linux/vpinball.svg" "${STAGE}/usr/share/icons/hicolor/scalable/apps/vpinball.svg"
fi
if [[ -f "${ROOT}/apps/linux/vpinball-256.png" ]]; then
   cp "${ROOT}/apps/linux/vpinball-256.png" "${STAGE}/usr/share/icons/hicolor/256x256/apps/vpinball.png"
fi

cp "${ROOT}/LICENSE" "${STAGE}/usr/share/doc/vpinball/copyright"
cp "${ROOT}/docs/LINUX_INSTALL.md" "${STAGE}/usr/share/doc/vpinball/" 2>/dev/null || true
gzip -9 -c "${ROOT}/debian/changelog" > "${STAGE}/usr/share/doc/vpinball/changelog.Debian.gz"

INSTALLED_SIZE="$(du -sk "${STAGE}/usr" | awk '{print $1}')"

cat > "${STAGE}/DEBIAN/control" <<EOF
Package: vpinball
Version: ${VERSION}
Section: games
Priority: optional
Architecture: ${ARCH}
Maintainer: Erik <erik@users.noreply.github.com>
Installed-Size: ${INSTALLED_SIZE}
Depends: libgl1, libegl1, libx11-6, libxext6, libxrandr2, libxinerama1, libxcursor1, libxi6, libxkbcommon0, libudev1, libdrm2, libgbm1, libwayland-client0
Recommends: mesa-vulkan-drivers, zenity | kdialog | yad
Homepage: https://github.com/Erik-42/vpinball-linux
Description: Visual Pinball X - pinball simulator
 Visual Pinball X for Linux (BGFX) with bundled runtime libraries,
 assets, VBS scripts, plugins (PinMAME, B2S, FlexDMD, DOF, PUP, …),
 shared music/ and docs/ under /usr/lib/vpinball.
EOF

cat > "${STAGE}/DEBIAN/postinst" <<'EOF'
#!/bin/sh
set -e
if command -v update-desktop-database >/dev/null 2>&1; then
  update-desktop-database -q || true
fi
if [ -d /usr/share/icons/hicolor ] && command -v gtk-update-icon-cache >/dev/null 2>&1; then
  gtk-update-icon-cache -q -t /usr/share/icons/hicolor || true
fi
echo "vpinball installed. Try: vpinball -v"
EOF
chmod 0755 "${STAGE}/DEBIAN/postinst"

cat > "${STAGE}/DEBIAN/postrm" <<'EOF'
#!/bin/sh
set -e
if command -v update-desktop-database >/dev/null 2>&1; then
  update-desktop-database -q || true
fi
if [ -d /usr/share/icons/hicolor ] && command -v gtk-update-icon-cache >/dev/null 2>&1; then
  gtk-update-icon-cache -q -t /usr/share/icons/hicolor || true
fi
EOF
chmod 0755 "${STAGE}/DEBIAN/postrm"

# Basic permissions
find "${STAGE}/usr" -type d -exec chmod 0755 {} +
find "${STAGE}/usr" -type f -exec chmod 0644 {} +
chmod 0755 "${STAGE}/usr/lib/vpinball/${BINARY_NAME}"
chmod 0755 "${STAGE}/usr/bin/vpinball-play"
find "${STAGE}/usr/lib/vpinball" -maxdepth 1 -type f -name 'lib*.so*' -exec chmod 0755 {} +

DEB_PATH="${OUT_DIR}/${PKG_NAME}.deb"
dpkg-deb --root-owner-group --build "${STAGE}" "${DEB_PATH}"

echo
echo "OK: ${DEB_PATH}"
dpkg-deb -I "${DEB_PATH}" | sed -n '1,40p'
echo
echo "Install with:"
echo "  sudo dpkg -i ${DEB_PATH}"
echo "  sudo apt-get install -f"
