#!/usr/bin/env bash
# One-shot: stage portable tree + build AppImage
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "${ROOT}"

./scripts/stage-linux-portable.sh
./scripts/build-appimage.sh

IMG="$(ls -1t "${ROOT}"/dist/VPinballX-*.AppImage | head -1)"
echo
echo "AppImage prêt à distribuer:"
echo "  ${IMG}"
