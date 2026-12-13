#!/usr/bin/env bash
# Build standalone IA Assistant CLI (no VPX / MsgPlugin).
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
OUT="${HERE}/iaassistant-cli"
CXX="${CXX:-g++}"
CC="${CC:-cc}"
TMPDIR_CLI="$(mktemp -d)"
trap 'rm -rf "${TMPDIR_CLI}"' EXIT

# miniz is plain C: compile it with the C compiler, then link.
"${CC}" -O2 -I"${ROOT}/third-party/include" \
   -c "${ROOT}/third-party/include/miniz/miniz.c" -o "${TMPDIR_CLI}/miniz.o"

"${CXX}" -std=c++20 -O2 -Wall -Wextra \
  -I"${ROOT}/third-party/include" \
  -I"${ROOT}/plugins/iaassistant" \
  "${HERE}/iaassistant_cli.cpp" \
  "${ROOT}/plugins/iaassistant/ai_client.cpp" \
  "${ROOT}/plugins/iaassistant/http_util.cpp" \
  "${ROOT}/plugins/iaassistant/local_discovery.cpp" \
  "${ROOT}/plugins/iaassistant/report.cpp" \
  "${ROOT}/plugins/iaassistant/table_analyzer.cpp" \
  "${ROOT}/plugins/iaassistant/table_reader.cpp" \
  "${ROOT}/third-party/include/pole/pole.cpp" \
  "${TMPDIR_CLI}/miniz.o" \
  -o "${OUT}"

echo "OK: ${OUT}"
echo "Examples:"
echo "  ${OUT} dump \"${ROOT}/tables/Bumper (1977).vpx\""
echo "  ${OUT} analyze ${ROOT}/tables/exampleTable.vpz"
echo "  ollama serve   # then:"
echo "  ${OUT} profiles                        # profils configurés"
echo "  IA_PROFILE=local ${OUT} suggest \"${ROOT}/tables/Bumper (1977).vpx\""
echo "  IA_PROFILE=fcc ${OUT} ask \"Ping\"       # free-claude-code (127.0.0.1:8082)"
