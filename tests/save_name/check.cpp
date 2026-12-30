#include "save_name.h"

#include <cassert>
#include <set>
#include <string>

int main() {
  const std::string stamp = "20261230-020013";
  std::set<std::string> used;
  auto available = [&](const std::string& name) { return !used.count(name); };
  assert(h4::DefaultSaveName(stamp, available) == "Save-20261230-020013");
  used.insert("Save-20261230-020013");
  used.insert("Save-20261230-020013-2");
  assert(h4::DefaultSaveName(stamp, available) == "Save-20261230-020013-3");
  assert(h4::DefaultSaveName("20261230-020014", available) == "Save-20261230-020014");
  unsigned calls = 0;
  assert(h4::DefaultSaveName(stamp, [&](const std::string&) { ++calls; return false; }).empty());
  assert(calls == 999);
  assert(h4::DefaultSaveName("", available).empty());
  assert(h4::DefaultSaveName("20261230:020013", available).empty());
  assert(h4::DefaultSaveName("20261230-02/013", available).empty());
  assert(h4::DefaultSaveName("20261230-020013", [&](const std::string& name) {
    return name == "Save-20261230-020013-999";
  }) == "Save-20261230-020013-999");
}
