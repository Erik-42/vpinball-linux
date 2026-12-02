#!/usr/bin/env bash
# Install system packages required to rebuild Visual Pinball X on Ubuntu/Debian.
# Needs your sudo password.

set -euo pipefail

echo "Mise à jour apt (les dépôts tiers cassés sont ignorés)..."
sudo apt-get update || true

sudo DEBIAN_FRONTEND=noninteractive apt-get install -y \
  git build-essential pkg-config autoconf automake libtool \
  cmake nasm bison curl python3 \
  zlib1g-dev libdrm-dev libgbm-dev libglu1-mesa-dev libegl-dev libgl1-mesa-dev \
  libwayland-dev libwayland-egl-backend-dev libudev-dev \
  libx11-dev libxext-dev libxcursor-dev libxi-dev libxss-dev libxtst-dev \
  libxfixes-dev libxrender-dev \
  libxkbcommon-dev libxrandr-dev libxinerama-dev \
  libasound2-dev libpulse-dev libpipewire-0.3-dev \
  debhelper desktop-file-utils

# Verify the packages that broke external.sh / SDL3 previously
MISSING=0
for p in libxss-dev libasound2-dev cmake nasm; do
  if ! dpkg -s "$p" >/dev/null 2>&1; then
    echo "MANQUANT: $p"
    MISSING=1
  fi
done
if [[ "${MISSING}" -ne 0 ]]; then
  echo "Certaines dépendances manquent encore. Corrige apt puis relance ce script."
  exit 1
fi

echo
echo "Deps OK. Next:"
echo "  platforms/linux-x64/external.sh"
echo "  export PATH=\"\$PWD/tools:\$PATH\"   # si besoin"
echo "  cmake -DCMAKE_BUILD_TYPE=Release -B build"
echo "  cmake --build build --target vpinball -j\$(nproc)"
