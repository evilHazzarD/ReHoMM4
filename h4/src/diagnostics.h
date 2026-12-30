// A deliberately lossy local diagnostics summary. Never copy raw log message text,
// file names, stack addresses, register dumps, device identifiers, or environment values.
#pragma once
#include <array>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <type_traits>

namespace h4 {
namespace diagnostics {
namespace fs = std::filesystem;
inline std::string player_dir;
inline void SetPlayerDir(const std::string& path) { player_dir = path; }

struct Summary {
  std::array<unsigned, 6> counts{};
  const char* renderer = "unknown";
  void Scan(std::string_view bytes) {
    constexpr std::array<std::string_view, 6> markers = {
        "FATAL:", "C0000005", "invalid pthread_t", "Couldn't find matching render driver",
        "Illegal byte sequence", "SDL_CreateGPUDevice:"};
    while (!bytes.empty()) {
      const auto n = bytes.find('\n');
      const auto line = bytes.substr(0, n);
      for (size_t i = 0; i < markers.size(); ++i)
        if (line.find(markers[i]) != std::string_view::npos) ++counts[i];
      if (line.substr(0, 17) == "h4: renderer CPU ") renderer = "CPU";
      if (line.substr(0, 17) == "h4: renderer GPU ") renderer = "GPU";
      if (n == std::string_view::npos) break;
      bytes.remove_prefix(n + 1);
    }
  }
  std::string Text() const {
    constexpr std::array<const char*, 6> names = {
        "fatal", "access violation", "thread", "renderer unavailable",
        "filename encoding", "GPU device"};
    std::string out;
    for (size_t i = 0; i < names.size(); ++i)
      if (counts[i]) {
        if (!out.empty()) out += ", ";
        out += std::string(names[i]) + "=" + std::to_string(counts[i]);
      }
    return out.empty() ? "no recognized markers" : out;
  }
};

// Only direct, non-symlink children under the known player directory are read.
// The caller supplies fixed components, never paths derived from logs.
inline fs::path RootPath(const std::string& root) {
#if defined(_WIN32) && defined(__cpp_char8_t)
  return fs::path(std::u8string(root.begin(), root.end()));
#elif defined(_WIN32)
  return fs::u8path(root);
#else
  return fs::path(root);
#endif
}
inline bool Plain(const fs::path& path, fs::file_type type) {
  std::error_code ec;
  return fs::symlink_status(path, ec).type() == type && !ec;
}
inline bool Read(const fs::path& path, Summary& summary, bool tail) {
  if (!Plain(path, fs::file_type::regular)) return false;
  std::ifstream in(path, std::ios::binary);
  if (!in) return false;
  constexpr std::streamoff limit = 128 * 1024;
  if (tail) {
    in.seekg(0, std::ios::end);
    const std::streamoff size = in.tellg();
    if (size < 0) return false;
    if (size > limit) {
      // Preserve the startup renderer marker even after a verbose session.
      in.seekg(0);
      std::string first(16 * 1024, '\0');
      in.read(first.data(), static_cast<std::streamsize>(first.size()));
      first.resize(static_cast<size_t>(in.gcount()));
      Summary startup;
      startup.Scan(first);
      summary.renderer = startup.renderer;
      in.clear();
    }
    in.seekg(size > limit ? size - limit : std::streamoff(0));
  }
  std::string bytes(static_cast<size_t>(limit), '\0');
  in.read(bytes.data(), limit);
  bytes.resize(static_cast<size_t>(in.gcount()));
  summary.Scan(bytes);
  return true;
}

inline bool CrashName(const fs::path& file) {
  std::string name;
  const auto filename = file.filename();
  for (auto ch : filename.native()) {
    if (static_cast<std::make_unsigned_t<decltype(ch)>>(ch) > 127) return false;
    name += static_cast<char>(ch);
  }
  if (name.size() < 12 || name.substr(0, 6) != "crash-" ||
      name.substr(name.size() - 4) != ".txt") return false;
  for (size_t i = 6; i < name.size() - 4; ++i)
    if ((name[i] < '0' || name[i] > '9') && name[i] != '-') return false;
  return true;
}

inline std::string Report(const std::string& root, const char* version, const char* platform) {
  // version and platform are compile-time application values, not user/device supplied.
  std::string out = std::string("ReHoMM4 ") + version + "\nPlatform: " + platform;
  Summary current, previous, crash;
  bool have_current = false, have_previous = false, have_crash = false;
  if (!root.empty()) {
    const fs::path base(RootPath(root)), logs = base / "logs", data = base / "data",
                   app = data / "h4", crashes = app / "crashes";
    if (Plain(base, fs::file_type::directory)) {
      if (Plain(logs, fs::file_type::directory)) {
        have_current = Read(logs / "h4.log", current, true);
        have_previous = Read(logs / "h4.log.1", previous, true);
      }
      if (Plain(data, fs::file_type::directory) && Plain(app, fs::file_type::directory) &&
          Plain(crashes, fs::file_type::directory)) {
        std::error_code ec;
        fs::path latest;
        fs::file_time_type newest{};
        // Only runtime crash-NUMBER-NUMBER.txt, not other user files or directories.
        for (fs::directory_iterator it(crashes, ec), end; !ec && it != end; it.increment(ec)) {
          const auto path = it->path();
          if (!CrashName(path) || !Plain(path, fs::file_type::regular)) continue;
          std::error_code time_ec;
          const auto time = fs::last_write_time(path, time_ec);
          if (!time_ec && (latest.empty() || time > newest)) {
            latest = path;
            newest = time;
          }
        }
        if (!latest.empty()) have_crash = Read(latest, crash, false);
      }
    }
  }
  // An explicit choice is useful even if no renderer-start line remains in the bounded log.
  const char* gfx = std::getenv("H4_GFX");
  out += "\nRenderer: ";
  if (std::string_view(current.renderer) != "unknown") out += current.renderer;
  else if (gfx && std::string_view(gfx) == "soft") out += "CPU (configured)";
  else if (gfx && std::string_view(gfx) == "gpu") out += "GPU (configured)";
  else out += "unknown";
  out += "\nCurrent log: " + (have_current ? current.Text() : "not available");
  out += "\nPrevious log: " + (have_previous ? previous.Text() : "not available");
  out += "\nLatest crash: " + (have_crash ? crash.Text() : "not available");
  out += "\nOnly recognized diagnostic markers; raw contents excluded.";
  return out;
}
// Legacy in-game panels have only A-Z, 0-9, hyphen and space glyphs. Export the
// very same text the player can see, not a more detailed hidden report.
inline std::string LegacyPreview(std::string report) {
  for (char& ch : report) {
    if (ch >= 'a' && ch <= 'z') ch -= 'a' - 'A';
    if (ch == '.') ch = '-';
    if (!(ch >= 'A' && ch <= 'Z') && !(ch >= '0' && ch <= '9') &&
        ch != ' ' && ch != '-' && ch != '\n') ch = ' ';
  }
  std::string wrapped;
  size_t col = 0;
  for (size_t i = 0; i < report.size(); ++i) {
    char ch = report[i];
    if (ch == '\n') {
      wrapped += ch;
      col = 0;
      continue;
    }
    if (ch == ' ' && (col == 0 || (!wrapped.empty() && wrapped.back() == ' '))) continue;
    if (ch == ' ' && col >= 30) {
      wrapped += '\n';
      col = 0;
      continue;
    }
    if (col >= 42) {
      wrapped += '\n';
      col = 0;
    }
    wrapped += ch;
    ++col;
  }
  return wrapped;
}

// Called only after explicit Export. Create a new directory atomically so an
// existing report (or another file named report.txt) is never overwritten.
inline std::string Export(const std::string& root, const std::string& report) {
  if (root.empty() || !Plain(RootPath(root), fs::file_type::directory)) return {};
  for (int i = 1; i <= 999; ++i) {
    const std::string name = "diagnostics-" + std::to_string(i);
    const fs::path dir = RootPath(root) / name;
    std::error_code ec;
    if (!fs::create_directory(dir, ec)) {
      if (!ec || ec == std::errc::file_exists) continue;
      return {};
    }
    const fs::path file = dir / "report.txt";
    // Exclusive create even inside the newly created folder.
#if defined(_WIN32)
    FILE* out = _wfopen(file.c_str(), L"wbx");
#else
    FILE* out = std::fopen(file.c_str(), "wbx");
#endif
    if (!out) return {};
    const bool written = std::fwrite(report.data(), 1, report.size(), out) == report.size();
    const int closed = std::fclose(out);
    if (!written || closed != 0) return {};
    return name;
  }
  return {};
}
inline std::string Report(const char* version, const char* platform) {
  return Report(player_dir, version, platform);
}
}  // namespace diagnostics
}  // namespace h4
