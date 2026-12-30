// Run with the pinned runtime headers/allocator; no executable or real saves.
// Its guest calls are synthetic, so this is not a full gameplay test.
#include <cassert>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "runtime/hle/kernel32_state.h"
#include "runtime/runtime.h"

namespace fs = std::filesystem;
using namespace recomp;

namespace {
constexpr uint32_t dialog = 0x10000, edit = 0x20000;
std::string root, selected;
std::vector<gaddr> calls;
bool existing = false, wrong_class = false;
Ctx expected{};
}

// Deterministic local clock, set to UTC in main.
extern "C" std::time_t time(std::time_t* out) noexcept {
  constexpr std::time_t value = 1798596013;
  if (out) *out = value;
  return value;
}

namespace recomp {
Process* g_proc = nullptr;
const std::string& GuestGameDir() {
  static const std::string game = "C:\\Heroes4";
  return game;
}
std::string HostPath(const std::string& guest, PathAccess access) {
  assert(access == PathAccess::kRead);
  assert(guest.rfind(GuestGameDir() + "\\", 0) == 0);
  std::string path = guest.substr(GuestGameDir().size() + 1);
  for (auto& ch : path) if (ch == '\\') ch = '/';
  return root + "/" + path;
}
uint64_t CallGuest(Ctx& c, gaddr address, std::initializer_list<uint64_t> args) {
  calls.push_back(address);
  auto arg = args.begin();
  switch (address) {
    case 0x401D30:
      assert(args.size() == 2 && Rd32(c.ecx + 4) == 0);
      selected.assign(reinterpret_cast<const char*>(GPtr(arg[0])), arg[1]);
      Wr32(c.ecx + 8, static_cast<uint32_t>(selected.size()));
      break;
    case 0x886830:
      assert(args.size() == 1 && c.ecx == edit);
      assert(Rd32(arg[0] + 8) == selected.size());
      Wr32(edit + 0xE8, static_cast<uint32_t>(selected.size()));
      break;
    case 0x401CE0:
      assert(args.size() == 1 && arg[0] == 1);
      assert(Rd32(c.ecx + 8) == selected.size());
      break;
    case 0x6EF3A0:
      assert(args.size() == 1 && arg[0] == edit && c.ecx == dialog);
      assert(Rd32(edit + 0xE8) == selected.size());
      break;
    default: assert(false && "unexpected guest call");
  }
  c.eax = 0xBAD;
  c.edx = 0xBAD;
  c.eflags = 0xBAD;
  return c.eax;
}
namespace gen {
void f_006EE9C0(Ctx&);
void f_006EE9C0_lifted(Ctx& c) {
  assert(c.ecx == dialog);
  Wr32(dialog, wrong_class ? 0x1234 : 0x9876AC);
  Wr32(dialog + 0x128, edit);
  Wr32(edit, 0x9959AC);
  Wr32(edit + 0xE8, existing ? 12 : 0);
  c.eax = dialog;
  c.ecx = 7;
  c.edx = 8;
  c.esp += 8;
  c.eflags = 0x202;
  expected = c;
}
}  // namespace gen
}  // namespace recomp

int main(int argc, char** argv) {
  assert(argc == 2);
  root = argv[1];
  setenv("TZ", "UTC", 1);
  tzset();
  fs::create_directory(fs::path(root) / "games");
  std::ofstream(fs::path(root) / "games/Save-20261230-020013.h4s") << "first";
  std::ofstream(fs::path(root) / "Save-20261230-020013-2.h4s") << "second";

  Process process;
  g_proc = &process;
  assert(process.mem.Reserve(20));
  assert(process.mem.Commit(dialog, 0x1000, Prot::RW));
  assert(process.mem.Commit(edit, 0x1000, Prot::RW));
  process.vm.Init(&process.mem, 0x30000, 0x90000);

  auto open = [] {
    Ctx c{};
    c.ecx = dialog;
    c.esp = 0xF000;
    calls.clear();
    selected.clear();
    gen::f_006EE9C0(c);
    // Verify the injected code didn't alter the lifted ctor's return state.
    assert(c.eax == expected.eax && c.ecx == expected.ecx && c.edx == expected.edx);
    assert(c.esp == expected.esp && c.eflags == expected.eflags);
  };
  open();
  assert((calls == std::vector<gaddr>{0x401D30, 0x886830, 0x401CE0, 0x6EF3A0}));
  assert(selected == "Save-20261230-020013-3");
  assert(!process.mem.IsCommitted(0x30000));  // temporary guest storage released
  assert(fs::file_size(fs::path(root) / "games/Save-20261230-020013.h4s") == 5);
  assert(fs::file_size(fs::path(root) / "Save-20261230-020013-2.h4s") == 6);
  assert(!fs::exists(fs::path(root) / "games/Save-20261230-020013-3.h4s"));

  existing = true;
  open();
  assert(calls.empty() && Rd32(edit + 0xE8) == 12);
  existing = false;
  wrong_class = true;
  open();
  assert(calls.empty());
}
