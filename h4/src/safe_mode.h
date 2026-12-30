// Startup-only CPU renderer selection. No save/settings file is changed here.
#pragma once
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>

namespace h4::safe_mode {
constexpr std::string_view kStartupFailure = "rehomm4: confirmed GPU startup device creation failure v1";

// Read only a bounded tail of a regular prior log. An exact runtime marker is
// the only automatic recovery trigger; crashes/hangs and arbitrary gfx errors
// are deliberately not inferred from a missing success marker.
inline bool PreviousGpuStartupFailure(const std::filesystem::path& log, bool rotation_succeeded) {
  namespace fs = std::filesystem;
  if (!rotation_succeeded) return false;
  std::error_code ec;
  if (fs::symlink_status(log, ec).type() != fs::file_type::regular || ec) return false;
  std::ifstream in(log, std::ios::binary);
  if (!in) return false;
  in.seekg(0, std::ios::end);
  const auto size = in.tellg();
  if (size < 0) return false;
  constexpr std::streamoff limit = 64 * 1024;
  const auto offset = size > limit ? std::streamoff(size) - limit : 0;
  in.seekg(offset);
  std::string tail(static_cast<size_t>(std::streamoff(size) - offset), '\0');
  if (!in.read(tail.data(), static_cast<std::streamsize>(tail.size()))) return false;
  // Do not match the incomplete first line of a truncated tail.
  size_t start = offset ? tail.find('\n') : 0;
  if (start == std::string::npos) return false;
  if (offset) ++start;
  bool marked = false;
  while (start < tail.size()) {
    size_t end = tail.find('\n', start);
    if (end == std::string::npos) break;  // runtime writes a full line
    std::string_view line(tail.data() + start, end - start);
    if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
    if (line == kStartupFailure) marked = true;
    if (marked && line == "FATAL: cannot create the graphics device") return true;
    start = end + 1;
  }
  return false;
}

inline bool MarkerRequested(const std::filesystem::path& path) {
  std::error_code ec;
  return std::filesystem::symlink_status(path, ec).type() == std::filesystem::file_type::regular && !ec;
}

// App flag must not consume arguments after "--" (they belong to the game).
inline bool ConsumeLaunchFlag(int& argc, char** argv) {
  bool requested = false;
  for (int i = 1; i < argc && std::strcmp(argv[i], "--") != 0; ++i) {
    if (std::strcmp(argv[i], "--safe-mode") != 0) continue;
    requested = true;
    for (int j = i; j < argc; ++j) argv[j] = argv[j + 1];
    --argc;
    --i;
  }
  return requested;
}

enum class Reason { Environment, Manual, SavedCpu, PriorGpuFailure, AutoCpu, DefaultGpu };
inline Reason Select(const char* override_gfx, bool manual, std::string_view saved,
                     bool auto_cpu, bool prior_failed) {
  // Any explicitly supplied H4_GFX is respected, including an invalid value;
  // the runtime will diagnose that value rather than silently changing it.
  if (override_gfx) return Reason::Environment;
  if (manual) return Reason::Manual;
  if (saved == "soft") return Reason::SavedCpu;
  if (saved == "gpu") return Reason::DefaultGpu;
  if (prior_failed && !auto_cpu) return Reason::PriorGpuFailure;
  return auto_cpu ? Reason::AutoCpu : Reason::DefaultGpu;
}
inline bool RequestsCpu(Reason reason) {
  return reason == Reason::Manual || reason == Reason::SavedCpu ||
         reason == Reason::PriorGpuFailure || reason == Reason::AutoCpu;
}
}
