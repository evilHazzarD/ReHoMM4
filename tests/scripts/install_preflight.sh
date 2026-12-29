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
