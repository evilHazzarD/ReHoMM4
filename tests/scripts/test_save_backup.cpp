// Run in a disposable temp directory: c++ -std=c++17 tests/scripts/test_save_backup.cpp -o /tmp/test_save_backup
// /tmp/test_save_backup <new-test-directory>
#include "../../h4/src/save_backup.h"
#include <cassert>
#include <fstream>
#include <iostream>

namespace fs = std::filesystem;
static void Put(const fs::path& p, const std::string& text) { std::ofstream(p) << text; }
static std::string Read(const fs::path& p) {
  std::ifstream f(p);
  return std::string(std::istreambuf_iterator<char>(f), {});
}
static std::vector<fs::path> Generations(const fs::path& root) {
  std::vector<fs::path> paths;
  for (const auto& e : fs::directory_iterator(root / "save-backups"))
    if (e.path().filename().string().rfind("snapshot-", 0) == 0) paths.push_back(e.path());
  std::sort(paths.begin(), paths.end());
  return paths;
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
  assert(h4::SnapshotSavesBeforeStart(root, "0.5.8", &msg));
  const auto backup = Generations(root).back();
  assert(Read(backup / "install/Campaign.H4S") == "first");
  assert(Read(backup / "games/Save.h4s") == "second");
  assert(!fs::exists(backup / "install/NotASave.txt"));
  assert(h4::SnapshotSavesBeforeStart(root, "0.5.8", &msg));
  assert(Generations(root).size() == 1);  // unchanged version and contents
  assert(h4::SnapshotSavesBeforeStart(root, "0.5.9", &msg));
  assert(Generations(root).size() == 2);  // first run after update, even if saves unchanged
  fs::create_directory(root / "save-backups/user-archive");
  Put(root / "save-backups/user-archive/note.txt", "keep");
  for (int i = 0; i < 7; ++i) {
    Put(install / "Campaign.H4S", "updated" + std::to_string(i));
    assert(h4::SnapshotSavesBeforeStart(root, "0.5.9", &msg));
    assert(Generations(root).size() <= 5);
  }
  assert(Generations(root).size() == 5);
  assert(Read(Generations(root).front() / "install/Campaign.H4S") == "updated2");
  assert(Read(Generations(root).back() / "install/Campaign.H4S") == "updated6");
  assert(Read(root / "save-backups/user-archive/note.txt") == "keep");
  // An unrelated user directory is preserved, and a separate export location is usable.
  const auto mobile = root / "mobile-documents";
  fs::create_directory(mobile);
  assert(h4::SnapshotSavesBeforeStart(root, "0.5.9", &msg, mobile / "save-backups"));
  assert(Generations(mobile).size() == 1);
  assert(Read(Generations(mobile).back() / "install/Campaign.H4S") == "updated6");
  const auto before_failure = Generations(root);
  assert(!h4::SnapshotSavesBeforeStart(root, "../escape", &msg));
  fs::create_symlink(install / "Campaign.H4S", install / "Link.h4s");
  assert(!h4::SnapshotSavesBeforeStart(root, "0.6", &msg));
  assert(Generations(root) == before_failure);
  assert(!fs::exists(root / "save-backups/.pending"));
  assert(Read(install / "Campaign.H4S") == "updated6");
  fs::remove(install / "Link.h4s");
  fs::create_directory(root / "save-backups/.pending");
  Put(root / "save-backups/.pending/unfinished.txt", "recover");
  assert(!h4::SnapshotSavesBeforeStart(root, "0.6", &msg));
  assert(Read(root / "save-backups/.pending/unfinished.txt") == "recover");
  assert(Generations(root) == before_failure);
  std::cout << "PASS five generations, deduplication, update snapshot, file filtering, symlink rejection and interrupted backup preservation\n";
}
