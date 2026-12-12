#!/usr/bin/env bash
# Lance VPX en mode jeu avec aide + sélection de table.
set -euo pipefail

VPINBALL_BIN="${VPINBALL_BIN:-vpinball}"
SCRIPT_DIR="$(cd "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")" && pwd)"

# Prefer Intel iGPU for Vulkan when NVIDIA proprietary is unstable (common Optimus
# Xid 13 / VK_ERROR_DEVICE_LOST during texture upload). Override with:
#   VPINBALL_VK_ICD=/path/to/icd.json  or  VPINBALL_USE_NVIDIA=1
if [[ "${VPINBALL_USE_NVIDIA:-0}" != "1" ]]; then
   _intel_icd=""
   for _cand in \
      /usr/share/vulkan/icd.d/intel_icd.x86_64.json \
      /usr/share/vulkan/icd.d/intel_icd.json \
      /etc/vulkan/icd.d/intel_icd.json
   do
      if [[ -f "${_cand}" ]]; then
         _intel_icd="${_cand}"
         break
      fi
   done
   if [[ -n "${VPINBALL_VK_ICD:-}" && -f "${VPINBALL_VK_ICD}" ]]; then
      export VK_ICD_FILENAMES="${VPINBALL_VK_ICD}"
   elif [[ -n "${_intel_icd}" ]]; then
      export VK_ICD_FILENAMES="${_intel_icd}"
   fi
   export __NV_PRIME_RENDER_OFFLOAD="${__NV_PRIME_RENDER_OFFLOAD:-0}"
   export DRI_PRIME="${DRI_PRIME:-0}"
   unset _intel_icd _cand
fi

# Resolve tables + help next to the real binary when possible
resolve_app_dir() {
   local bin path
   bin="$(command -v "${VPINBALL_BIN}" 2>/dev/null || true)"
   if [[ -n "${bin}" ]]; then
      path="$(readlink -f "${bin}")"
      dirname "${path}"
      return
   fi
   if [[ -x "${SCRIPT_DIR}/../lib/vpinball/vpinball" ]]; then
      printf '%s\n' "$(cd "${SCRIPT_DIR}/../lib/vpinball" && pwd)"
      return
   fi
   printf '%s\n' "${SCRIPT_DIR}"
}

APP_DIR="$(resolve_app_dir)"
TABLES_DIR="${VPINBALL_TABLES:-}"
if [[ -z "${TABLES_DIR}" ]]; then
   for candidate in \
      "${APP_DIR}/tables" \
      "${SCRIPT_DIR}/../lib/vpinball/tables" \
      "${SCRIPT_DIR}/../../tables" \
      "/usr/lib/vpinball/tables" \
      "/usr/local/lib/vpinball/tables"
   do
      if [[ -d "${candidate}" ]]; then
         TABLES_DIR="$(cd "${candidate}" && pwd)"
         break
      fi
   done
fi

# Tables opened through the file dialog are remembered here so they show up in
# the picker list on the next run.
STATE_DIR="${XDG_DATA_HOME:-${HOME}/.local/share}/VPinballX"
RECENT_FILE="${VPINBALL_RECENT_TABLES:-${STATE_DIR}/recent-tables.txt}"
RECENT_MAX=20
# Folder of the last table opened through the file dialog, reused as the
# dialog start folder.
LAST_DIR_FILE="${STATE_DIR}/last-table-dir.txt"

HELP_FILE=""
for candidate in \
   "${APP_DIR}/docs/vpinball-help.txt" \
   "${SCRIPT_DIR}/vpinball-help.txt" \
   "${SCRIPT_DIR}/../lib/vpinball/docs/vpinball-help.txt" \
   "/usr/lib/vpinball/docs/vpinball-help.txt" \
   "/usr/share/doc/vpinball/vpinball-help.txt"
do
   if [[ -f "${candidate}" ]]; then
      HELP_FILE="${candidate}"
      break
   fi
done

HELP_TEXT="$(cat <<'EOF'
Visual Pinball X — Aide rapide

CHOISIR UNE TABLE
1. Une liste propose les tables fournies avec VPX.
2. Sélectionnez une table puis validez.
3. Ou choisissez « Autre fichier… » pour ouvrir un .vpx / .vpz.
4. Les tables ouvertes ainsi (★) restent dans la liste aux lancements suivants.
5. Le sélecteur de fichier se rouvre dans le dernier dossier utilisé.

TOUCHES PAR DÉFAUT
  Shift gauche ........ Flipper gauche
  Shift droit ......... Flipper droit
  Entrée .............. Lancer la bille
  1 ................... Start
  5 ................... Crédit
  Z / / / Espace ...... Nudge G / D / centre
  F12 ................. Options / menu en jeu
  P ................... Pause
  Échap ............... Quitter la table (retour au choix)
EOF
)"
if [[ -n "${HELP_FILE}" ]]; then
   HELP_TEXT="$(cat "${HELP_FILE}")"
fi

show_help() {
   local tmp rc=0
   tmp="$(mktemp)"
   printf '%s\n' "${HELP_TEXT}" > "${tmp}"
   if command -v zenity >/dev/null 2>&1; then
      zenity --text-info \
         --title="Visual Pinball X — Aide" \
         --width=620 --height=640 \
         --filename="${tmp}" \
         --ok-label="Continuer" \
         --cancel-label="Quitter" \
         2>/dev/null || rc=$?
   elif command -v kdialog >/dev/null 2>&1; then
      kdialog --title "Visual Pinball X — Aide" --textbox "${tmp}" 620 640 2>/dev/null || rc=$?
   elif command -v yad >/dev/null 2>&1; then
      yad --text-info --title="Visual Pinball X — Aide" --filename="${tmp}" \
         --button=Continuer:0 --button=Quitter:1 \
         --width=620 --height=640 2>/dev/null || rc=$?
   else
      printf '%s\n' "${HELP_TEXT}" >&2
   fi
   rm -f "${tmp}"
   return "${rc}"
}

# Display name for a table path (nested .vpz packs keep their folder name).
table_label() {
   local path="$1" parent
   parent="$(basename "$(dirname "${path}")")"
   case "${parent}" in
      *.vpz | *.VPZ) printf '%s / %s\n' "${parent}" "$(basename "${path}")" ;;
      *) printf '%s\n' "$(basename "${path}")" ;;
   esac
}

# Tables remembered from the file dialog, most recent first.
# Skips entries whose file disappeared.
list_recent_tables() {
   local path
   [[ -f "${RECENT_FILE}" ]] || return 0
   while IFS= read -r path; do
      [[ -n "${path}" && -e "${path}" ]] || continue
      printf '★ %s\t%s\n' "$(table_label "${path}")" "${path}"
   done < "${RECENT_FILE}"
}

# Move a table to the top of the remembered list (dedup, prune, cap).
remember_table() {
   local path="$1" tmp line

   [[ -n "${path}" && -e "${path}" ]] || return 0
   mkdir -p "$(dirname "${RECENT_FILE}")" 2>/dev/null || return 0
   tmp="$(mktemp "${RECENT_FILE}.XXXXXX" 2>/dev/null)" || return 0

   {
      printf '%s\n' "${path}"
      if [[ -f "${RECENT_FILE}" ]]; then
         while IFS= read -r line; do
            if [[ -n "${line}" && -e "${line}" ]]; then
               printf '%s\n' "${line}"
            fi
         done < "${RECENT_FILE}"
      fi
   } | awk -v max="${RECENT_MAX}" '!seen[$0]++ && n < max { print; n++ }' >"${tmp}"

   mv "${tmp}" "${RECENT_FILE}" 2>/dev/null || rm -f "${tmp}"
   return 0
}

# Folder to start the file dialog in: last one used, else the bundled tables.
last_table_dir() {
   local dir=""
   if [[ -f "${LAST_DIR_FILE}" ]]; then
      dir="$(head -n 1 "${LAST_DIR_FILE}" 2>/dev/null || true)"
   fi
   if [[ -n "${dir}" && -d "${dir}" ]]; then
      printf '%s\n' "${dir}"
      return 0
   fi
   printf '%s\n' "${TABLES_DIR:-${HOME}}"
}

remember_table_dir() {
   local dir
   dir="$(dirname "$1")"
   [[ -d "${dir}" ]] || return 0
   mkdir -p "$(dirname "${LAST_DIR_FILE}")" 2>/dev/null || return 0
   printf '%s\n' "${dir}" >"${LAST_DIR_FILE}" 2>/dev/null || true
   return 0
}

collect_bundled_tables() {
   local f name
   [[ -d "${TABLES_DIR}" ]] || return 0

   # Root .vpx files
   while IFS= read -r -d '' f; do
      name="$(basename "${f}")"
      printf '%s\t%s\n' "${name}" "${f}"
   done < <(find "${TABLES_DIR}" -maxdepth 1 -type f \( -iname '*.vpx' -o -iname '*.vpz' \) -print0 2>/dev/null | sort -z)

   # Nested .vpz packs (one level of folders), skip cache/
   while IFS= read -r -d '' f; do
      name="$(basename "$(dirname "${f}")") / $(basename "${f}")"
      printf '%s\t%s\n' "${name}" "${f}"
   done < <(find "${TABLES_DIR}" -mindepth 2 -maxdepth 3 -type f \( -iname '*.vpz' -o -iname '*.vpx' \) \
      ! -path '*/cache/*' -print0 2>/dev/null | sort -z)
}

# Prints selected path, "OTHER".
# Returns: 0 ok, 1 cancel/quit, 3 no table available.
pick_from_bundled() {
   local rows=() label path choice key display n i
   local -a labels=() paths=()
   local -A seen_path=() used_label=()

   # Remembered tables first, then tables bundled with VPX.
   while IFS=$'\t' read -r label path; do
      [[ -n "${label}" && -n "${path}" ]] || continue
      key="$(readlink -f -- "${path}" 2>/dev/null || true)"
      [[ -n "${key}" ]] || key="${path}"
      if [[ -n "${seen_path[${key}]:-}" ]]; then
         continue
      fi
      seen_path["${key}"]=1

      # Same file name in two folders: keep the labels distinguishable.
      display="${label}"
      n=2
      while [[ -n "${used_label[${display}]:-}" ]]; do
         display="${label} (${n})"
         n=$((n + 1))
      done
      used_label["${display}"]=1

      labels+=("${display}")
      paths+=("${path}")
      rows+=("${display}")
   done < <(list_recent_tables; collect_bundled_tables)

   if ((${#labels[@]} == 0)); then
      return 3
   fi

   rows+=("Autre fichier…")
   rows+=("Quitter")

   choice=""
   if command -v zenity >/dev/null 2>&1; then
      choice="$(zenity --list \
         --title="Choisir une table Visual Pinball" \
         --text="Choisissez une table — ★ = ajoutée via « Autre fichier… »" \
         --column="Table" \
         --width=560 --height=400 \
         --ok-label="Jouer" \
         --cancel-label="Quitter" \
         "${rows[@]}" \
         2>/dev/null || true)"
   elif command -v kdialog >/dev/null 2>&1; then
      local -a menu=()
      for i in "${!labels[@]}"; do
         menu+=("${i}" "${labels[$i]}")
      done
      choice="$(kdialog --title "Choisir une table Visual Pinball" --menu \
         "Tables (★ = ajoutée via « Autre fichier… ») :" \
         "${menu[@]}" \
         other "Autre fichier…" \
         quit "Quitter" \
         2>/dev/null || true)"
      if [[ "${choice}" == "quit" || -z "${choice}" ]]; then
         return 1
      elif [[ "${choice}" == "other" ]]; then
         printf 'OTHER\n'
         return 0
      elif [[ "${choice}" =~ ^[0-9]+$ ]]; then
         printf '%s\n' "${paths[$choice]}"
         return 0
      else
         return 1
      fi
   elif command -v yad >/dev/null 2>&1; then
      choice="$(yad --list --title="Choisir une table Visual Pinball" \
         --text="Choisissez une table — ★ = ajoutée via « Autre fichier… »" \
         --column="Table" --width=560 --height=400 \
         --button=Jouer:0 --button=Quitter:1 \
         "${rows[@]}" 2>/dev/null | cut -f1 || true)"
   else
      return 1
   fi

   [[ -n "${choice}" ]] || return 1
   if [[ "${choice}" == "Quitter" || "${choice}" == "Annuler" ]]; then
      return 1
   fi
   if [[ "${choice}" == "Autre fichier…" ]]; then
      printf 'OTHER\n'
      return 0
   fi

   for i in "${!labels[@]}"; do
      if [[ "${labels[$i]}" == "${choice}" ]]; then
         printf '%s\n' "${paths[$i]}"
         return 0
      fi
   done
   return 1
}

# Prints selected file path, or empty string if cancelled.
pick_file_dialog() {
   local file=""
   local start_dir
   start_dir="$(last_table_dir)"

   if command -v zenity >/dev/null 2>&1; then
      file="$(zenity --file-selection \
         --title="Choisir une table Visual Pinball" \
         --filename="${start_dir}/" \
         --file-filter="Tables VPX/VPZ | *.vpx *.vpz *.VPX *.VPZ" \
         --file-filter="Tous les fichiers | *" \
         2>/dev/null || true)"
   elif command -v kdialog >/dev/null 2>&1; then
      file="$(kdialog --getopenfilename "${start_dir}" \
         "Tables VPX/VPZ (*.vpx *.vpz)|*.vpx *.vpz *.VPX *.VPZ" \
         2>/dev/null || true)"
   elif command -v yad >/dev/null 2>&1; then
      file="$(yad --file --filename="${start_dir}/" \
         --title="Choisir une table Visual Pinball" \
         --file-filter="Tables VPX/VPZ | *.vpx *.vpz" \
         2>/dev/null || true)"
   fi

   printf '%s\n' "${file}"
}

# System tables under /usr are not writable (cache/.info). Copy packs to a
# user-writable location so texture compression and tableinfo work.
ensure_writable_table() {
   local src="$1"
   local user_root="${XDG_DATA_HOME:-${HOME}/.local/share}/VPinballX/tables"
   local parent base dest

   # Already writable file or pack path
   if [[ -w "${src}" ]]; then
      printf '%s\n' "${src}"
      return 0
   fi
   if [[ -d "${src}" && -w "${src}" ]]; then
      printf '%s\n' "${src}"
      return 0
   fi

   # Nested pack: .../exampleTable.vpz/ExampleTable-v1.vpz → copy whole pack dir
   parent="$(dirname "${src}")"
   base="$(basename "${parent}")"
   if [[ "${base}" == *.vpz || "${base}" == *.VPZ ]] && [[ -d "${parent}" ]]; then
      dest="${user_root}/${base}"
      mkdir -p "${user_root}"
      if [[ ! -d "${dest}" ]] || [[ "${parent}" -nt "${dest}" ]]; then
         rm -rf "${dest}"
         cp -a "${parent}" "${dest}"
         # Drop nested read-only cache from the system copy
         rm -rf "${dest}/cache" "${dest}"/*.info 2>/dev/null || true
         find "${dest}" -type d -name cache -exec rm -rf {} + 2>/dev/null || true
      fi
      # Prefer same nested file name inside the user copy
      if [[ -f "${dest}/$(basename "${src}")" ]]; then
         printf '%s\n' "${dest}/$(basename "${src}")"
      else
         printf '%s\n' "${dest}"
      fi
      return 0
   fi

   # Single .vpx/.vpz file
   if [[ -f "${src}" ]]; then
      mkdir -p "${user_root}"
      dest="${user_root}/$(basename "${src}")"
      if [[ ! -f "${dest}" ]] || [[ "${src}" -nt "${dest}" ]]; then
         cp -a "${src}" "${dest}"
      fi
      printf '%s\n' "${dest}"
      return 0
   fi

   printf '%s\n' "${src}"
}

choose_table() {
   local sel table="" pick_rc=0 from_dialog=0

   sel="$(pick_from_bundled)" && pick_rc=0 || pick_rc=$?

   if (( pick_rc == 0 )); then
      if [[ "${sel}" == "OTHER" ]]; then
         table="$(pick_file_dialog)"
         # File dialog cancelled → back to table list (caller loops)
         [[ -n "${table}" ]] || return 1
         from_dialog=1
      else
         table="${sel}"
      fi
   elif (( pick_rc == 3 )); then
      # Aucune table connue : ouvrir le sélecteur de fichier
      table="$(pick_file_dialog)"
      [[ -n "${table}" ]] || return 2
      from_dialog=1
   else
      # Quitter / Annuler / Échap sur la liste → arrêter
      return 2
   fi

   # Keep tables opened from elsewhere in the list for next runs.
   if (( from_dialog )); then
      remember_table "${table}"
      remember_table_dir "${table}"
   fi

   printf '%s\n' "${table}"
   return 0
}

if [[ "${1:-}" == "-h" || "${1:-}" == "--help" ]]; then
   printf '%s\n' "${HELP_TEXT}"
   exit 0
fi

if [[ $# -ge 1 && -n "${1}" ]]; then
   exec "${VPINBALL_BIN}" -Play "$@"
fi

# Aide : Quitter / Échap arrête ici (ne passe pas à la sélection)
if ! show_help; then
   exit 0
fi

# Boucle : après Échap en jeu, revenir au choix de table
while true; do
   TABLE=""
   rc=0
   TABLE="$(choose_table)" || rc=$?

   if (( rc == 2 )); then
      # Quitter depuis la liste
      exit 0
   fi
   if (( rc != 0 )) || [[ -z "${TABLE}" ]]; then
      # Annuler « Autre fichier… » → reposer la liste
      continue
   fi

   TABLE="$(ensure_writable_table "${TABLE}")"
   # Ne pas utiliser exec : après la partie on revient ici
   "${VPINBALL_BIN}" -Play "${TABLE}" || true
done
