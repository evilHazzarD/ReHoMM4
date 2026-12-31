#!/usr/bin/env bash
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
(cd "$TMP"; git apply --include=src/runtime/hle/touch_zoom.h "$ROOT/patches/x86recomp-zzzzzzzzzzzzzzzzz-touch-controls.patch")
(cd "$TMP"; git apply --include=src/runtime/hle/touch_confirm.h "$ROOT/patches/x86recomp-zzzzzzzzzzzzzzzzz-touch-controls.patch")
(cd "$TMP"; git apply --include=src/runtime/hle/touch_drag.h "$ROOT/patches/x86recomp-zzzzzzzzzzzzzzzzzz-touch-drag.patch")
(cd "$TMP"; git apply --include=src/runtime/hle/touch_drag.h "$ROOT/patches/x86recomp-zzzzzzzzzzzzzzzzzzz-touch-cancel.patch")
(cd "$TMP"; git apply --include=src/runtime/gfx/cpu_filter.h "$ROOT/patches/x86recomp-zzzzzzzzzzzzzzzzzzzzz-macos-present-cpu-filter.patch")
cat >"$TMP/test.cpp" <<'CPP'
#include "runtime/hle/touch_zoom.h"
#include "runtime/hle/touch_confirm.h"
#include "runtime/hle/touch_drag.h"
#include <vector>
#include <utility>
#include <tuple>
#include "touch_battlefield.h"
#include "renderer.h"
#include <cassert>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <string>
namespace h4 {
void ShowNotice(const std::string&, int) {}
const char* TrIn(const std::string&, const char* english) { return english; }
std::string TrIn(const std::string&, const char* english, std::initializer_list<std::string>) { return english; }
}
int main(int argc, char** argv) {
  using namespace recomp;
  assert(argc == 2);
  assert(TouchZoomLimit(nullptr) == 3 && TouchZoomLimit("") == 3 && TouchZoomLimit("bogus") == 3);
  assert(TouchZoomLimit("0") == 3 && TouchZoomLimit("5") == 3 && TouchZoomLimit("2x") == 3);
  for (int n = 1; n <= 4; ++n) {
    const float limit = TouchZoomLimit(std::to_string(n).c_str());
    assert(limit == n);
    assert(TouchPinchEnabled(limit) == (n > 1));
    assert(TouchZoomScale(100, limit) == n);
    assert(TouchZoomScale(.5f, limit) == 1);
    assert(TouchZoomScale(1.05f, limit) == 1);
    assert(TouchZoomScale(std::numeric_limits<float>::quiet_NaN(), limit) == 1);
  }
  unsetenv("H4_TOUCH_ZOOM_MAX");
  h4::LoadTouchZoom(argv[1]);
  assert(std::string(getenv("H4_TOUCH_ZOOM_MAX")) == "3");
  assert(h4::TouchZoomLabel(false) == "Pinch zoom: 3x");
  h4::NextTouchZoom();
  assert(h4::TouchZoomLabel(false) == "Pinch zoom: 4x (from the next start)");
  h4::NextTouchZoom();
  assert(h4::TouchZoomLabel(false) == "Pinch zoom: Off (from the next start)");
  assert(std::string(getenv("H4_TOUCH_ZOOM_MAX")) == "3");
  unsetenv("H4_TOUCH_ZOOM_MAX");  // simulate next start
  h4::LoadTouchZoom(argv[1]);
  assert(std::string(getenv("H4_TOUCH_ZOOM_MAX")) == "1");
  assert(h4::TouchZoomLabel(false) == "Pinch zoom: Off");
  setenv("H4_TOUCH_ZOOM_MAX", "2", 1);
  h4::LoadTouchZoom(argv[1]);
  assert(std::string(getenv("H4_TOUCH_ZOOM_MAX")) == "2");
  assert(h4::TouchZoomLabel(false).find("overridden in env") != std::string::npos);
  unsetenv("H4_CONFIRM_BATTLEFIELD");
  h4::LoadBattlefieldConfirmation(argv[1]);
  assert(std::string(getenv("H4_CONFIRM_BATTLEFIELD")) == "0");
  assert(h4::BattlefieldConfirmationLabel(false) == "Confirm battlefield actions: Off");
  h4::ToggleBattlefieldConfirmation();
  assert(h4::BattlefieldConfirmationLabel(false).find("Two taps (from the next start)") != std::string::npos);
  assert(std::string(getenv("H4_CONFIRM_BATTLEFIELD")) == "0");
  unsetenv("H4_CONFIRM_BATTLEFIELD");
  h4::LoadBattlefieldConfirmation(argv[1]);
  assert(std::string(getenv("H4_CONFIRM_BATTLEFIELD")) == "1");

  unsetenv("H4_TOUCH_DRAG_MODE");
  h4::LoadTouchDragMode(argv[1]);
  assert(std::string(getenv("H4_TOUCH_DRAG_MODE")) == "0");
  assert(h4::TouchDragModeLabel(false) == "Touch Drag Mode: Off");
  h4::ToggleTouchDragMode();
  assert(h4::TouchDragModeLabel(false) == "Touch Drag Mode: On (from the next start)");
  assert(std::string(getenv("H4_TOUCH_DRAG_MODE")) == "0");
  unsetenv("H4_TOUCH_DRAG_MODE");
  h4::LoadTouchDragMode(argv[1]);
  assert(std::string(getenv("H4_TOUCH_DRAG_MODE")) == "1");
  assert(h4::TouchDragModeLabel(false) == "Touch Drag Mode: On");
  h4::ToggleTouchDragMode();
  assert(h4::TouchDragModeLabel(false) == "Touch Drag Mode: Off (from the next start)");
  unsetenv("H4_TOUCH_DRAG_MODE");
  h4::LoadTouchDragMode(argv[1]);
  assert(std::string(getenv("H4_TOUCH_DRAG_MODE")) == "0");
  assert(h4::TouchDragModeLabel(false) == "Touch Drag Mode: Off");
  setenv("H4_TOUCH_DRAG_MODE", "0", 1);
  h4::LoadTouchDragMode(argv[1]);
  assert(h4::TouchDragModeLabel(false).find("overridden in env") != std::string::npos);
  assert(!TouchDragEnabled(nullptr) && !TouchDragEnabled("") && !TouchDragEnabled("true") &&
      !TouchDragEnabled("01") && !TouchDragEnabled("0") && TouchDragEnabled("1"));
  using B = TouchHeldButton;
  assert(TouchStationaryHold(false, false) == B::Right);
  assert(TouchStationaryHold(false, true) == B::Right);
  assert(TouchStationaryHold(true, false) == B::Left);
  assert(TouchStationaryHold(true, true) == B::Right);  // no bypass of battle confirmation
  TouchButtonLatch latch;
  std::vector<std::tuple<B,bool,bool>> events;
  auto emit = [&](B b, bool down, bool canceled) { events.emplace_back(b, down, canceled); };
  // Stationary drag -> drop. Repeated hold ticks/release/focus cancellation do not
  // duplicate a press or a release. The emitted button is identical on each edge.
  latch.Begin(TouchStationaryHold(true, false), emit);
  latch.Begin(B::Left, emit);
  latch.Release(emit);
  latch.Release(emit);
  assert((events == std::vector<std::tuple<B,bool,bool>>{{B::Left,true,false},{B::Left,false,false}}));
  events.clear();
  // Additional finger cancels a held drag; a two-finger info tap is right.
  latch.Begin(B::Left, emit);
  latch.Release(emit, true);
  latch.Begin(B::Right, emit);
  latch.Release(emit);
  assert((events == std::vector<std::tuple<B,bool,bool>>{{B::Left,true,false},{B::Left,false,true},{B::Right,true,false},{B::Right,false,false}}));
  events.clear();
  // Default right hold and focus/background cancellation; a new hold may start.
  latch.Begin(TouchStationaryHold(false, false), emit);
  latch.Release(emit, true);
  latch.Begin(B::Left, emit);
  latch.Release(emit);
  assert((events == std::vector<std::tuple<B,bool,bool>>{{B::Right,true,false},{B::Right,false,true},{B::Left,true,false},{B::Left,false,false}}));

  TouchActionConfirmation c;
  const TouchActionPoint a{42, 1, 100, 100, 50, 50}, nearby{42, 1, 104, 100, 52, 50};
  const TouchActionPoint different{42, 1, 130, 100, 65, 50};
  const TouchActionPoint overlay{0, 1, 100, 100, 50, 50}, otherWindow{42, 2, 100, 100, 50, 50};
  unsigned clicks = 0;
  auto tap = [&](TouchActionPoint p, uint64_t time) {
    c.Begin(p, time);
    auto displayed = c.Shown();
    if (c.Release(p, displayed, time + 10)) ++clicks;
  };
  tap(a, 100); assert(clicks == 0);  // first hover only
  tap(nearby, 200); assert(clicks == 1);  // confirmed original point
  tap(a, 300); tap(different, 400); assert(clicks == 1);  // different position previews again
  tap(different, 500); assert(clicks == 2);
  tap(a, 600); c.Cancel(); tap(a, 700); assert(clicks == 2);  // pinch, drag, right/layout change, other input
  c.Cancel(); tap(a, 800); tap(a, TouchActionConfirmation::kExpiresNs + 810); assert(clicks == 2);
  c.Cancel(); tap(a, 900); c.Begin(a, 1000);
  assert(!c.Release(overlay, overlay, 1010));  // dialog opened while tap was held
  tap(a, 1100); c.Begin(a, 1200);
  assert(!c.Release(otherWindow, otherWindow, 1210));
  c.Cancel(); tap(a, 1300); c.Begin(a, 1400);
  auto remapped = a; remapped.gx += 10;
  assert(!c.Release(a, remapped, 1410));  // mapping changed, never click
  c.Cancel(); tap(overlay, 1500); tap(overlay, 1600); assert(clicks == 2);

  using h4::TouchWindow; using K = h4::TouchWindowKind;
  TouchWindow field{3, K::Battlefield, 0, 0, 800, 600, true, {}};
  TouchWindow button{4, K::Other, 800, 0, 1024, 600, true, {}};
  TouchWindow battle{2, K::Combat, 0, 0, 1024, 600, true, {field, button}};
  TouchWindow adventure{5, K::Adventure, 0, 0, 1024, 600, true, {}};
  TouchWindow cursor{6, K::Decoration, 0, 0, 100, 100, true, {}};
  TouchWindow top{1, K::Other, 0, 0, 1024, 600, true, {adventure, battle, cursor}};
  assert(h4::TouchBattlefieldAt(top, 15, 15) == (uint64_t(2) << 32 | 3));
  assert(h4::TouchBattlefieldAt(top, 900, 20) == 0);  // UI button
  top.children.push_back({7, K::Other, 10, 10, 50, 50, true, {}});
  assert(h4::TouchBattlefieldAt(top, 15, 15) == 0);  // top-level overlay
  top.children.pop_back();
  top.children[1].children.push_back({8, K::Other, 10, 10, 50, 50, true, {}});
  assert(h4::TouchBattlefieldAt(top, 15, 15) == 0);  // ambiguous overlapping control
  top.children[1].children.pop_back();
  top.children[1].children.push_back({9, K::Modal, 900, 10, 1000, 50, true, {}});
  assert(h4::TouchBattlefieldAt(top, 15, 15) == 0);  // modal blocks even outside its rectangle
  top.children[1].children.pop_back();
  top.children[1].children[0].visible = false;
  assert(h4::TouchBattlefieldAt(top, 15, 15) == 0);  // hidden field

}
CPP
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror -I"$TMP/src" -I"$ROOT/h4/src" \
  "$TMP/test.cpp" "$ROOT/h4/src/renderer.cpp" -o "$TMP/test"
"$TMP/test" "$TMP"
echo "Touch zoom, confirmation, drag-hold cancellation, hierarchy and persistence tests passed"
python3 "$ROOT/tests/scripts/test_touch_cancel_menu.py"
