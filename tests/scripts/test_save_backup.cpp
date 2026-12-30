// Run in a disposable temp directory: c++ -std=c++17 tests/scripts/test_save_backup.cpp -o /tmp/test_save_backup
// /tmp/test_save_backup <new-test-directory>
#include "../../h4/src/save_backup.h"
#include <cassert>
#include <fstream>
#include <iostream>

namespace fs = std::filesystem;
static void Put(const fs::path& p, const char* text) { std::ofstream(p) << text; }
static std::string Read(const fs::path& p) {
  std::ifstream f(p);
  return std::string(std::istreambuf_iterator<char>(f), {});
}

int main(int argc, char** argv) {
  assert(argc == 2);
  const fs::path root = argv[1];
  assert(fs::create_directory(root));  // never use an existing directory
  const auto install = root / "data/h4/install";
  fs::create_directories(install / "Games");
  Put(install / "Campaign.H4S", "first");
  Put(install / "Games/Save.h4s", "second");
  Put(install / "NotASave.txt", "ignore");
  std::string msg;
  assert(h4::SnapshotSavesBeforeFirstRun(root, "0.5.8", &msg));
  const auto backup = root / "save-backups/before-0.5.8";
  assert(Read(backup / "install/Campaign.H4S") == "first");
  assert(Read(backup / "games/Save.h4s") == "second");
  assert(!fs::exists(backup / "install/NotASave.txt"));
  Put(install / "Campaign.H4S", "updated");
  assert(h4::SnapshotSavesBeforeFirstRun(root, "0.5.8", &msg));
  assert(Read(backup / "install/Campaign.H4S") == "first");  // never replace
  assert(h4::SnapshotSavesBeforeFirstRun(root, "0.5.9", &msg));
  assert(Read(root / "save-backups/before-0.5.9/install/Campaign.H4S") == "updated");
  assert(!h4::SnapshotSavesBeforeFirstRun(root, "../escape", &msg));
  fs::create_symlink(install / "Campaign.H4S", install / "Link.h4s");
  assert(!h4::SnapshotSavesBeforeFirstRun(root, "0.6", &msg));
  assert(!fs::exists(root / "save-backups/before-0.6"));
  assert(Read(install / "Campaign.H4S") == "updated");
  for (const auto& e : fs::directory_iterator(root / "save-backups"))
    assert(e.path().filename().string().find(".partial-") != 0);
  std::cout << "PASS desktop snapshot immutable generations, file filtering, symlink rejection and cleanup\n";
}
