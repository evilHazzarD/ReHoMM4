#!/usr/bin/env bash
# Synthetic save-dialog hook test, using real guest allocator/memory only.
# Run tools/prepare-x86recomp.sh first; no original game is needed.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
RUNTIME="$ROOT/third_party/x86recomp/src"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
mkdir "$TMP/saves"
c++ -std=c++20 -Wall -Wextra -pthread -I"$ROOT/h4/src" -I"$RUNTIME" \
  "$ROOT/tests/save_name/guest_hook.cpp" "$ROOT/h4/src/save_name.cpp" \
  "$RUNTIME/runtime/guest_memory.cpp" "$RUNTIME/runtime/guest_alloc.cpp" -o "$TMP/check"
"$TMP/check" "$TMP/saves"
