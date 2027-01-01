#!/usr/bin/env bash
# Synthetic test of the artifact model hook, using real guest memory only.
# Run tools/prepare-x86recomp.sh first; no original game is needed.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
RUNTIME="$ROOT/third_party/x86recomp/src"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
c++ -std=c++20 -Wall -Wextra -pthread -I"$RUNTIME" \
  "$ROOT/tests/artifact_models/guest_hook.cpp" "$ROOT/h4/src/artifact_models.cpp" \
  "$RUNTIME/runtime/guest_memory.cpp" "$RUNTIME/runtime/guest_alloc.cpp" -o "$TMP/check"
"$TMP/check"
