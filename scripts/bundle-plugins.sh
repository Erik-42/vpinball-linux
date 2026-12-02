#!/usr/bin/env bash
# Copy runtime plugin payloads (plugin.cfg + .so + data) into a destination plugins/ folder.
# Usage: bundle-plugins.sh <dest_plugins_dir> [plugins_src_dir]
# Excludes C/C++ sources; keeps libs, cfg, and plugin data folders.

set -euo pipefail

DEST="${1:?destination plugins dir required}"
SRC="${2:-}"

if [[ -z "${SRC}" ]]; then
   ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
   SRC="${ROOT}/plugins"
fi

if [[ ! -d "${SRC}" ]]; then
   echo "bundle-plugins: source introuvable: ${SRC}" >&2
   return 1 2>/dev/null || exit 1
fi

mkdir -p "${DEST}"

copied=0
shopt -s nullglob
# Windows-only / non-Linux plugin trees (no Linux .so, or EXE/DLL packs)
SKIP_NAMES='|plugins|PinUPSystem|VPinMAME|XDMD|VPinball99_PhysMod5_Updated.exe|'

for plugin_dir in "${SRC}"/*/; do
   name="$(basename "${plugin_dir}")"
   # Nested API headers + Windows-only packs — not loadable Linux plugins
   [[ "${SKIP_NAMES}" == *"|${name}|"* ]] && continue
   [[ -f "${plugin_dir}plugin.cfg" ]] || continue

   maps=("${plugin_dir}"plugin-*.so)
   if ((${#maps[@]} == 0)); then
      echo "bundle-plugins: skip ${name} (pas de plugin-*.so)"
      continue
   fi

   if command -v rsync >/dev/null 2>&1; then
      rsync -a \
         --exclude '*.cpp' \
         --exclude '*.cxx' \
         --exclude '*.cc' \
         --exclude '*.c' \
         --exclude '*.h' \
         --exclude '*.hpp' \
         --exclude '*.hh' \
         --exclude '*.md' \
         --exclude 'CMakeLists*' \
         --exclude '.git*' \
         --exclude '*.pdb' \
         --exclude '*.exp' \
         --exclude '*.lib' \
         --exclude '*.dll' \
         --exclude '*.dylib' \
         "${plugin_dir}" "${DEST}/${name}/"
   else
      mkdir -p "${DEST}/${name}"
      cp -a "${plugin_dir}." "${DEST}/${name}/"
      find "${DEST}/${name}" -type f \( \
         -name '*.cpp' -o -name '*.cxx' -o -name '*.cc' -o -name '*.c' \
         -o -name '*.h' -o -name '*.hpp' -o -name '*.hh' -o -name '*.md' \
         -o -name 'CMakeLists*' -o -name '*.pdb' -o -name '*.dll' -o -name '*.dylib' \
         \) -delete 2>/dev/null || true
   fi
   copied=$((copied + 1))
done
shopt -u nullglob

echo "bundle-plugins: ${copied} plugin(s) -> ${DEST}"
