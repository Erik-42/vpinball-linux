#!/usr/bin/env bash
# Wire local Windows data packs to Linux plugin paths (no Wine required for VPM/PUP).
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
PINMAME_HOME="${HOME}/.pinmame"
VPM_ROMS="${ROOT}/plugins/VPinMAME/roms"
PUP_VIDEOS="${ROOT}/plugins/PinUPSystem/PUPVideos"
BRIDGE_DIR="${HOME}/.config/vpinball"
PUP_ROOT="${BRIDGE_DIR}/pup"

mkdir -p "${PINMAME_HOME}" "${BRIDGE_DIR}"

if [[ -d "${VPM_ROMS}" ]]; then
   mkdir -p "${PINMAME_HOME}/roms" "${PINMAME_HOME}/nvram" "${PINMAME_HOME}/cfg" "${PINMAME_HOME}/ini"
   # Prefer symlink of the whole roms tree when empty or already a link
   if [[ -L "${PINMAME_HOME}/roms" ]]; then
      ln -sfn "${VPM_ROMS}" "${PINMAME_HOME}/roms"
   elif [[ -z "$(ls -A "${PINMAME_HOME}/roms" 2>/dev/null || true)" ]]; then
      rmdir "${PINMAME_HOME}/roms" 2>/dev/null || true
      ln -sfn "${VPM_ROMS}" "${PINMAME_HOME}/roms"
   else
      echo "Note: ${PINMAME_HOME}/roms existe déjà — laisse intact."
      echo "      ROMs Windows disponibles dans: ${VPM_ROMS}"
   fi
   echo "OK PinMAME: ${PINMAME_HOME} (roms → ${VPM_ROMS})"
else
   echo "Skip PinMAME: ${VPM_ROMS} introuvable"
fi

if [[ -d "${PUP_VIDEOS}" ]]; then
   mkdir -p "${PUP_ROOT}"
   ln -sfn "${PUP_VIDEOS}" "${PUP_ROOT}/pupvideos"
   echo "OK PUP: ${PUP_ROOT}/pupvideos → ${PUP_VIDEOS}"
   echo "Astuce: dans les réglages plugin PUP, définir le chemin global sur:"
   echo "  ${PUP_ROOT}"
else
   echo "Skip PUP: ${PUP_VIDEOS} introuvable"
fi

echo
echo "Équivalents Linux (déjà dans plugins/):"
echo "  VPinMAME  → pinmame (plugin-pinmame.so)"
echo "  PinUP     → pup (plugin-pup.so)"
echo "  XDMD      → alphadmd / flexdmd / dmdutil"
echo
echo "Doc: docs/LINUX_WINDOWS_BRIDGES.md"
