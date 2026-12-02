#!/usr/bin/env bash
# One-shot: stage portable tree + build Play and Editor AppImages
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "${ROOT}"

./scripts/stage-linux-portable.sh
VARIANT=play ./scripts/build-appimage.sh
VARIANT=editor ./scripts/build-appimage.sh

echo
echo "AppImages prêts à distribuer:"
ls -1t "${ROOT}"/dist/VPinballX-*.AppImage | head -5
