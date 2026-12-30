#!/usr/bin/env bash
# Synthetic fixtures: no game files, account data or installed saves are used.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
cat >"$TMP/test.cpp" <<'CPP'
#include "install/manifest.h"
#include <algorithm>
#include <cassert>
#include <cctype>
#include <fstream>
#include <string>
#include <vector>
using namespace h4::install;
int main(int argc, char** argv) {
  assert(argc == 2);
  const std::string path = std::string(argv[1]) + "/synthetic.exe";
  const ManifestFile expected{"heroes4.exe", 3, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"};
  auto r = InspectExecutable(path, expected);
  assert(!r.readable && !r.matches);
  assert(DescribeExecutable(r, expected).find("unknown") != std::string::npos);
  { std::ofstream out(path, std::ios::binary); out << "abc"; }
  r = InspectExecutable(path, expected);
  assert(r.readable && r.matches && r.size == 3 && r.sha256 == expected.sha256);
  assert(DescribeExecutable(r, expected).find("76223") != std::string::npos);
  { std::ofstream out(path, std::ios::binary); out << "abd"; }
  r = InspectExecutable(path, expected);
  assert(r.readable && !r.matches && r.size == 3 && r.sha256 != expected.sha256);
  std::string diagnostic = DescribeExecutable(r, expected);
  assert(diagnostic.find("unknown") != std::string::npos && diagnostic.find(r.sha256) != std::string::npos);
  assert(diagnostic.find(path) == std::string::npos);
  { std::ofstream out(path, std::ios::binary); out << "ab"; }
  r = InspectExecutable(path, expected);
  assert(r.readable && !r.matches && r.size == 2);
  assert(IdentifyExecutable(true, 3, expected.sha256, expected) == "en");
  assert(IdentifyExecutable(true, 2, expected.sha256, expected).empty());
  const std::pair<const char*, const char*> aliases[] = {
    {"b171788633a63c38e28016b379ae97e033c880d259a5103fd006adcfcd4e4c57", "de"},
    {"a6f8d14af6add9e630addd37df29a7803f074f88fbc58a744817ae860cfa5701", "fr"},
    {"6a3c699d2d3d6e96d8f6fdc9c17fde6e03126a3073d1b7a754cb51bd5b32a023", "it"},
    {"bfc9eb079fbc3c74c879a9e90486479970f2a7cd450a6adad31ca12372809e93", "es"},
  };
  for (const auto& [hash, lang] : aliases) {
    assert(IdentifyExecutable(true, 3, hash, expected) == lang);
    assert(IdentifyExecutable(false, 3, hash, expected).empty());
    std::string wrong = hash;
    wrong[0] = wrong[0] == '0' ? '1' : '0';
    assert(IdentifyExecutable(true, 3, wrong, expected).empty());
  }
  std::vector<std::string> have;
  for (const auto& m : Manifest()) {
    std::string p = m.path;
    std::transform(p.begin(), p.end(), p.begin(), [](unsigned char c) {
      return c == '/' ? '\\' : char(std::toupper(c));
    });
    have.push_back(p);
  }
  assert(MissingManifestFiles(have).empty());
  have.pop_back();
  have.erase(have.begin());
  const auto missing = MissingManifestFiles(have);
  assert(missing.size() == 2 && missing.front() == Manifest().front().path &&
         missing.back() == Manifest().back().path);
}
CPP
"${CXX:-c++}" -std=c++17 -Wall -Wextra -I"$ROOT/h4/src" \
  "$TMP/test.cpp" "$ROOT/h4/src/install/manifest.cpp" "$ROOT/h4/src/install/hash.cpp" -o "$TMP/test"
"$TMP/test" "$TMP"
echo "Installer preflight synthetic tests passed"
