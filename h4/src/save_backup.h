// Desktop startup snapshots: before game or save sync can change local files.
// Never changes existing saves. Keep five distinct complete generations, outside save sync.
#pragma once

#include <algorithm>
#include <chrono>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <stdexcept>
#include <string>
#include <vector>

namespace h4 {

inline bool SnapshotSavesBeforeStart(const std::filesystem::path& data, const std::string& version,
                                     std::string* message, const std::filesystem::path& backup_root = {}) {
  namespace fs = std::filesystem;
  fs::path staging;
  try {
    constexpr size_t limit = 5, max_files = 1000;
    constexpr uintmax_t max_bytes = 128u * 1024u * 1024u;
    const std::string magic = "REHOMM4-STARTUP-SNAPSHOT-1\n";
    auto valid_version = [](const std::string& v) {
      return !v.empty() && v.size() <= 32 && v.find_first_not_of("0123456789.") == std::string::npos &&
             v.find_first_of("0123456789") != std::string::npos;
    };
    if (!valid_version(version)) throw std::runtime_error("invalid backup version");
    const fs::path root = backup_root.empty() ? data / "save-backups" : backup_root;
    auto kind = [](const fs::path& p) { return fs::symlink_status(p).type(); };
    auto directory = [&](const fs::path& p) {
      auto t = kind(p);
      if (t != fs::file_type::not_found && t != fs::file_type::directory)
        throw std::runtime_error("unexpected save directory type");
      return t == fs::file_type::directory;
    };
    const auto lower = [](std::string value) {
      for (char& c : value) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
      return value;
    };
    auto is_save = [&](const fs::path& p) { return lower(p.extension().string()) == ".h4s"; };
    auto equal = [&](const fs::path& a, const fs::path& b) {
      if (kind(a) != fs::file_type::regular || kind(b) != fs::file_type::regular ||
          fs::file_size(a) != fs::file_size(b)) return false;
      std::ifstream x(a, std::ios::binary), y(b, std::ios::binary);
      if (!x || !y) throw std::runtime_error("cannot verify backup data");
      char xb[8192], yb[8192];
      do {
        x.read(xb, sizeof xb); y.read(yb, sizeof yb);
        if (x.gcount() != y.gcount() || !std::equal(xb, xb + x.gcount(), yb)) return false;
      } while (!x.eof() && !y.eof() && x && y);
      if (x.bad() || y.bad() || !x.eof() || !y.eof()) throw std::runtime_error("cannot verify backup data");
      return true;
    };
    auto complete_version = [&](const fs::path& p) -> std::string {
      // Only rotate our own marked directories with the exact expected shape.
      if (kind(p) != fs::file_type::directory || p.filename().string().rfind("snapshot-", 0) != 0 ||
          kind(p / "snapshot.txt") != fs::file_type::regular) return {};
      if (fs::file_size(p / "snapshot.txt") > 128) return {};
      std::ifstream marker(p / "snapshot.txt");
      std::string signature, v;
      std::getline(marker, signature);
      std::getline(marker, v);
      if (signature + "\n" != magic || !valid_version(v)) return {};
      for (const auto& entry : fs::directory_iterator(p)) {
        const auto n = entry.path().filename().string();
        if (n != "install" && n != "games" && n != "snapshot.txt") return {};
      }
      for (const char* loc : {"install", "games"}) {
        if (kind(p / loc) != fs::file_type::directory) return {};
        for (const auto& entry : fs::directory_iterator(p / loc))
          if (kind(entry.path()) != fs::file_type::regular || !is_save(entry.path())) return {};
      }
      return v;
    };
    if (!directory(root)) fs::create_directory(root);
    // Fixed staging directory is an inter-process claim. If interrupted, retain it
    // for recovery rather than ever deleting another running instance's staging data.
    const auto pending = root / ".pending";
    if (!fs::create_directory(pending))
      throw std::runtime_error("another or interrupted backup exists (.pending); close other game copies");
    staging = pending;
    fs::create_directory(staging / "install");
    fs::create_directory(staging / "games");
    const fs::path install = data / "data/h4/install";
    fs::path games;
    size_t count = 0;
    uintmax_t total = 0;
    auto copy = [&](const fs::path& dir, const fs::path& to) {
      for (const auto& entry : fs::directory_iterator(dir)) {
        const auto src = entry.path();
        if (!is_save(src)) continue;
        if (kind(src) != fs::file_type::regular) throw std::runtime_error("non-regular save file");
        const auto length = fs::file_size(src);
        if (count >= max_files || length > max_bytes - total)
          throw std::runtime_error("save snapshot exceeds 1000 files or 128 MB");
        total += length;
        const auto stamp = fs::last_write_time(src);
        const auto dest = to / src.filename();
        fs::copy_file(src, dest);  // no overwrite
        if (!equal(src, dest) || fs::last_write_time(src) != stamp)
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
    std::vector<fs::path> snapshots;
    for (const auto& entry : fs::directory_iterator(root))
      if (!complete_version(entry.path()).empty()) snapshots.push_back(entry.path());
    std::sort(snapshots.begin(), snapshots.end());
    auto same = [&](const fs::path& previous) {
      for (const char* loc : {"install", "games"}) {
        const auto old_count = static_cast<size_t>(std::distance(fs::directory_iterator(previous / loc), fs::directory_iterator{}));
        size_t new_count = 0;
        for (const auto& entry : fs::directory_iterator(staging / loc)) {
          ++new_count;
          if (!equal(entry.path(), previous / loc / entry.path().filename())) return false;
        }
        if (old_count != new_count) return false;
      }
      return true;
    };
    if (!count || (!snapshots.empty() && complete_version(snapshots.back()) == version && same(snapshots.back()))) {
      fs::remove_all(staging);
      staging.clear();
      *message = count ? "saves unchanged since last startup snapshot" : "no saves to back up";
      return true;
    }
    {
      std::ofstream marker(staging / "snapshot.txt");
      marker << magic << version << '\n';
      marker.close();
      if (!marker) throw std::runtime_error("cannot mark complete snapshot");
    }
    const auto time = std::chrono::system_clock::now().time_since_epoch().count();
    const auto final = root / ("snapshot-" + std::to_string(time) + "-" + version);
    // Do not replace even an unrelated empty directory at a colliding destination.
    if (kind(final) != fs::file_type::not_found) throw std::runtime_error("snapshot name collision");
    fs::rename(staging, final);
    staging.clear();
    // Only prune after the new generation is complete; never prune the new snapshot
    // even if the system clock moved backwards.
    while (snapshots.size() >= limit) {
      if (complete_version(snapshots.front()).empty()) throw std::runtime_error("old backup changed; not pruned");
      fs::remove_all(snapshots.front());
      snapshots.erase(snapshots.begin());
    }
    *message = std::to_string(count) + " save(s) backed up on startup of " + version;
    return true;
  } catch (const std::exception& e) {
    if (!staging.empty()) {
      std::error_code ec;
      fs::remove_all(staging, ec);  // only our own newly claimed temporary directory
    }
    *message = e.what();
    return false;
  }
}

}  // namespace h4
