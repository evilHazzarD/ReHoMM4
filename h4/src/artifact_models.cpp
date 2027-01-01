// Models of artifacts the game cannot name. 0x42F930 turns an artifact's number into the name of
// its model on the map ("artifacts.rings.light"), but 18 numbers that can be rolled for a random
// artifact are missing from its table: two bows, and the sixteen of The Gathering Storm. It gives
// an empty name for them, the model is looked up as null, and 0x411A5F reads through it: starting
// the map ends the program. Their models are in the game's data (adv_object.<name>.h4d says which
// number it is for), so the missing names are given here.

#include <cstdint>
#include <cstring>
#include <string_view>

#include "runtime/runtime.h"

namespace recomp::gen {

void f_0042F930_lifted(::recomp::Ctx& c);

namespace {

constexpr uint32_t kStringAssign = 0x401D30;  // string::assign(const char*, size), thiscall

std::string_view MissingModel(uint32_t artifact) {
  switch (artifact) {
    case 25: return "artifacts.bows.bow_of_the_white_stag";
    case 125: return "artifacts.bows.nomad_blackbow";
    case 232: return "artifacts.cloaks.darkness";
    case 233: return "artifacts.rings.light";
    case 234: return "artifacts.armor.tiger_breastplate";
    case 235: return "artifacts.helms.tiger";
    case 236: return "artifacts.weapons.frost_hammer";
    case 237: return "artifacts.armor.harmonic_chainmail";
    case 238: return "artifacts.amulets.necklace_of_muses";
    case 239: return "artifacts.miscellaneous.aiffe's_mandolin";
    case 240: return "artifacts.amulets.necklace_of_balance";
    case 241: return "artifacts.miscellaneous.flame_of_chaos";
    case 242: return "artifacts.miscellaneous.ice_scales";
    case 243: return "artifacts.miscellaneous.archmage's_hat";
    case 244: return "artifacts.staves.disruption";
    case 245: return "artifacts.boots.wayfaring";
    case 246: return "artifacts.rings.flares";
    case 247: return "artifacts.cloaks.angel_feather";
    default: return {};
  }
}

}  // namespace

// artifact_model(string* result, int artifact), cdecl -> result (its size at +8).
void f_0042F930(::recomp::Ctx& c) {
  const uint32_t artifact = Rd32(c.esp + 8);
  f_0042F930_lifted(c);
  const uint32_t result = c.eax;
  const std::string_view model = MissingModel(artifact);
  if (model.empty() || Rd32(result + 8)) return;

  const uint32_t ecx = c.ecx, edx = c.edx, esp = c.esp;
  c.esp -= 64;  // room for the name on the game's stack: the longest is 40 characters
  const uint32_t text = c.esp;
  std::memcpy(GPtr(text), model.data(), model.size());
  c.ecx = result;
  CallGuest(c, kStringAssign, {text, uint32_t(model.size())});
  c.eax = result;
  c.ecx = ecx;
  c.edx = edx;
  c.esp = esp;
}

}  // namespace recomp::gen
