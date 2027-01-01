// Run with the pinned runtime headers and guest memory; no executable or game data.
// The lifted function and string::assign are synthetic, so this is not a gameplay test.
#undef NDEBUG
#include <cassert>
#include <cstdio>
#include <map>
#include <string>

#include "runtime/hle/kernel32_state.h"
#include "runtime/runtime.h"

using namespace recomp;

namespace {
constexpr uint32_t kResult = 0x20000, kStackTop = 0x1F000, kReturn = 0x431234;
constexpr uint32_t kArtifacts = 248;

// The artifacts the original table has no model for, though they can be rolled.
const std::map<uint32_t, std::string> kMissing = {
    {25, "artifacts.bows.bow_of_the_white_stag"},
    {125, "artifacts.bows.nomad_blackbow"},
    {232, "artifacts.cloaks.darkness"},
    {233, "artifacts.rings.light"},
    {234, "artifacts.armor.tiger_breastplate"},
    {235, "artifacts.helms.tiger"},
    {236, "artifacts.weapons.frost_hammer"},
    {237, "artifacts.armor.harmonic_chainmail"},
    {238, "artifacts.amulets.necklace_of_muses"},
    {239, "artifacts.miscellaneous.aiffe's_mandolin"},
    {240, "artifacts.amulets.necklace_of_balance"},
    {241, "artifacts.miscellaneous.flame_of_chaos"},
    {242, "artifacts.miscellaneous.ice_scales"},
    {243, "artifacts.miscellaneous.archmage's_hat"},
    {244, "artifacts.staves.disruption"},
    {245, "artifacts.boots.wayfaring"},
    {246, "artifacts.rings.flares"},
    {247, "artifacts.cloaks.angel_feather"},
};

bool original_has_name = false;
int lifted_calls = 0, assigns = 0;
std::string assigned;
Ctx expected{};
}  // namespace

namespace recomp {
Process* g_proc = nullptr;

uint64_t CallGuest(Ctx& c, gaddr address, std::initializer_list<uint64_t> args) {
  assert(address == 0x401D30 && args.size() == 2 && c.ecx == kResult);
  const uint32_t text = static_cast<uint32_t>(args.begin()[0]);
  const uint32_t size = static_cast<uint32_t>(args.begin()[1]);
  // The name is in the free part of the stack: above the callee's frame, below the caller's.
  assert(text >= c.esp && text + size <= expected.esp);
  assigned.assign(reinterpret_cast<const char*>(GPtr(text)), size);
  ++assigns;
  Wr32(kResult + 8, size);
  // What a callee may change.
  c.eax = c.ecx = c.edx = 0xBAD;
  return c.eax;
}

namespace gen {
void f_0042F930(Ctx&);
void f_0042F930_lifted(Ctx& c) {
  ++lifted_calls;
  assert(c.esp == kStackTop && Rd32(c.esp) == kReturn && Rd32(c.esp + 4) == kResult);
  Wr32(kResult + 8, original_has_name ? 7 : 0);
  c.eax = kResult;
  c.ecx = 0x11;
  c.edx = 0x22;
  c.esp += 4;  // cdecl: only the return address
  expected = c;
}
}  // namespace gen
}  // namespace recomp

int main() {
  Process process;
  g_proc = &process;
  assert(process.mem.Reserve(20));
  assert(process.mem.Commit(0x1E000, 0x3000, Prot::RW));

  for (const bool named : {false, true}) {
    original_has_name = named;
    for (uint32_t artifact = 0; artifact <= kArtifacts; ++artifact) {
      Wr32(kStackTop, kReturn);
      Wr32(kStackTop + 4, kResult);
      Wr32(kStackTop + 8, artifact);
      lifted_calls = assigns = 0;
      assigned.clear();
      Ctx c{};
      c.esp = kStackTop;
      c.ebx = 0x33;
      c.ebp = 0x44;
      c.esi = 0x55;
      c.edi = 0x66;
      gen::f_0042F930(c);

      // The original always runs, once; its own names are kept.
      assert(lifted_calls == 1);
      const auto missing = kMissing.find(artifact);
      const bool filled = !named && missing != kMissing.end();
      assert(assigns == (filled ? 1 : 0));
      if (filled) assert(assigned == missing->second);
      // It returns as the original does, and leaves the caller's frame alone.
      assert(c.eax == kResult && c.ecx == expected.ecx && c.edx == expected.edx);
      assert(c.esp == expected.esp && c.ebp == 0x44);
      assert(c.ebx == 0x33 && c.esi == 0x55 && c.edi == 0x66);
      assert(Rd32(kStackTop + 4) == kResult && Rd32(kStackTop + 8) == artifact);
    }
  }
  std::puts("artifact model hook: ok");
}
