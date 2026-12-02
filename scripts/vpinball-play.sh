#!/usr/bin/env bash
# Lance VPX en mode jeu. Si aucune table n'est fournie, ouvre un sélecteur de fichier.
set -euo pipefail

VPINBALL_BIN="${VPINBALL_BIN:-vpinball}"

pick_table() {
   local file=""

   if command -v zenity >/dev/null 2>&1; then
      file="$(zenity --file-selection \
         --title="Choisir une table Visual Pinball" \
         --file-filter="Tables VPX/VPZ | *.vpx *.vpz *.VPX *.VPZ *.Vpx *.Vpz" \
         --file-filter="Tous les fichiers | *" \
         2>/dev/null || true)"
   elif command -v kdialog >/dev/null 2>&1; then
      file="$(kdialog --getopenfilename . \
         "Tables VPX/VPZ (*.vpx *.vpz)|*.vpx *.vpz *.VPX *.VPZ" \
         2>/dev/null || true)"
   elif command -v yad >/dev/null 2>&1; then
      file="$(yad --file \
         --title="Choisir une table Visual Pinball" \
         --file-filter="Tables VPX/VPZ | *.vpx *.vpz" \
         2>/dev/null || true)"
   else
      # Fallback: ouvrir l'éditeur live (UI native VPX) plutôt que rien
      exec "${VPINBALL_BIN}" -LiveEdit
   fi

   printf '%s\n' "${file}"
}

if [[ "${1:-}" == "-h" || "${1:-}" == "--help" ]]; then
   echo "Usage: vpinball-play [table.vpx|table.vpz]"
   exit 0
fi

if [[ $# -ge 1 && -n "${1}" ]]; then
   exec "${VPINBALL_BIN}" -Play "$@"
fi

TABLE="$(pick_table)"
if [[ -z "${TABLE}" ]]; then
   exit 0
fi

exec "${VPINBALL_BIN}" -Play "${TABLE}"
