#!/usr/bin/env bash
# Lance VPX en mode jeu avec aide + sélection de table.
set -euo pipefail

VPINBALL_BIN_ENV="${VPINBALL_BIN:-}"
VPINBALL_BIN="${VPINBALL_BIN:-vpinball}"
SCRIPT_DIR="$(cd "$(dirname "$(readlink -f "${BASH_SOURCE[0]}")")" && pwd)"

# A binary shipped next to this launcher (portable archive, staged tree, ~/.local install) wins over
# the one found in PATH: ./dist/vpinball-linux/vpinball-play must start that engine, not an older one.
if [[ -z "${VPINBALL_BIN_ENV}" ]]; then
   for _cand in \
      "${SCRIPT_DIR}/VPinballX_BGFX" "${SCRIPT_DIR}/VPinballX_GL" \
      "${SCRIPT_DIR}/../build/VPinballX_BGFX" "${SCRIPT_DIR}/../build/VPinballX_GL" \
      "${SCRIPT_DIR}/../VPinballX_BGFX" "${SCRIPT_DIR}/../VPinballX_GL" \
      "${SCRIPT_DIR}/vpinball"
   do
      if [[ -x "${_cand}" ]]; then
         VPINBALL_BIN="${_cand}"
         break
      fi
   done
   unset _cand
fi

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

# Resolve tables + help next to the real binary when possible. A binary shipped next to this
# script (portable archive, staged tree) wins over the one installed system wide, so a portable
# run never mixes its assets and help with an older system install.
resolve_app_dir() {
   local bin path dir candidate
   # The folder holding assets/ + plugins/ next to the engine, whatever the layout:
   # portable archive, ~/.local install (bin/ + lib/vpinball/) or repository checkout
   for candidate in \
      "${SCRIPT_DIR}" "${SCRIPT_DIR}/.." "${SCRIPT_DIR}/../build" "${SCRIPT_DIR}/../lib/vpinball"
   do
      if [[ -d "${candidate}/assets" ]]; then
         ( cd "${candidate}" && pwd )
         return
      fi
   done
   bin="$(command -v "${VPINBALL_BIN}" 2>/dev/null || true)"
   if [[ -n "${bin}" ]]; then
      path="$(readlink -f "${bin}")"
      if [[ -d "$(dirname "${path}")/assets" ]]; then
         dirname "${path}"
         return
      fi
   fi
   if [[ -x "${SCRIPT_DIR}/../lib/vpinball/vpinball" ]]; then
      printf '%s\n' "$(cd "${SCRIPT_DIR}/../lib/vpinball" && pwd)"
      return
   fi
   printf '%s\n' "${SCRIPT_DIR}"
}

APP_DIR="$(resolve_app_dir)"
if [[ "${VPINBALL_PRINT_PATHS:-0}" == 1 ]]; then
   printf "binary: %s\napp:    %s\n" "${VPINBALL_BIN}" "${APP_DIR}"
   exit 0
fi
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
# Tables marked with the picker's star, one absolute path per line.
FAVORITES_FILE="${VPINBALL_FAVORITES:-${STATE_DIR}/favorite-tables.txt}"
# Folders added through the picker ("Ajouter un dossier"): every table they
# contain shows up in the list, new ones included.
TABLE_FOLDERS_FILE="${VPINBALL_TABLE_FOLDERS:-${STATE_DIR}/table-folders.txt}"
# Tables removed from the list with the picker's "Retirer" button (or Suppr),
# one absolute path per line. Opening one again through "Autres fichiers"
# removes it from this list.
HIDDEN_FILE="${VPINBALL_HIDDEN_TABLES:-${STATE_DIR}/hidden-tables.txt}"
# Per table memory: one folder per table with the play sessions and a copy of
# the values the table script persists (credits, high scores, …) through
# SaveValue, i.e. the VPReg.ini kept in the table's user/ folder.
MEMORY_DIR="${VPINBALL_TABLE_MEMORY:-${STATE_DIR}/table-memory}"
# Order of the table list chosen in the picker (one sort id, e.g. "name").
SORT_FILE="${VPINBALL_TABLE_SORT:-${STATE_DIR}/table-sort.txt}"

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
# Help text handed to the table picker's "Aide" button when no installed file
# is found: HELP_TEXT is written once to a temporary file, removed on exit.
HELP_TMP=""
trap 'if [[ -n "${HELP_TMP}" ]]; then rm -f "${HELP_TMP}"; fi' EXIT

HELP_TEXT="$(cat <<'EOF'
Visual Pinball X — Aide rapide

CHOISIR UNE TABLE
1. Une liste propose les tables fournies avec VPX.
2. Le champ de recherche, à côté de « Tables », filtre la liste au fil de la frappe ;
   le menu de type ne garde que les tables Visual Pinball ou Future Pinball, et la
   colonne « Type » marque les tables Future Pinball (FP).
3. Sélectionnez une table puis « Jouer » (ou double-clic).
4. Le bouton « Autres fichiers » ouvre un .vpx / .vpz / .vpt ou un .fpt
   hors de la liste.
5. Le bouton « Dossier… » ajoute toutes les tables d'un dossier (récursif),
   et les nouvelles tables de ce dossier apparaîtront au prochain lancement.
6. « Favori » marque la table sélectionnée (★), le filtre « ★ » n'affiche
   que les favorites.
7. Les tables ouvertes ainsi restent dans la liste aux lancements suivants.
8. Le sélecteur de fichier se rouvre dans le dernier dossier utilisé.
9. « Retirer » (ou la touche Suppr) enlève la table sélectionnée de la
   liste ; elle revient si vous la rouvrez par « Autres fichiers ».
10. Les doublons sont détectés automatiquement (à l'ouverture de la liste
    et après chaque ajout) : une fenêtre signale les tables qui ont le
    même nom et la même taille, le compteur s'affiche en bas. Le bouton
    « Doublons » relance la recherche et réaffiche les groupes.
11. Ouvrir par « Autres fichiers » une table déjà connue, ou dont une
    copie est dans la liste, affiche un avertissement.
12. Le bouton « Infos » affiche les informations de la table (celles
    du menu F12 en jeu), les chemins qui la concernent, puis les
    parties jouées (nombre, durée, dernières sessions) et les valeurs
    enregistrées par la table (crédits, high scores…).
13. Le bouton « Aide » de la liste rouvre cette fenêtre ; Continuer
    revient aux tables, Éditeur ouvre l'éditeur, Quitter ferme tout.
14. Le menu « Tri » classe la liste : Défaut, Nom A→Z / Z→A, date du
    fichier, dernière partie, nombre de parties, année du flipper,
    highscore ou joueur. Un clic sur le nom d'une colonne trie par
    cette colonne (croissant, puis décroissant, puis ordre par défaut) ;
    la flèche de l'en-tête dit où on en est. Les favorites restent en
    tête, les tables sans valeur passent à la fin.
15. Si le ROM PinMAME de la table manque (~/.pinmame/roms), une fenêtre le
    signale avant de lancer : installez le .zip, ou lancez quand même
    (PinMAME démarre sans ROM et le moteur plante).
16. Une table copiée à moitié (fichier .vpx incomplet) est signalée aussi :
    le moteur la refuserait au lieu de l'ouvrir vide.
17. Si la table charge des scripts .vbs qui ne sont pas là (KISSCore.vbs,
    core.vbs…), la fenêtre les nomme avant de lancer : ils vont dans le
    dossier de la table ou dans un dossier scripts/ à côté d'elle.

ÉDITEUR
Le bouton « Éditeur » en bas de cette fenêtre ouvre l'éditeur de tables
(équivalent : vpinball -LiveEdit).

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

# Help dialog script (GTK3, three buttons at the bottom).
help_script() {
   local candidate
   for candidate in \
      "${VPINBALL_HELP_DIALOG:-}" \
      "${SCRIPT_DIR}/vpinball-help.py" \
      "${APP_DIR}/vpinball-help.py" \
      "${SCRIPT_DIR}/../lib/vpinball/vpinball-help.py" \
      "${SCRIPT_DIR}/../share/vpinball/vpinball-help.py"
   do
      if [[ -n "${candidate}" && -f "${candidate}" ]]; then
         printf '%s\n' "${candidate}"
         return 0
      fi
   done
   return 1
}

# Path of the help text: the installed file, or a temporary copy of HELP_TEXT.
# Created at top level so the EXIT trap can remove it (sub-shells keep a copy).
HELP_TMP=""
if [[ -z "${HELP_FILE}" ]]; then
   HELP_TMP="$(mktemp "${TMPDIR:-/tmp}/vpinball-help.XXXXXX" 2>/dev/null || mktemp)"
   printf '%s\n' "${HELP_TEXT}" > "${HELP_TMP}"
fi
HELP_PATH="${HELP_FILE:-${HELP_TMP}}"

# Bottom button "Éditeur" of the help window: replace the play script.
launch_editor() {
   exec "${VPINBALL_BIN}" -LiveEdit
}

# Quick help window. Returns 0 continue, 10 open the editor, 1 quit.
show_help() {
   local tmp rc=0 helper=""
   tmp="$(mktemp)"
   printf '%s\n' "${HELP_TEXT}" > "${tmp}"

   # 1. GTK3 dialog: Continuer / Éditeur / Quitter.
   if helper="$(help_script)"; then
      if command -v python3 >/dev/null 2>&1; then
         rc=0
         python3 "${helper}" --file "${tmp}" --title="Visual Pinball X — Aide" 2>/dev/null || rc=$?
         case "${rc}" in
            0 | 1 | 10)
               rm -f "${tmp}"
               return "${rc}"
               ;;
         esac
      fi
   fi

   # 2. zenity: --extra-button adds "Éditeur" next to Continuer / Quitter.
   if command -v zenity >/dev/null 2>&1; then
      rc=0
      zenity --text-info \
         --title="Visual Pinball X — Aide" \
         --width=620 --height=640 \
         --filename="${tmp}" \
         --ok-label="Continuer" \
         --cancel-label="Quitter" \
         --extra-button="Éditeur" \
         2>/dev/null || rc=$?
      rm -f "${tmp}"
      case "${rc}" in
         0) return 0 ;;
         1) return 1 ;;
         *) return 10 ;; # --extra-button
      esac
   fi

   # 3. yad: explicit button codes.
   if command -v yad >/dev/null 2>&1; then
      rc=0
      yad --text-info --title="Visual Pinball X — Aide" --filename="${tmp}" \
         --button=Continuer:0 --button=Éditeur:2 --button=Quitter:1 \
         --width=620 --height=640 2>/dev/null || rc=$?
      rm -f "${tmp}"
      case "${rc}" in
         0) return 0 ;;
         2) return 10 ;;
         *) return 1 ;;
      esac
   fi

   # 4. kdialog: text box only, no extra button.
   if command -v kdialog >/dev/null 2>&1; then
      rc=0
      kdialog --title "Visual Pinball X — Aide" --textbox "${tmp}" 620 640 2>/dev/null || rc=$?
      rm -f "${tmp}"
      (( rc == 0 )) && return 0
      return 1
   fi

   printf '%s\n' "${HELP_TEXT}" >&2
   rm -f "${tmp}"
   return 0
}

# Future Pinball tables (.fpt) are played by Future Pinball under Wine: the
# Visual Pinball engine cannot read them.
is_future_pinball_table() {
   local path="${1:-}"
   [[ -n "${path}" ]] || return 1
   [[ "${path,,}" == *.fpt ]]
}

# Display name for a table path (nested .vpz packs and .fpt tables keep their
# folder name: "Super Spin (1977 Gottlieb) / Super Spin.fpt").
table_label() {
   local path="$1" parent
   parent="$(basename "$(dirname "${path}")")"
   case "${parent}" in
      *.vpz | *.VPZ) printf '%s / %s\n' "${parent}" "$(basename "${path}")" ;;
      *)
         if is_future_pinball_table "${path}"; then
            printf '%s / %s\n' "${parent}" "$(basename "${path}")"
         else
            printf '%s\n' "$(basename "${path}")"
         fi
         ;;
   esac
}

# Tables remembered from the file dialog, most recent first.
# Skips entries whose file disappeared.
list_recent_tables() {
   local path
   [[ -f "${RECENT_FILE}" ]] || return 0
   while IFS= read -r path; do
      [[ -n "${path}" && -e "${path}" ]] || continue
      printf '%s\t%s\n' "$(table_label "${path}")" "${path}"
   done < "${RECENT_FILE}"
}

# Remove a table from the hidden list: it was opened again on purpose.
forget_hidden_table() {
   local path="$1" tmp line key
   [[ -n "${path}" && -f "${HIDDEN_FILE}" ]] || return 0
   key="$(readlink -f -- "${path}" 2>/dev/null || printf '%s' "${path}")"
   tmp="$(mktemp "${HIDDEN_FILE}.XXXXXX" 2>/dev/null)" || return 0
   while IFS= read -r line; do
      [[ -n "${line}" ]] || continue
      if [[ "$(readlink -f -- "${line}" 2>/dev/null || printf '%s' "${line}")" == "${key}" ]]; then
         continue
      fi
      printf '%s\n' "${line}"
   done < "${HIDDEN_FILE}" > "${tmp}"
   mv "${tmp}" "${HIDDEN_FILE}" 2>/dev/null || rm -f "${tmp}"
   return 0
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
   # Opened again through the file dialog: bring it back into the list.
   forget_hidden_table "${path}"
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
   done < <(find "${TABLES_DIR}" -maxdepth 1 -type f \( -iname '*.vpx' -o -iname '*.vpz' -o -iname '*.vpt' \) -print0 2>/dev/null | sort -z)

   # Nested .vpz packs (one level of folders), skip cache/
   while IFS= read -r -d '' f; do
      name="$(basename "$(dirname "${f}")") / $(basename "${f}")"
      printf '%s\t%s\n' "${name}" "${f}"
   done < <(find "${TABLES_DIR}" -mindepth 2 -maxdepth 3 -type f \( -iname '*.vpz' -o -iname '*.vpx' -o -iname '*.vpt' \) \
      ! -path '*/cache/*' -print0 2>/dev/null | sort -z)
}

# GTK table picker shipped next to this script (search bar + three buttons).
picker_script() {
   local candidate
   for candidate in \
      "${VPINBALL_PICKER:-}" \
      "${SCRIPT_DIR}/vpinball-picker.py" \
      "${APP_DIR}/vpinball-picker.py" \
      "${SCRIPT_DIR}/../lib/vpinball/vpinball-picker.py" \
      "${SCRIPT_DIR}/../share/vpinball/vpinball-picker.py"
   do
      if [[ -n "${candidate}" && -f "${candidate}" ]]; then
         printf '%s\n' "${candidate}"
         return 0
      fi
   done
   return 1
}

# Shows the table list. Reads "display<TAB>path" rows, prints the chosen path,
# "OTHER" for the "Autres fichiers" button.
# Returns: 0 chosen, 1 cancel/quit, 2 no dialog available.
pick_with_dialog() {
   local rows_file="$1"
   local picker="" answer="" default_label="Choisir une table Visual Pinball"
   local label path rc=0 idx
   local -a labels=() paths=() yad_rows=() list_rows=() menu=()

   while IFS=$'\t' read -r label path; do
      [[ -n "${label}" ]] || continue
      labels+=("${label}")
      paths+=("${path}")
      yad_rows+=("${label}" "${path}")
      list_rows+=("${label}")
      menu+=("${idx:-0}" "${label}")
      idx=$((${idx:-0} + 1))
   done < "${rows_file}"

   # 1. GTK3 dialog: search entry next to "Tables", Jouer / Autres fichiers / Quitter.
   if picker="$(picker_script)"; then
      if command -v python3 >/dev/null 2>&1; then
         rc=0
         answer="$(python3 "${picker}" --rows "${rows_file}" \
            --favorites "${FAVORITES_FILE}" --folders "${TABLE_FOLDERS_FILE}" \
            --hidden "${HIDDEN_FILE}" --memory "${MEMORY_DIR}" --sort "${SORT_FILE}" \
            --engine "${VPINBALL_BIN}" \
            --help-dialog "$(help_script || true)" --help-file "${HELP_PATH}" \
            2>/dev/null)" || rc=$?
         case "${rc}" in
            0)
               printf '%s\n' "${answer}"
               return 0
               ;;
            4)
               # "Éditeur" from the Aide button: open the editor.
               return 4
               ;;
            3) ;; # GTK missing at runtime: keep looking for another dialog
            *) return 1 ;;
         esac
      fi
   fi

   # 2. yad: built-in search column, extra button next to "Jouer".
   if command -v yad >/dev/null 2>&1; then
      rc=0
      answer="$(yad --list --title="${default_label}" --text="Tables" \
         --column="Table" --column="Chemin:H" --print-column=2 \
         --search-column=1 --width=620 --height=460 \
         --button="Jouer:0" --button="Autres fichiers:2" --button="Quitter:1" \
         "${yad_rows[@]}" 2>/dev/null)" || rc=$?
      case "${rc}" in
         0)
            while IFS=$'|' read -r label path; do
               printf '%s\n' "${path:-${label}}"
               return 0
            done <<< "${answer}"
            return 1
            ;;
         2)
            printf 'OTHER\n'
            return 0
            ;;
         *) return 1 ;;
      esac
   fi

   # 3. zenity: typing in the list filters it (--mid-search); no extra button,
   #    so "Autres fichiers…" stays a row of the list.
   if command -v zenity >/dev/null 2>&1; then
      answer="$(zenity --list \
         --title="${default_label}" \
         --text="Tables — tapez pour filtrer" \
         --column="Table" \
         --width=620 --height=460 \
         --mid-search \
         --ok-label="Jouer" \
         --cancel-label="Quitter" \
         "${list_rows[@]}" "Autres fichiers…" \
         2>/dev/null || true)"
      [[ -n "${answer}" ]] || return 1
      if [[ "${answer}" == "Autres fichiers…" ]]; then
         printf 'OTHER\n'
         return 0
      fi
      for idx in "${!labels[@]}"; do
         if [[ "${labels[$idx]}" == "${answer}" ]]; then
            printf '%s\n' "${paths[$idx]}"
            return 0
         fi
      done
      return 1
   fi

   # 4. kdialog: plain menu, same rows.
   if command -v kdialog >/dev/null 2>&1; then
      answer="$(kdialog --title "${default_label}" --menu \
         "Tables (tapez pour filtrer) :" \
         "${menu[@]}" other "Autres fichiers…" \
         2>/dev/null || true)"
      case "${answer}" in
         "" | cancel) return 1 ;;
         other)
            printf 'OTHER\n'
            return 0
            ;;
         *)
            if [[ "${answer}" =~ ^[0-9]+$ ]] && [[ -n "${paths[$answer]:-}" ]]; then
               printf '%s\n' "${paths[$answer]}"
               return 0
            fi
            return 1
            ;;
      esac
   fi

   return 2
}

# Tables from the folders added through the picker ("Ajouter un dossier").
# find prints the file name, the folder and the full path, so the loop below
# needs no fork per table (basename/dirname on a slow mount cost 25 s for a
# thousand tables).
collect_library_tables() {
   local folder fname dir full parent
   [[ -f "${TABLE_FOLDERS_FILE}" ]] || return 0
   while IFS= read -r folder; do
      [[ -n "${folder}" && -d "${folder}" ]] || continue
      while IFS=$'\t' read -r fname dir full; do
         [[ -n "${full}" ]] || continue
         parent="${dir##*/}"
         if [[ "${parent,,}" == *.vpz ]] || is_future_pinball_table "${full}"; then
            printf '%s / %s\t%s\n' "${parent}" "${fname}" "${full}"
         else
            printf '%s\t%s\n' "${fname}" "${full}"
         fi
      done < <(find "${folder}" -maxdepth 3 -type f \
         \( -iname '*.vpx' -o -iname '*.vpz' -o -iname '*.vpt' -o -iname '*.fpt' \) \
         ! -path '*/cache/*' -printf '%f\t%h\t%p\n' 2>/dev/null | sort -t$'\t' -k3)
   done < "${TABLE_FOLDERS_FILE}"
}

# Rows handed to the picker, kept between openings: rebuilding them costs
# seconds on a slow mount and nothing changes while a game runs. The files
# live in a per-run folder because the callers use $(...) subshells.
ROWS_CACHE_DIR="${TMPDIR:-/tmp}/vpinball-rows.$$"

# Size and date of the files the list is built from: when they move, the list
# has to be built again (folder added, table hidden, file opened through the
# dialog). Favorites only change the stars, which the picker reads itself.
rows_signature() {
   local file sig=""
   for file in "${RECENT_FILE}" "${TABLE_FOLDERS_FILE}" "${HIDDEN_FILE}"; do
      if [[ -f "${file}" ]]; then
         sig+="$(stat -c '%s %Y' "${file}" 2>/dev/null) "
      fi
   done
   printf '%s' "${sig}"
}

# Write the "label<TAB>path" lines of the list into the given file.
# Returns 3 when no table is known.
build_rows() {
   local out="$1"
   local label path display n i
   local -a all_labels=() all_paths=()
   local -A seen_path=() used_label=() hidden=()

   # Tables removed by the user ("Retirer") stay out of the list. The paths
   # are compared as written: find and the picker hand out the same strings,
   # and resolving them (readlink -f) costs 15 ms per table on a slow mount.
   if [[ -f "${HIDDEN_FILE}" ]]; then
      while IFS= read -r label; do
         [[ -n "${label}" ]] || continue
         hidden["${label}"]=1
      done < "${HIDDEN_FILE}"
   fi

   # Remembered tables first, then tables from the library folders.
   while IFS=$'\t' read -r label path; do
      [[ -n "${label}" && -n "${path}" ]] || continue
      all_labels+=("${label}")
      all_paths+=("${path}")
   done < <(list_recent_tables; collect_library_tables; collect_bundled_tables)

   ((${#all_paths[@]})) || return 3

   for i in "${!all_labels[@]}"; do
      path="${all_paths[$i]}"
      if [[ -n "${seen_path[${path}]:-}" || -n "${hidden[${path}]:-}" ]]; then
         continue
      fi
      seen_path["${path}"]=1

      # Same file name in two folders: keep the labels distinguishable.
      display="${all_labels[$i]}"
      n=2
      while [[ -n "${used_label[${display}]:-}" ]]; do
         display="${all_labels[$i]} (${n})"
         n=$((n + 1))
      done
      used_label["${display}"]=1

      printf '%s\t%s\n' "${display}" "${path}"
   done > "${out}"
   return 0
}

# Prints the rows file to hand to the picker, rebuilt only when the state
# files changed. After a game nothing changed, so the list comes back at once.
table_rows_file() {
   local sig cache_file rows_file tmp_file
   sig="$(rows_signature)"
   cache_file="${ROWS_CACHE_DIR}/signature"
   rows_file="${ROWS_CACHE_DIR}/rows.tsv"

   if [[ -s "${rows_file}" && -f "${cache_file}" ]]; then
      if [[ "$(cat "${cache_file}" 2>/dev/null)" == "${sig}" ]]; then
         printf '%s\n' "${rows_file}"
         return 0
      fi
   fi

   mkdir -p "${ROWS_CACHE_DIR}" 2>/dev/null || true
   tmp_file="${ROWS_CACHE_DIR}/rows.tmp"
   if ! build_rows "${tmp_file}"; then
      rm -f "${tmp_file}"
      return 3
   fi
   mv -f "${tmp_file}" "${rows_file}" 2>/dev/null || return 1
   printf '%s' "${sig}" > "${cache_file}" 2>/dev/null || true

   printf '%s\n' "${rows_file}"
   return 0
}

cleanup_rows_cache() {
   picker_hold_stop
   [[ -n "${ROWS_CACHE_DIR}" ]] && rm -rf "${ROWS_CACHE_DIR}"
   return 0
}

# A picker can be started while a table loads: its GTK start-up (~1 s, the
# Gtk typelib alone is 0.65 s) is then paid during the game, and the list
# appears as soon as the table closes. PICKER_HOLD_RC holds the answer of that
# picker until the next opening uses it.
PICKER_HOLD_PID=""
PICKER_HOLD_RC=""
PICKER_HOLD_TRIGGER=""
PICKER_HOLD_ANSWER=""

# Prints the cached rows file when it is still current, nothing otherwise.
# (No rebuild here: starting a table must not wait for a folder scan.)
rows_cache_if_current() {
   local sig
   [[ -n "${ROWS_CACHE_DIR}" && -s "${ROWS_CACHE_DIR}/rows.tsv" ]] || return 0
   [[ -f "${ROWS_CACHE_DIR}/signature" ]] || return 0
   sig="$(rows_signature)"
   if [[ "$(cat "${ROWS_CACHE_DIR}/signature" 2>/dev/null)" == "${sig}" ]]; then
      printf '%s\n' "${ROWS_CACHE_DIR}/rows.tsv"
   fi
   return 0
}

picker_hold_start() {
   local rows_file="$1" picker
   [[ -z "${PICKER_HOLD_PID}" ]] || return 0
   [[ -n "${rows_file}" && -s "${rows_file}" ]] || return 0
   command -v python3 >/dev/null 2>&1 || return 0
   picker="$(picker_script)" || return 0
   mkdir -p "${ROWS_CACHE_DIR}" 2>/dev/null || return 0

   PICKER_HOLD_TRIGGER="${ROWS_CACHE_DIR}/picker-show"
   PICKER_HOLD_ANSWER="${ROWS_CACHE_DIR}/picker-answer"
   rm -f "${PICKER_HOLD_TRIGGER}"
   : > "${PICKER_HOLD_ANSWER}" 2>/dev/null || return 0

   python3 "${picker}" --rows "${rows_file}" \
      --favorites "${FAVORITES_FILE}" --folders "${TABLE_FOLDERS_FILE}" \
      --hidden "${HIDDEN_FILE}" --memory "${MEMORY_DIR}" --sort "${SORT_FILE}" \
      --engine "${VPINBALL_BIN}" \
      --help-dialog "$(help_script || true)" --help-file "${HELP_PATH}" \
      --hold "${PICKER_HOLD_TRIGGER}" \
      > "${PICKER_HOLD_ANSWER}" 2>/dev/null &
   PICKER_HOLD_PID=$!
   return 0
}

# Tells the waiting picker which table was played and waits for its answer.
# Must run in the main shell: `wait` only knows its own children.
picker_hold_release() {
   local played="$1" rc=0
   [[ -n "${PICKER_HOLD_PID}" ]] || return 1
   if ! kill -0 "${PICKER_HOLD_PID}" 2>/dev/null; then
      PICKER_HOLD_PID=""
      return 1
   fi
   if ! printf 'play\t%s\n' "${played}" > "${PICKER_HOLD_TRIGGER}" 2>/dev/null; then
      picker_hold_stop
      return 1
   fi
   wait "${PICKER_HOLD_PID}" || rc=$?
   PICKER_HOLD_PID=""
   case "${rc}" in
      0 | 1 | 4) PICKER_HOLD_RC="${rc}" ;;
      *) PICKER_HOLD_RC="" ;; # crashed or GTK missing: open the list the usual way
   esac
   return 0
}

picker_hold_stop() {
   if [[ -n "${PICKER_HOLD_PID}" ]]; then
      kill "${PICKER_HOLD_PID}" 2>/dev/null
      wait "${PICKER_HOLD_PID}" 2>/dev/null
      PICKER_HOLD_PID=""
   fi
   return 0
}

# Prints selected path, "OTHER".
# Returns: 0 ok, 1 cancel/quit, 3 no table available.
pick_from_bundled() {
   local choice rows_file rc=0

   if [[ -n "${PICKER_HOLD_RC}" ]]; then
      # Picked up from the picker started during the game: the list is already
      # built and shown, only the answer is left.
      choice="$(cat "${PICKER_HOLD_ANSWER}" 2>/dev/null || true)"
      rc="${PICKER_HOLD_RC}"
   else
      rows_file="$(table_rows_file)" || return $?
      [[ -n "${rows_file}" ]] || return 3
      choice="$(pick_with_dialog "${rows_file}")" || rc=$?
   fi

   case "${rc}" in
      0)
         # A dialog that closes without a selection (zenity « Jouer » sur une
         # liste vide) must not reopen the list in a loop.
         if [[ -z "${choice}" ]]; then
            return 1
         fi
         printf '%s\n' "${choice}"
         return 0
         ;;
      2) return 1 ;; # no dialog backend
      4) return 4 ;; # "Éditeur" from the help window
      *) return 1 ;;
   esac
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
         --file-filter="Tables Visual/Future Pinball | *.vpx *.vpz *.vpt *.fpt *.VPX *.VPZ *.VPT *.FPT" \
         --file-filter="Tous les fichiers | *" \
         2>/dev/null || true)"
   elif command -v kdialog >/dev/null 2>&1; then
      file="$(kdialog --getopenfilename "${start_dir}" \
         "Tables Visual/Future Pinball (*.vpx *.vpz *.vpt *.fpt)|*.vpx *.vpz *.vpt *.fpt *.VPX *.VPZ *.VPT *.FPT" \
         2>/dev/null || true)"
   elif command -v yad >/dev/null 2>&1; then
      file="$(yad --file --filename="${start_dir}/" \
         --title="Choisir une table Visual Pinball" \
         --file-filter="Tables Visual/Future Pinball | *.vpx *.vpz *.vpt *.fpt" \
         2>/dev/null || true)"
   fi

   printf '%s\n' "${file}"
}

# Simple message box, falls back to the terminal when no dialog is available.
notify_user() {
   local title="$1" text="$2"
   if command -v zenity >/dev/null 2>&1; then
      zenity --warning --title="${title}" --width=560 --text="${text}" 2>/dev/null || true
   elif command -v kdialog >/dev/null 2>&1; then
      kdialog --title "${title}" --sorry "${text}" 2>/dev/null || true
   elif command -v yad >/dev/null 2>&1; then
      yad --title="${title}" --image=dialog-warning --text="${text}" \
         --button=OK:0 --width=560 2>/dev/null || true
   else
      printf '%s : %s\n' "${title}" "${text}" >&2
   fi
}

# Two-button question; returns 0 for the first answer.
ask_yes_no() {
   local title="$1" text="$2" yes="$3" no="$4" answer=""
   if command -v zenity >/dev/null 2>&1; then
      zenity --question --title="${title}" --width=560 --text="${text}" \
         --ok-label="${yes}" --cancel-label="${no}" 2>/dev/null && return 0
      return 1
   elif command -v kdialog >/dev/null 2>&1; then
      kdialog --title "${title}" --yesno "${text}" \
         --yes-label "${yes}" --no-label "${no}" 2>/dev/null && return 0
      return 1
   elif command -v yad >/dev/null 2>&1; then
      yad --title="${title}" --image=dialog-question --text="${text}" \
         --button="${no}:1" --button="${yes}:0" --width=560 2>/dev/null && return 0
      return 1
   fi
   printf '%s : %s [o/N] ' "${title}" "${text}" >&2
   read -r answer
   [[ "${answer}" == [oOyY]* ]]
}

# -------------------------------------------------------- ROM et scripts .vbs
# A table script names the ROM set it needs (cGameName = "rom") and loads its
# companion code with GetTextFile("...vbs"). A missing ROM set makes PinMAME
# crash the engine a second later (SIGSEGV in at91_execute); a missing .vbs
# leaves the table without part of its script, and it raises errors on every
# timer tick. Both are read in one pass over the table file, and the answer is
# cached per table, so a table is only read once.
ROM_CACHE_FILE="${STATE_DIR}/table-roms.tsv"

# Prints "<rom><TAB><scripts>" for a table: the ROM set (empty when the table
# does not drive PinMAME) and the .vbs files it loads, comma separated.
table_scan() {
   local table="$1" mtime cached hits line lower name rom="" scripts="" pinmame=0
   [[ -n "${table}" && -f "${table}" ]] || return 0
   mtime="$(stat -c %Y -- "${table}" 2>/dev/null || printf 0)"
   mkdir -p "${STATE_DIR}" 2>/dev/null || true

   if [[ -f "${ROM_CACHE_FILE}" ]]; then
      cached="$(awk -F'\t' -v p="${table}" -v m="${mtime}" \
         '$1 == p && $2 == m && NF >= 4 { print $3 "\t" $4; exit }' "${ROM_CACHE_FILE}" 2>/dev/null)"
      if [[ -n "${cached}" ]]; then
         printf '%s\n' "${cached}"
         return 0
      fi
   fi

   hits="$(LC_ALL=C grep -a -o -i -E \
      -e 'vpinmame\.controller|LoadVPM' \
      -e 'cGameName[[:space:]]*=[[:space:]]*"[A-Za-z0-9_]{1,40}"' \
      -e 'GetTextFile\("?[A-Za-z0-9_. -]{1,60}\.vbs"?\)' \
      -- "${table}" 2>/dev/null | head -200)"
   while IFS= read -r line; do
      [[ -n "${line}" ]] || continue
      lower="${line,,}"
      case "${lower}" in
         cgamename*)
            # Only tables that drive PinMAME: an EM table may reuse cGameName
            # for something else, and its "missing ROM" would be a false alarm.
            if [[ -n "${rom}" ]]; then
               continue
            fi
            name="${line#*\"}"
            rom="${name%%\"*}"
            ;;
         gettextfile*)
            name="${line#*\"}"
            name="${name%%\"*}"
            [[ -n "${name}" ]] || continue
            [[ ",${scripts}," == *",${name},"* ]] && continue
            scripts="${scripts}${scripts:+,}${name}"
            ;;
         *)
            pinmame=1
            ;;
      esac
   done <<< "${hits}"
   [[ ${pinmame} -eq 1 ]] || rom=""

   if [[ -f "${ROM_CACHE_FILE}" ]]; then
      grep -v -F -e "${table}"$'\t' -- "${ROM_CACHE_FILE}" > "${ROM_CACHE_FILE}.tmp" 2>/dev/null || true
      mv -f "${ROM_CACHE_FILE}.tmp" "${ROM_CACHE_FILE}" 2>/dev/null || true
   fi
   printf '%s\t%s\t%s\t%s\n' "${table}" "${mtime}" "${rom:--}" "${scripts}" >> "${ROM_CACHE_FILE}" 2>/dev/null || true
   printf '%s\t%s\n' "${rom}" "${scripts}"
   return 0
}

# Prints the folders the engine reads companion scripts from, table first.
script_search_dirs() {
   local table="$1" dir
   dir="$(dirname "${table}")"
   printf '%s\n' "${dir}" "${dir}/user" "${dir}/scripts" \
      "${APP_DIR}" "${APP_DIR}/user" "${APP_DIR}/scripts" "${APP_DIR}/tables" \
      "${STATE_DIR}/10.8" "${STATE_DIR}/10.8/user" "${STATE_DIR}/10.8/scripts"
}

# Prints the .vbs files a table loads but that are nowhere to be found, space
# separated; the engine matches names case insensitively, so do we.
missing_table_scripts() {
   local table="$1" list="$2" name dir entry found
   local -a dirs=() names=() missing=()
   [[ -n "${list}" ]] || return 0
   mapfile -t dirs < <(script_search_dirs "${table}")
   IFS=',' read -r -a names <<< "${list}"
   for name in "${names[@]}"; do
      [[ -n "${name}" ]] || continue
      found=0
      for dir in "${dirs[@]}"; do
         [[ -d "${dir}" ]] || continue
         if [[ -f "${dir}/${name}" ]]; then
            found=1
            break
         fi
         for entry in "${dir}"/*; do
            [[ "${entry,,}" == "${dir,,}/${name,,}" ]] || continue
            found=1
            break 2
         done
      done
      [[ ${found} -eq 1 ]] || missing+=("${name}")
   done
   ((${#missing[@]})) && printf '%s' "${missing[*]}"
   return 0
}

# Returns 0 when the ROM set is found where PinMAME looks for it.
rom_set_available() {
   local rom="$1" table="$2" dir table_dir
   local -a dirs=()
   [[ -n "${rom}" ]] || return 0
   table_dir="$(dirname "${table}")"
   [[ -n "${VPINBALL_PINMAME_ROMS:-}" ]] && dirs+=("${VPINBALL_PINMAME_ROMS}")
   dirs+=(
      "${PINMAME_HOME:-${HOME}/.pinmame}/roms"
      "${PINMAME_HOME:-${HOME}/.pinmame}"
      "${table_dir}/roms"
      "${table_dir}"
   )
   for dir in "${dirs[@]}"; do
      [[ -n "${dir}" && -d "${dir}" ]] || continue
      if [[ -f "${dir}/${rom}.zip" || -f "${dir}/${rom}.ZIP" ]]; then
         return 0
      fi
   done
   return 1
}

# A VPX/VPZ file is an OLE container: an interrupted copy or download is not a
# multiple of its sector size, and the engine then refuses it (or opens it
# empty, which is what made the assistant report on nothing).
container_looks_complete() {
   local path="$1" size sig shift
   [[ -f "${path}" ]] || return 0
   size="$(stat -c %s -- "${path}" 2>/dev/null)" || return 0
   [[ -n "${size}" ]] || return 0
   sig="$(head -c 8 -- "${path}" 2>/dev/null | od -An -tx1 | tr -d ' \n')"
   # Not an OLE container (JSON pack, Future Pinball file…): nothing to say
   [[ "${sig}" == "d0cf11e0a1b11ae1" ]] || return 0
   shift="$(od -An -tu1 -j30 -N2 -- "${path}" 2>/dev/null | awk '{print $1 + 256 * $2}')"
   [[ -n "${shift}" ]] || return 0
   (( shift >= 9 && shift <= 12 )) || return 0
   (( size % (1 << shift) == 0 ))
}

# Warn when a table picked from the file dialog is already known: same path in
# the list, or another copy with the same name and size (a likely duplicate).
warn_if_listed() {
   local path="$1" name size key p size_other listed=0
   local -a copies=()

   [[ -n "${path}" && -e "${path}" ]] || return 0
   size="$(stat -c %s -- "${path}" 2>/dev/null || printf '')"
   [[ -n "${size}" ]] || return 0
   name="$(basename "${path}")"
   key="$(readlink -f -- "${path}" 2>/dev/null || printf '%s' "${path}")"

   while IFS=$'\t' read -r _ p; do
      [[ -n "${p}" && -e "${p}" ]] || continue
      if [[ "$(readlink -f -- "${p}" 2>/dev/null || printf '%s' "${p}")" == "${key}" ]]; then
         listed=1
         continue
      fi
      [[ "$(basename "${p}")" == "${name}" ]] || continue
      size_other="$(stat -c %s -- "${p}" 2>/dev/null || printf '')"
      [[ "${size_other}" == "${size}" ]] || continue
      copies+=("${p}")
   done < <(list_recent_tables; collect_library_tables; collect_bundled_tables)

   if (( listed )); then
      notify_user "Visual Pinball X — table déjà dans la liste" \
         "« ${name} » figure déjà dans la liste des tables."$'\n\n'"${path}"
      return 0
   fi
   if (( ${#copies[@]} )); then
      local text="Doublon possible : une autre copie de « ${name} » "
      text+="(même nom, même taille) est déjà dans la liste :"
      local copy
      for copy in "${copies[@]:0:4}"; do
         text+=$'\n\n'"${copy}"
      done
      (( ${#copies[@]} > 4 )) && text+=$'\n\n'"… et $(( ${#copies[@]} - 4 )) autre(s)"
      notify_user "Visual Pinball X — doublon possible" "${text}"
   fi
   return 0
}

# Memory folder name for a table: stable hash of its absolute path.
memory_key() {
   printf '%s' "$1" | md5sum | cut -d' ' -f1
}

# Folder holding the values the table saved (SaveValue → user/VPReg.ini).
table_user_dir() {
   local dir
   dir="$(dirname "$1")"
   if [[ -f "${dir}/user/VPReg.ini" ]]; then
      printf '%s\n' "${dir}/user"
   fi
}

# Append a play session to the table memory and refresh the values backup.
record_game() {
   local table="$1" start="$2" end="$3" status="$4" path key dir user_dir
   [[ -n "${table}" && -e "${table}" ]] || return 0
   path="$(readlink -f -- "${table}" 2>/dev/null || printf '%s' "${table}")"
   key="$(memory_key "${path}")"
   dir="${MEMORY_DIR}/${key}"
   mkdir -p "${dir}" 2>/dev/null || return 0
   printf '%s\n' "${path}" > "${dir}/table.txt"
   printf '%s\t%s\t%s\n' "${end}" "$(( end - start ))" "${status}" >> "${dir}/games.tsv"
   user_dir="$(table_user_dir "${table}")"
   if [[ -n "${user_dir}" ]]; then
      cp -f "${user_dir}/VPReg.ini" "${dir}/VPReg.ini" 2>/dev/null || true
   fi
   return 0
}

# Future Pinball itself, used for .fpt tables. VPINBALL_FP_EXE overrides the
# search; otherwise the game is looked for in the table folder and in the
# folders above it, where it usually sits next to "Tables Future Pinball".
future_pinball_exe() {
   local table="$1" dir candidate
   local -a roots=()

   if [[ -n "${VPINBALL_FP_EXE:-}" && -f "${VPINBALL_FP_EXE}" ]]; then
      printf '%s\n' "${VPINBALL_FP_EXE}"
      return 0
   fi

   dir="$(dirname "${table}")"
   while :; do
      roots+=("${dir}")
      [[ "${dir}" != "/" && "${dir}" != "." ]] || break
      dir="$(dirname "${dir}")"
      (( ${#roots[@]} < 5 )) || break
   done

   for dir in "${roots[@]}"; do
      for candidate in \
         "${dir}/Future Pinball.exe" \
         "${dir}/Future Pinball/Future Pinball.exe" \
         "${dir}/FuturePinball/Future Pinball.exe" \
         "${dir}/FuturePinball/FuturePinball.exe"
      do
         if [[ -f "${candidate}" ]]; then
            printf '%s\n' "${candidate}"
            return 0
         fi
      done
   done
   return 1
}

# Runs a Future Pinball table through Wine: the Visual Pinball engine cannot
# read .fpt files. Returns the status of Future Pinball.
play_future_pinball() {
   local table="$1" exe wine_bin table_arg exe_dir
   if ! exe="$(future_pinball_exe "${table}")"; then
      notify_user "Table Future Pinball" \
         "Future Pinball n'a pas été trouvé pour cette table :\n\n${table}\n\nInstallez Future Pinball et indiquez son exécutable avec VPINBALL_FP_EXE=/chemin/Future Pinball.exe"
      return 1
   fi
   wine_bin="${VPINBALL_FP_WINE:-wine}"
   if ! command -v "${wine_bin}" >/dev/null 2>&1; then
      notify_user "Table Future Pinball" \
         "Wine est nécessaire pour lancer Future Pinball (« ${wine_bin} » introuvable)."
      return 1
   fi

   table_arg="${table}"
   if command -v winepath >/dev/null 2>&1; then
      table_arg="$(winepath -w "${table}" 2>/dev/null || printf '%s' "${table}")"
   fi
   exe_dir="$(dirname "${exe}")"
   # Future Pinball keeps its libraries next to its executable: start it from there.
   ( cd "${exe_dir}" && "${wine_bin}" "${exe}" /open "${table_arg}" /play )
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
   elif (( pick_rc == 4 )); then
      # « Éditeur » depuis le bouton Aide de la liste
      return 4
   else
      # Quitter / Annuler / Échap sur la liste → arrêter
      return 2
   fi

   # Keep tables opened from elsewhere in the list for next runs.
   if (( from_dialog )); then
      # Checked before remembering it, otherwise it would always match itself.
      warn_if_listed "${table}"
      remember_table "${table}"
      remember_table_dir "${table}"
   fi

   printf '%s\n' "${table}"
   return 0
}

# Wire local Windows data packs (PinMAME ROMs, PUPVideos) to the Linux plugin paths, so a table
# with a PUP pack works without running the setup script by hand. Silent, idempotent, best effort.
ensure_linux_bridges() {
   local helper
   for helper in \
      "${APP_DIR}/setup-linux-bridges.sh" \
      "${APP_DIR}/scripts/setup-linux-bridges.sh" \
      "${SCRIPT_DIR}/setup-linux-bridges.sh" \
      "${SCRIPT_DIR}/scripts/setup-linux-bridges.sh"
   do
      if [[ -f "${helper}" ]]; then
         bash "${helper}" --quiet >/dev/null 2>&1 || true
         return 0
      fi
   done
   return 0
}

trap cleanup_rows_cache EXIT

if [[ "${1:-}" == "-h" || "${1:-}" == "--help" ]]; then
   printf '%s\n' "${HELP_TEXT}"
   exit 0
fi

if [[ $# -ge 1 && -n "${1}" ]]; then
   if is_future_pinball_table "${1}"; then
      direct_rc=0
      play_future_pinball "${1}" || direct_rc=$?
      exit "${direct_rc}"
   fi
   exec "${VPINBALL_BIN}" -Play "$@"
fi

ensure_linux_bridges

# Aide : Quitter / Échap arrête ici, « Éditeur » lance l'éditeur.
help_rc=0
show_help || help_rc=$?
if (( help_rc == 10 )); then
   launch_editor
fi
if (( help_rc != 0 )); then
   exit 0
fi

# Boucle : après Échap en jeu, revenir au choix de table
while true; do
   TABLE=""
   rc=0
   TABLE="$(choose_table)" || rc=$?
   # The answer of a picker started during the previous game is consumed.
   PICKER_HOLD_RC=""

   if (( rc == 2 )); then
      # Quitter depuis la liste
      exit 0
   fi
   if (( rc == 4 )); then
      # « Éditeur » depuis le bouton Aide de la liste (remplace ce script)
      launch_editor
   fi
   if (( rc != 0 )) || [[ -z "${TABLE}" ]]; then
      # Annuler « Autres fichiers » → reposer la liste
      continue
   fi

   if is_future_pinball_table "${TABLE}"; then
      # Future Pinball (Wine) : le moteur VPX ne lit pas les .fpt et la copie
      # dans ~/.local/share casserait les dossiers attendus par le jeu.
      picker_hold_start "$(rows_cache_if_current)"
      GAME_START="$(date +%s)"
      GAME_STATUS=0
      play_future_pinball "${TABLE}" || GAME_STATUS=$?
      record_game "${TABLE}" "${GAME_START}" "$(date +%s)" "${GAME_STATUS}"
      picker_hold_release "${TABLE}" || true
      continue
   fi

   # Copie interrompue : le conteneur VPX n'est pas complet.
   if ! container_looks_complete "${TABLE}"; then
      message="Le fichier de la table n'est pas un conteneur VPX complet :

$(basename "${TABLE}")
$(stat -c %s -- "${TABLE}" 2>/dev/null) octets

La copie ou le téléchargement a été interrompu. Le moteur refusera la table
(ou l'ouvrira vide). Copiez-la de nouveau, ou lancez-la quand même."
      if ! ask_yes_no "Table incomplète" "${message}" \
         "Lancer quand même" "Retour à la liste"; then
         continue
      fi
   fi

   # Le scan lit une fois le fichier de la table : ROM demandée, scripts chargés.
   scan="$(table_scan "${TABLE}")"
   rom="$(printf '%s' "${scan}" | cut -f1)"
   vbs_list="$(printf '%s' "${scan}" | cut -f2)"

   # ROM PinMAME absente : l'émulation démarre sans elle et le moteur plante.
   if [[ -n "${rom}" ]] && ! rom_set_available "${rom}" "${TABLE}"; then
      roms_dir="${PINMAME_HOME:-${HOME}/.pinmame}/roms"
      message="La table demande le ROM « ${rom} » de PinMAME.

Il n'est pas dans ${roms_dir} : PinMAME démarre sans lui et le moteur plante
(SIGSEGV) une seconde après le lancement de la table.

Installez ${rom}.zip dans ${roms_dir}, ou changez cGameName dans le script
de la table pour un ROM que vous avez."
      if ! ask_yes_no "ROM PinMAME manquante" "${message}" \
         "Lancer quand même" "Retour à la liste"; then
         continue
      fi
   fi

   # Scripts compagnons absents : la table démarre sans une partie de son code
   # et relance la même erreur à chaque tick de timer.
   missing_scripts="$(missing_table_scripts "${TABLE}" "${vbs_list}")"
   if [[ -n "${missing_scripts}" ]]; then
      message="La table charge des scripts qui ne sont pas là :

${missing_scripts}

Ils vont dans le dossier de la table (« Scripts »), ou dans un dossier
scripts/ à côté d'elle. Le fichier .vpx seul ne suffit pas : ces .vbs sont
livrés avec la table, dans le même paquet.

Sans eux, la table démarre sans une partie de son code et affiche la même
erreur de script en boucle."
      if ! ask_yes_no "Scripts de la table manquants" "${message}" \
         "Lancer quand même" "Retour à la liste"; then
         continue
      fi
   fi

   TABLE="$(ensure_writable_table "${TABLE}")"
   # La liste suivante se prépare pendant la partie : son démarrage GTK est
   # payé pendant le chargement de la table, pas au retour.
   picker_hold_start "$(rows_cache_if_current)"
   # Ne pas utiliser exec : après la partie on revient ici
   GAME_START="$(date +%s)"
   GAME_STATUS=0
   "${VPINBALL_BIN}" -Play "${TABLE}" || GAME_STATUS=$?
   record_game "${TABLE}" "${GAME_START}" "$(date +%s)" "${GAME_STATUS}"
   picker_hold_release "${TABLE}" || true
done
