#!/usr/bin/env bash
# One-shot: stage portable tree + build redistributable .deb
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "${ROOT}"

./scripts/stage-linux-portable.sh
./scripts/build-deb-from-portable.sh

DEB="$(ls -1t "${ROOT}"/dist/vpinball_*_*.deb | head -1)"
echo
echo "Paquet prêt à distribuer:"
echo "  ${DEB}"
echo
echo "Installation sur Debian / Ubuntu / Mint / etc.:"
echo "  sudo dpkg -i \"${DEB}\""
echo "  sudo apt-get install -f"
echo
echo "Désinstallation:"
echo "  sudo apt remove vpinball"
