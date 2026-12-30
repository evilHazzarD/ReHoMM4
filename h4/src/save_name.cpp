#include "save_name.h"

#include <cerrno>
#include <cstring>
#include <ctime>
#include <sys/stat.h>

#include "runtime/hle/kernel32_state.h"
#include "runtime/runtime.h"

namespace recomp::gen {

void f_006EE9C0_lifted(Ctx& c);

namespace {

// GOG Complete (76223): t_dialog_save_game constructor, its only filename
// edit control, and the original text setter and save-name validation.
// Do not modify the load dialog, autosaves, or an already populated field.
constexpr uint32_t kSaveDialogVtable = 0x9876AC;
constexpr uint32_t kEditVtable = 0x9959AC;
constexpr uint32_t kFilenameEdit = 0x128;
constexpr uint32_t kEditTextLength = 0xE8;
constexpr uint32_t kStringAssign = 0x401D30;
constexpr uint32_t kStringTidy = 0x401CE0;
constexpr uint32_t kSetEditText = 0x886830;
constexpr uint32_t kValidateName = 0x6EF3A0;

std::string Timestamp() {
  const std::time_t now = std::time(nullptr);
  std::tm local{};
  if (now == std::time_t(-1)) return {};
#if defined(_WIN32)
  if (localtime_s(&local, &now)) return {};
#else
  if (!localtime_r(&now, &local)) return {};
#endif
  char stamp[16]{};
  if (std::strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", &local) != 15) return {};
  return stamp;
}

bool Missing(const std::string& guest) {
  // HostPath(kRead) covers the case-insensitive install/overlay mapping,
  // and is read-only. Treat any error other than missing as unavailable.
  const std::string host = HostPath(guest);
  struct stat info{};
  return stat(host.c_str(), &info) != 0 && errno == ENOENT;
}

bool Available(const std::string& name) {
  const std::string file = name + ".h4s";
  const std::string root = GuestGameDir() + "\\";
  // Saves may be found in games/ or directly beside it (legacy installs).
  return Missing(root + "games\\" + file) && Missing(root + file);
}

struct Scratch {
  gaddr base = g_proc->vm.Reserve(0, 0x1000);

  Scratch() {
    if (base && !g_proc->vm.Commit(base, 0x1000, Prot::RW)) {
      g_proc->vm.Release(base);
      base = 0;
    }
  }
  ~Scratch() {
    if (base) g_proc->vm.Release(base);
  }
  Scratch(const Scratch&) = delete;
  Scratch& operator=(const Scratch&) = delete;
};

}  // namespace

void f_006EE9C0(Ctx& c) {
  const uint32_t dialog = c.ecx;
  f_006EE9C0_lifted(c);
  if (!dialog || c.eax != dialog || Rd32(dialog) != kSaveDialogVtable) return;
  const uint32_t edit = Rd32(dialog + kFilenameEdit);
  if (!edit || Rd32(edit) != kEditVtable || Rd32(edit + kEditTextLength) != 0) return;

  const std::string name = h4::DefaultSaveName(Timestamp(), Available);
  if (name.empty()) return;
  Scratch scratch;
  if (!scratch.base) return;
  const gaddr str = scratch.base, text = scratch.base + 0x100;
  std::memset(GPtr(str), 0, 16);
  std::memcpy(GPtr(text), name.c_str(), name.size() + 1);

  // The text box owns a guest MSVC string; use the game's allocator-specific
  // methods exactly as for a selected filename. No manual guest pointer
  // replacement and no synthetic key events. Keep the ctor's return state.
  const Ctx saved = c;
  c.ecx = str;
  CallGuest(c, kStringAssign, {text, name.size()});
  c.ecx = edit;
  CallGuest(c, kSetEditText, {str});
  c.ecx = str;
  CallGuest(c, kStringTidy, {1});
  c.ecx = dialog;
  CallGuest(c, kValidateName, {edit});
  c = saved;
  // Saving still requires clicking Save; the native overwrite confirmation
  // and edit/selection/cancel behavior remain unchanged.
}

}  // namespace recomp::gen
