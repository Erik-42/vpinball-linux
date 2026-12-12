#!/usr/bin/env bash
# Build standalone IA Assistant CLI (no VPX / MsgPlugin).
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../../.." && pwd)"
OUT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)/iaassistant-cli"
CXX="${CXX:-g++}"

"$CXX" -std=c++20 -O2 -Wall -Wextra \
  -I"$ROOT/third-party/include" \
  -I"$ROOT/plugins/iaassistant" \
  "$ROOT/plugins/iaassistant/tools/iaassistant_cli.cpp" \
  "$ROOT/plugins/iaassistant/ai_client.cpp" \
  "$ROOT/plugins/iaassistant/table_analyzer.cpp" \
  -o "$OUT"

echo "OK: $OUT"
echo "Examples:"
echo "  $OUT analyze $ROOT/src/assets/exampleTable.vpz"
echo "  $OUT ask 'Say hello in one sentence'"
echo "  ollama serve   # then:"
echo "  IA_PROVIDER=local $OUT suggest $ROOT/src/assets/exampleTable.vpz"
