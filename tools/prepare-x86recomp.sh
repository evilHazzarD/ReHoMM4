#!/usr/bin/env bash
# Stage the runtime sources shared by local and build-server targets.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
X="$ROOT/third_party/x86recomp"
URL=https://github.com/JTM-rootstorm/x86recomp.git
REVISION=1c90fe3a5dad37d0cca551fc9c8ab66a106ede1e

if [[ -f "$X/src/runtime/dispatch.cpp" ]]; then
  # Bring existing staging trees up to date without replacing local edits.
  # Drag mode changes context inside the earlier touch-controls patch. If its
  # complete reverse check succeeds, the predecessor is already incorporated.
  drag_patch="$ROOT/patches/x86recomp-zzzzzzzzzzzzzzzzzz-touch-drag.patch"
  cancel_patch="$ROOT/patches/x86recomp-zzzzzzzzzzzzzzzzzzz-touch-cancel.patch"
  present_patch="$ROOT/patches/x86recomp-zzzzzzzzzzzzzzzzzzzzz-macos-present-cpu-filter.patch"
  present_applied=false
  if git -C "$X" apply --reverse --check "$present_patch" 2>/dev/null; then present_applied=true; fi
  cancel_applied=false
  if git -C "$X" apply --reverse --check "$cancel_patch" 2>/dev/null; then cancel_applied=true; fi
  drag_applied=$cancel_applied
  if git -C "$X" apply --reverse --check "$drag_patch" 2>/dev/null; then drag_applied=true; fi
  for patch in "$ROOT"/patches/x86recomp-zzzzzzzzzzzzz-guest-message-pump.patch \
               "$ROOT"/patches/x86recomp-zzzzzzzzzzzzzz-android-crashes.patch \
               "$ROOT"/patches/x86recomp-zzzzzzzzzzzzzzz-pad-double-click.patch \
               "$ROOT"/patches/x86recomp-zzzzzzzzzzzzzzzz-windows-arm64.patch \
               "$ROOT"/patches/x86recomp-zzzzzzzzzzzzzzzzz-touch-controls.patch \
               "$ROOT"/patches/x86recomp-zzzzzzzzzzzzzzzzzz-safe-mode.patch \
               "$ROOT"/patches/x86recomp-zzzzzzzzzzzzzzzzzz-touch-drag.patch \
               "$cancel_patch" \
               "$ROOT/patches/x86recomp-zzzzzzzzzzzzzzzzzzzz-russian-autosave-path.patch" \
               "$present_patch"; do
    # The Metal fix intentionally changes the Android-crashes patch's GPU hunk.
    # Its reverse check proves the newer GPU transaction is installed; verify
    # the remaining Android hunks independently rather than reapplying them.
    if [[ $present_applied == true && $patch == *-android-crashes.patch ]]; then
      git -C "$X" apply --reverse --check --exclude=src/runtime/gfx/gpu_device.cpp "$patch"
      continue
    fi
    if [[ $drag_applied == true && $patch == *-touch-controls.patch ]]; then continue; fi
    if [[ $cancel_applied == true && $patch == *-touch-drag.patch ]]; then continue; fi
    if ! git -C "$X" apply --reverse --check "$patch" 2>/dev/null; then
      git -C "$X" apply "$patch"
    fi
  done
  exit 0
fi
git clone -q "$URL" "$X"
git -C "$X" checkout -q "$REVISION"
git -C "$X" apply "$ROOT/patches/x86recomp-h4.patch"
for patch in "$ROOT"/patches/x86recomp-*.patch; do
  [[ "$patch" == */x86recomp-h4.patch ]] || git -C "$X" apply "$patch"
done
