// Desktop save snapshot before the new version starts the game or save sync.
// Never modifies existing saves; snapshots remain outside the synced install overlay.
#pragma once

#include <algorithm>
#include <chrono>
#include <cctype>
#include <filesystem>
#include <stdexcept>
#include <string>

namespace h4 {

inline bool SnapshotSavesBeforeFirstRun(const std::filesystem::path& data, const std::string& version,
                                        std::string* message) {
  namespace fs = std::filesystem;
  fs::path staging;
  try {
    if (version.empty() || version.find_first_not_of("0123456789.") != std::string::npos ||
        version == "." || version == "..")
      throw std::runtime_error("invalid backup version");
    const fs::path root = data / "save-backups", final = root / ("before-" + version);
    // No directory escapes through links in this app-owned structure.
    auto kind = [](const fs::path& p) { return fs::symlink_status(p).type(); };
    auto directory = [&](const fs::path& p) {
      auto t = kind(p);
      if (t != fs::file_type::not_found && t != fs::file_type::directory)
        throw std::runtime_error("unexpected save directory type");
      return t == fs::file_type::directory;
    };
    if (!directory(root)) fs::create_directory(root);
    if (directory(final)) { *message = "snapshot already exists"; return true; }
    // A unique directory claims the staging name even with concurrent app starts.
    const std::string nonce = std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    for (unsigned i = 0; i < 100; ++i) {
      const auto p = root / (".partial-" + version + "-" + nonce + "-" + std::to_string(i));
      if (fs::create_directory(p)) { staging = p; break; }
    }
    if (staging.empty()) throw std::runtime_error("cannot stage save backup");
    fs::create_directory(staging / "install");
    fs::create_directory(staging / "games");
    const auto lower = [](std::string value) {
      for (char& c : value) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
      return value;
    };
    const fs::path install = data / "data/h4/install";
    fs::path games;
    size_t count = 0;
    auto copy = [&](const fs::path& dir, const fs::path& to) {
      for (const auto& entry : fs::directory_iterator(dir)) {
        const auto src = entry.path();
        if (lower(src.extension().string()) != ".h4s") continue;
        if (kind(src) != fs::file_type::regular) throw std::runtime_error("non-regular save file");
        const auto length = fs::file_size(src);
        const auto stamp = fs::last_write_time(src);
        const auto dest = to / src.filename();
        fs::copy_file(src, dest);  // no overwrite
        if (kind(src) != fs::file_type::regular || fs::file_size(src) != length ||
            fs::last_write_time(src) != stamp || fs::file_size(dest) != length)
          throw std::runtime_error("save changed during backup; close other copies of the game");
        ++count;
      }
    };
    if (directory(data / "data") && directory(data / "data/h4") && directory(install)) {
      for (const auto& entry : fs::directory_iterator(install))
        if (lower(entry.path().filename().string()) == "games") {
          if (!directory(entry.path()) || !games.empty()) throw std::runtime_error("ambiguous games folder");
          games = entry.path();
        }
      copy(install, staging / "install");
      if (!games.empty()) copy(games, staging / "games");
    }
    // A published snapshot always has both subdirectories, so directory rename cannot
    // replace another successful snapshot (including when there were no saves yet).
    fs::rename(staging, final);
    staging.clear();
    *message = std::to_string(count) + " save(s) backed up before first run of " + version;
    return true;
  } catch (const std::exception& e) {
    if (!staging.empty()) {
      std::error_code ec;
      fs::remove_all(staging, ec);  // only our own newly created temporary directory
    }
    *message = e.what();
    return false;
  }
}

}  // namespace h4
