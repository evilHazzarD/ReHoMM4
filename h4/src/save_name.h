#pragma once

#include <string>
#include <string_view>

namespace h4 {

// A short, portable name, without an extension: the game's own Save dialog
// adds .h4s. The timestamp is local time, and the predicate checks the
// active guest filesystem (not the process's host working directory).
template <typename Available>
std::string DefaultSaveName(std::string_view stamp, Available available) {
  if (stamp.size() != 15 || stamp[8] != '-') return {};
  for (std::size_t i = 0; i < stamp.size(); ++i)
    if (i != 8 && (stamp[i] < '0' || stamp[i] > '9')) return {};
  const std::string base = "Save-" + std::string(stamp);
  for (unsigned i = 1; i <= 999; ++i) {
    std::string name = base;
    if (i > 1) name += "-" + std::to_string(i);
    if (available(name)) return name;
  }
  return {};  // Keep the original empty field rather than suggest a conflict.
}

}  // namespace h4
