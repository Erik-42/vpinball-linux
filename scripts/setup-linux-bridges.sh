#!/usr/bin/env bash
# Wire local Windows data packs to Linux plugin paths (no Wine required for VPM/PUP).
#
#   scripts/setup-linux-bridges.sh              links + VPinball settings (Plugin.PUP)
#   scripts/setup-linux-bridges.sh --quiet      same, only what changed
#   scripts/setup-linux-bridges.sh --no-settings links only, leave VPinballX.ini alone
#
# The PUP bridge is a folder holding a `pupvideos` link to plugins/PinUPSystem/PUPVideos:
# the pup plugin reads `<PUPFolder>/pupvideos`, and its PUPFolder setting is pointed here so a
# table never needs its own copy of the packs (a `pupvideos/` next to the table still wins).
set -euo pipefail

QUIET=0
WRITE_SETTINGS=1
for arg in "$@"; do
   case "${arg}" in
      --quiet | -q) QUIET=1 ;;
      --no-settings) WRITE_SETTINGS=0 ;;
      -h | --help)
         sed -n '2,10p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'
         exit 0
         ;;
      *)
         echo "Option inconnue : ${arg}" >&2
         exit 2
         ;;
   esac
done

say() { if [[ "${QUIET}" == 0 ]]; then echo "$@"; fi; }

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
# Repository layout (scripts/ next to plugins/) or installed layout (script beside plugins/)
if [[ -d "${SCRIPT_DIR}/plugins" ]]; then
   ROOT="${SCRIPT_DIR}"
else
   ROOT="$(cd "${SCRIPT_DIR}/.." && pwd)"
fi
PINMAME_HOME="${HOME}/.pinmame"
VPM_ROMS="${ROOT}/plugins/VPinMAME/roms"
PUP_VIDEOS="${ROOT}/plugins/PinUPSystem/PUPVideos"
BRIDGE_DIR="${HOME}/.config/vpinball"
PUP_ROOT="${BRIDGE_DIR}/pup"

mkdir -p "${PINMAME_HOME}" "${BRIDGE_DIR}"

# ---------------------------------------------------------------- PinMAME ROMs
if [[ -d "${VPM_ROMS}" ]]; then
   mkdir -p "${PINMAME_HOME}/roms" "${PINMAME_HOME}/nvram" "${PINMAME_HOME}/cfg" "${PINMAME_HOME}/ini"
   # Prefer symlink of the whole roms tree when empty or already a link
   if [[ -L "${PINMAME_HOME}/roms" ]]; then
      ln -sfn "${VPM_ROMS}" "${PINMAME_HOME}/roms"
   elif [[ -z "$(ls -A "${PINMAME_HOME}/roms" 2>/dev/null || true)" ]]; then
      rmdir "${PINMAME_HOME}/roms" 2>/dev/null || true
      ln -sfn "${VPM_ROMS}" "${PINMAME_HOME}/roms"
   else
      say "Note: ${PINMAME_HOME}/roms existe déjà — laisse intact."
      say "      ROMs Windows disponibles dans: ${VPM_ROMS}"
   fi
   say "OK PinMAME: ${PINMAME_HOME} (roms → ${VPM_ROMS})"
else
   say "Skip PinMAME: ${VPM_ROMS} introuvable"
fi

# ----------------------------------------------------------------- PUP videos
if [[ -d "${PUP_VIDEOS}" ]]; then
   mkdir -p "${PUP_ROOT}"
   ln -sfn "${PUP_VIDEOS}" "${PUP_ROOT}/pupvideos"
   say "OK PUP: ${PUP_ROOT}/pupvideos → ${PUP_VIDEOS}"

   # Point the PUP plugin at the bridge folder so the packs are found for every table.
   # Only fill what is empty: an existing PUPFolder (another install, a NAS share, …) is kept.
   if [[ "${WRITE_SETTINGS}" == 1 ]]; then
      mapfile -t INI_FILES < <(
         if [[ -n "${VPINBALL_SETTINGS:-}" ]]; then
            printf '%s\n' "${VPINBALL_SETTINGS}"
         else
            ls -1d "${HOME}/.local/share/VPinballX"/*/VPinballX.ini 2>/dev/null || true
            ls -1d "${HOME}/.local/share/VPinballX/VPinballX.ini" 2>/dev/null || true
         fi
      )
      if [[ ${#INI_FILES[@]} -eq 0 ]]; then
         say "Note: aucun VPinballX.ini trouvé — le plugin PUP utilisera le dossier par défaut."
         say "      Après la première partie : F12 → Plugins → PUP → « PinUp Player Folder » = ${PUP_ROOT}"
      elif ! command -v python3 >/dev/null 2>&1; then
         say "Note: python3 absent — réglage PUPFolder à faire à la main (F12 → Plugins → PUP)."
         say "      Valeur à saisir : ${PUP_ROOT}"
      else
         for ini in "${INI_FILES[@]}"; do
            [[ -f "${ini}" ]] || continue
            python3 - "${ini}" "${PUP_ROOT}" <<'PY'
import io
import os
import shutil
import sys

path, folder = sys.argv[1], sys.argv[2]
lines = io.open(path, encoding="utf-8", errors="replace", newline="").read().splitlines(keepends=True)
section = "[Plugin.PUP]"


def split(line):
    if "=" not in line:
        return None, None
    key, value = line.split("=", 1)
    return key.strip(), value.strip()


start = next((i for i, l in enumerate(lines) if l.strip().lower() == section.lower()), None)
changed = []

if start is None:
    if lines and not lines[-1].endswith("\n"):
        lines[-1] += "\n"
    lines += ["\n", section + "\n", "Enable = 1\n", "PUPFolder = " + folder + "\n"]
    changed = ["section"]
else:
    end = next((i for i in range(start + 1, len(lines)) if lines[i].lstrip().startswith("[")), len(lines))
    found = {"Enable": None, "PUPFolder": None}
    for i in range(start + 1, end):
        key, value = split(lines[i])
        if key in found:
            found[key] = i
    # Enable: explicit opt-in next to the folder we configure
    if found["Enable"] is None:
        lines.insert(start + 1, "Enable = 1\n")
        end += 1
        changed.append("Enable=1")
    elif split(lines[found["Enable"]])[1] == "":
        lines[found["Enable"]] = "Enable = 1\n"
        changed.append("Enable=1")
    # PUPFolder: only when empty, never override a working setup
    if found["PUPFolder"] is None:
        lines.insert(end, "PUPFolder = " + folder + "\n")
        changed.append("PUPFolder=" + folder)
    elif split(lines[found["PUPFolder"]])[1] == "":
        lines[found["PUPFolder"]] = "PUPFolder = " + folder + "\n"
        changed.append("PUPFolder=" + folder)
    else:
        current = split(lines[found["PUPFolder"]])[1]
        if os.path.isdir(os.path.join(current, "pupvideos")):
            pass  # A working folder is already configured: leave it as is
        else:
            lines[found["PUPFolder"]] = "PUPFolder = " + folder + "\n"
            changed.append("PUPFolder " + current + " → " + folder)

if changed:
    shutil.copyfile(path, path + ".pup-bak")
    with io.open(path, "w", encoding="utf-8", newline="") as out:
        out.write("".join(lines))
    print("OK Settings: " + path + " [" + ", ".join(changed) + "]")
else:
    print("OK Settings: " + path + " [déjà correct]")
PY
         done
      fi
   fi
else
   say "Skip PUP: ${PUP_VIDEOS} introuvable"
   say "      Installez PinUP System : ./scripts/install-pinup-system.sh"
fi

say
say "Équivalents Linux (déjà dans plugins/):"
say "  VPinMAME  → pinmame (plugin-pinmame.so)"
say "  PinUP     → pup (plugin-pup.so)"
say "  XDMD      → alphadmd / flexdmd / dmdutil"
say
say "Doc: docs/LINUX_WINDOWS_BRIDGES.md"
