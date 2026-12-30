#include "runtime/hle/autosave_path.h"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <iostream>

namespace fs = std::filesystem;
using namespace recomp::autosave_path;
int main(int argc, char** argv) {
  assert(argc == 2);
  const fs::path games = fs::path(argv[1]) / "Games";
  fs::create_directories(games);
  assert(IsGamesDirectory(games.string()));
  assert(IsGamesDirectory("C:\\Heroes4\\GAMES"));
  assert(!IsGamesDirectory("C:\\Heroes4\\minigames"));
  const auto dir = games.string();
  const auto& current = kRussianNames[0];
  const auto& previous = kRussianNames[1];
  for (const auto& pair : kRussianNames) {
    assert(ForHost(dir, pair.guest) == pair.host);
    assert(ForGuest(dir, pair.host) == pair.guest);
    assert(ForGuest(dir, pair.decomposed) == pair.guest);
    assert(ForHost("Data", pair.guest) == pair.guest);
    assert(ForGuest("Data", pair.host) == pair.host);
    assert(ForHost(dir, pair.host) == pair.host);  // UTF-8 itself is not transformed
  }
  for (std::string name : {"Save-20261230.h4s", "This Turn.h4s", "Last Turn.h4s", "other.h4c", "\xc9.h4s"}) {
    assert(ForHost(dir, name) == name);
    assert(ForGuest(dir, name) == name);
  }
  const fs::path here = games / ForHost(dir, current.guest);
  const fs::path last = games / ForHost(dir, previous.guest);
  { std::ofstream out(here, std::ios::binary); out << "first"; assert(out.good()); }
  fs::rename(here, last);
  { std::ofstream out(here, std::ios::binary); out << "second"; assert(out.good()); }
  unsigned found = 0;
  for (const auto& e : fs::directory_iterator(games)) {
    auto guest = ForGuest(dir, e.path().filename().string());
    assert(guest == current.guest || guest == previous.guest);
    std::ifstream in(games / ForHost(dir, guest), std::ios::binary);
    const std::string bytes((std::istreambuf_iterator<char>(in)), {});
    assert(bytes == (guest == current.guest ? "second" : "first"));
    ++found;
  }
  assert(found == 2);
  assert(fs::remove(last));
  assert(fs::exists(here));
  std::cout << "Russian autosave path create/rotate/list/reopen/delete and scope: PASS\n";
}
