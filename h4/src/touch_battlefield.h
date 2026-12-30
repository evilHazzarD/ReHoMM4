#pragma once
#include <cstdint>
#include <vector>

namespace h4 {
enum class TouchWindowKind { Other, Combat, Battlefield, Adventure, Decoration, Modal };
struct TouchWindow {
  uint32_t id = 0;
  TouchWindowKind kind = TouchWindowKind::Other;
  int l = 0, t = 0, r = 0, b = 0;
  bool visible = false;
  std::vector<TouchWindow> children;
  bool Contains(int x, int y) const { return x >= l && x < r && y >= t && y < b; }
};
inline bool TouchModalVisible(const TouchWindow& w) {
  if (!w.visible || w.kind == TouchWindowKind::Decoration) return false;
  if (w.kind == TouchWindowKind::Modal) return true;
  for (const auto& c : w.children) if (TouchModalVisible(c)) return true;
  return false;
}
// Child z-order is not assumed: ambiguous overlapping hits are not classified as a battlefield.
inline const TouchWindow* TouchUniqueLeaf(const TouchWindow& w, int x, int y) {
  if (!w.visible || !w.Contains(x, y)) return nullptr;
  const TouchWindow* child = nullptr;
  for (const auto& c : w.children) {
    if (!c.visible || c.kind == TouchWindowKind::Decoration || !c.Contains(x, y)) continue;
    if (child) return nullptr;
    child = &c;
  }
  return child ? TouchUniqueLeaf(*child, x, y) : &w;
}
inline uint64_t TouchBattlefieldAt(const TouchWindow& top, int x, int y) {
  const TouchWindow* combat = nullptr;
  for (const auto& c : top.children) {
    if (!c.visible || c.kind == TouchWindowKind::Decoration || c.kind == TouchWindowKind::Adventure) continue;
    // Any other visible top-level window may be a modal over combat.
    if (c.kind != TouchWindowKind::Combat || combat) return 0;
    combat = &c;
  }
  if (!combat || TouchModalVisible(*combat)) return 0;
  const TouchWindow* leaf = TouchUniqueLeaf(*combat, x, y);
  if (!leaf || leaf->kind != TouchWindowKind::Battlefield) return 0;
  return uint64_t(combat->id) << 32 | leaf->id;
}
}  // namespace h4
