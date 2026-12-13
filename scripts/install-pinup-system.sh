#!/usr/bin/env bash
# Install PinUP System (PinUP Player) for VPinball Linux, from the official package published by
# nailbuster — the "PinUP Player/PuP-DMD Drivers Only" page of the PinUP wiki:
#
#   guide : https://www.nailbuster.com/wikipinup/doku.php?id=pinup_player_install
#   archive: https://www.nailbuster.com/updatesv15/PinUPPlayer_v150_2025.zip
#
# The Windows package holds PinUP Player (PinUpPlayer.exe, PUPVideos, its docs) and Windows-only
# drivers for VPinMAME/B2S. On Linux VPinball replaces PinUP Player with its own `pup` plugin, so
# what matters is the PUPVideos tree, which this script installs under plugins/PinUPSystem and
# wires to the plugin (bridge folder + Plugin.PUP settings).
#
# usage: scripts/install-pinup-system.sh [options]
#   (no option)          download the official package and install the PUP data (Linux layout)
#   --full               also install the Windows binaries and VLC (for running it under Wine)
#   --offline <zip>      install from a package already on disk
#   --url <url>          use another package URL (default: the official one)
#   --dest <dir>         install elsewhere (default: <repo>/plugins/PinUPSystem)
#   --no-settings        do not touch VPinballX.ini (wiring only)
#   --check              report what is installed, change nothing
#   -h | --help          this help
set -euo pipefail

PUP_URL="${VPINBALL_PINUP_URL:-https://www.nailbuster.com/updatesv15/PinUPPlayer_v150_2025.zip}"
PUP_WIKI="https://www.nailbuster.com/wikipinup/doku.php?id=pinup_player_install"

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
if [[ -d "${SCRIPT_DIR}/plugins" ]]; then
   ROOT="${SCRIPT_DIR}"
else
   ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
fi
DEST="${ROOT}/plugins/PinUPSystem"
PACKAGE=""
FULL=0
SETTINGS=1
CHECK=0

while [[ $# -gt 0 ]]; do
   case "$1" in
      --full) FULL=1; shift ;;
      --offline)
         [[ $# -ge 2 ]] || { echo "--offline attend un fichier .zip" >&2; exit 2; }
         PACKAGE="$2"; shift 2 ;;
      --url)
         [[ $# -ge 2 ]] || { echo "--url attend une adresse" >&2; exit 2; }
         PUP_URL="$2"; shift 2 ;;
      --dest)
         [[ $# -ge 2 ]] || { echo "--dest attend un dossier" >&2; exit 2; }
         DEST="$2"; shift 2 ;;
      --no-settings) SETTINGS=0; shift ;;
      --check) CHECK=1; shift ;;
      -h | --help)
         sed -n '2,25p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'
         exit 0 ;;
      *) echo "Option inconnue : $1" >&2; exit 2 ;;
   esac
done

PUP_VIDEOS="${DEST}/PUPVideos"
PUP_BRIDGE="${HOME}/.config/vpinball/pup"

pack_count() {
   [[ -d "${PUP_VIDEOS}" ]] || { echo 0; return; }
   find "${PUP_VIDEOS}" -mindepth 1 -maxdepth 1 -type d | wc -l
}

# ------------------------------------------------------------------- --check
if [[ "${CHECK}" == 1 ]]; then
   echo "Package officiel : ${PUP_URL}"
   echo "Dossier          : ${DEST}"
   if [[ -d "${DEST}" ]]; then
      echo "  installé       : oui ($(du -sh "${DEST}" 2>/dev/null | cut -f1))"
   else
      echo "  installé       : non"
   fi
   echo "  packs PUPVideos: $(pack_count) ($(find "${PUP_VIDEOS}" -mindepth 1 -maxdepth 1 -type d -printf '%f\n' 2>/dev/null | head -3 | tr '\n' ' '))"
   echo "Pont plugin      : ${PUP_BRIDGE}/pupvideos → $(readlink "${PUP_BRIDGE}/pupvideos" 2>/dev/null || echo "(lien absent)")"
   ini=$(ls -1d "${HOME}/.local/share/VPinballX"/*/VPinballX.ini 2>/dev/null | head -1 || true)
   if [[ -n "${ini}" ]]; then
      echo "Réglages         : ${ini}"
      sed -n '/^\[Plugin\.PUP\]/,/^\[/p' "${ini}" | grep -E "Enable|PUPFolder" | sed 's/^/  /' || true
   else
      echo "Réglages         : aucun VPinballX.ini (l'éditeur en crée un au premier lancement)"
   fi
   exit 0
fi

# ---------------------------------------------------------------- prerequisites
if ! command -v unzip >/dev/null 2>&1 && ! command -v 7z >/dev/null 2>&1; then
   echo "Il faut 'unzip' (ou '7z') pour extraire le paquet :" >&2
   echo "  sudo apt install unzip" >&2
   exit 1
fi

CACHE_DIR="${XDG_CACHE_HOME:-${HOME}/.cache}/vpinball-linux"
mkdir -p "${CACHE_DIR}" "${DEST}"

# ------------------------------------------------------------------- package
if [[ -z "${PACKAGE}" ]]; then
   PACKAGE="${CACHE_DIR}/$(basename "${PUP_URL}")"
   if [[ -f "${PACKAGE}" ]]; then
      echo "Paquet en cache : ${PACKAGE}"
   else
      echo "Téléchargement  : ${PUP_URL}"
      if command -v curl >/dev/null 2>&1; then
         curl -L --fail --progress-bar "${PUP_URL}" -o "${PACKAGE}.part"
      else
         wget -q --show-progress "${PUP_URL}" -O "${PACKAGE}.part"
      fi
      mv "${PACKAGE}.part" "${PACKAGE}"
   fi
fi

if [[ ! -f "${PACKAGE}" ]]; then
   echo "Paquet introuvable : ${PACKAGE}" >&2
   exit 1
fi
case "${PACKAGE}" in
   *.zip) ;;
   *) echo "Le paquet doit être un .zip : ${PACKAGE}" >&2; exit 1 ;;
esac

# ------------------------------------------------------------------ extraction
STAGE="$(mktemp -d "${TMPDIR:-/tmp}/pinup.XXXXXX")"
trap 'rm -rf "${STAGE}"' EXIT

if command -v unzip >/dev/null 2>&1; then
   unzip -q -o "${PACKAGE}" -d "${STAGE}"
else
   7z x -y -bso0 -bsp0 "${PACKAGE}" -o"${STAGE}" >/dev/null
fi

SRC="${STAGE}/PinUPSystem"
if [[ ! -d "${SRC}" ]]; then
   echo "Archive inattendue : dossier PinUPSystem/ absent du paquet." >&2
   exit 1
fi

# The plugin plays the videos itself: by default only what it reads is copied. The Windows
# binaries and VLC are kept for people running PinUP Player under Wine (--full).
before=$(pack_count)
if [[ "${FULL}" == 1 ]]; then
   echo "Installation complète (binaires Windows + VLC inclus, ~$(du -sh "${SRC}" | cut -f1))"
   cp -a "${SRC}/." "${DEST}/"
else
   echo "Installation Linux (PUPVideos + documentation, sans binaires Windows ni VLC)"
   mkdir -p "${PUP_VIDEOS}"
   # Packs: added, never removed (same-named files are refreshed)
   [[ -d "${SRC}/PUPVideos" ]] && cp -a "${SRC}/PUPVideos/." "${PUP_VIDEOS}/"
   # Documentation and the Windows player's ini: keep an existing copy (it may be customised)
   for entry in "${SRC}/PinUpPlayer.ini" "${SRC}/PinUpPlayerReference.txt" "${SRC}/license.txt"; do
      [[ -e "${entry}" ]] || continue
      cp -an "${entry}" "${DEST}/" 2>/dev/null || true
   done
fi
after=$(pack_count)

echo "Packs PUPVideos : ${after} (dont $((${after} - ${before})) nouveau(x))"

# A short note next to the data, so the Windows-only parts are not mistaken for missing files
cat >"${DEST}/README.linux.txt" <<EOF
PinUP System - installation Linux (VPinball)
============================================

Source : ${PUP_URL}
Guide  : ${PUP_WIKI}

PUPVideos/   packs de videos PUP lus par le plugin Linux 'pup' (VPinball).
PinUpPlayer.ini, PinUpPlayerReference.txt, license.txt : documentation du paquet.

Sous Linux, PinUP Player n'est pas execute : le plugin 'pup' (plugins/pup/plugin-pup.so)
remplace PinUpPlayer.PinDisplay dans les scripts de table. Les binaires Windows
(PinUpPlayer.exe, PinUpDisplay.exe, VLC, drivers VPinMAME/B2S) et le front-end Popper ne
servent qu'avec Wine ; relancer ce script avec --full pour les installer.

Ajouter un pack : copier son dossier de jeu (ex. afm_113b/) dans PUPVideos/.
Fichier de reference cote Windows : PinUpPlayerReference.txt
EOF

# --------------------------------------------------------------------- wiring
echo
BRIDGES="${SCRIPT_DIR}/setup-linux-bridges.sh"
[[ -f "${BRIDGES}" ]] || BRIDGES="${ROOT}/scripts/setup-linux-bridges.sh"
if [[ "${SETTINGS}" == 1 ]]; then
   bash "${BRIDGES}"
else
   bash "${BRIDGES}" --no-settings
fi

cat <<EOF

PinUP System est installé pour VPinball.

  données   : ${DEST}
  packs     : ${after} dossier(s) dans ${PUP_VIDEOS}
  plugin    : plugins/pup/plugin-pup.so (PinUpPlayer.PinDisplay remplacé côté VPinball)

Vérifier : vpinball-play, puis F12 → Plugins → PUP (« PinUp Player Folder » = ${PUP_BRIDGE}).
Front-end Popper : logiciel Windows, il n'est pas repris ici ; les packs PUP, eux, fonctionnent.
Doc : docs/LINUX_WINDOWS_BRIDGES.md
EOF
