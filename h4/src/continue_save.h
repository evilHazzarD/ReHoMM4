#pragma once

// Read-only preflight for the optional Continue Game button. Native load
// dialog parsing and original load orchestration are still required.
#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <string>
#include <vector>
#include <zlib.h>

namespace h4::continue_save {
namespace fs = std::filesystem;
struct Candidate {
  fs::path path;
  bool games;
  fs::file_time_type time;
  uintmax_t size;
};
inline std::string Lower(std::string s) {
  for (char& ch : s) if (ch >= 'A' && ch <= 'Z') ch = char(ch + 'a' - 'A');
  return s;
}
inline bool SaveName(const fs::path& p) {
  const auto name = p.filename().string();
  if (name.empty() || name.front() == '.' || Lower(p.extension().string()) != ".h4s") return false;
  const auto stem = Lower(p.stem().string());
  if (stem.empty() || stem.find_first_of("\\/:\r\n") != std::string::npos) return false;
  for (const std::string suffix : {".part", ".tmp", ".bak", ".backup", "~"})
    if (stem.size() >= suffix.size() && stem.compare(stem.size()-suffix.size(), suffix.size(), suffix) == 0) return false;
  return true;
}
inline std::optional<Candidate> Stat(const fs::path& path, bool games) {
  std::error_code e;
  if (!SaveName(path) || !fs::is_regular_file(fs::symlink_status(path, e)) || e) return {};
  const auto size = fs::file_size(path,e);
  if (e || size < 20 || size > 128u*1024u*1024u) return {};
  const auto time = fs::last_write_time(path,e);
  if (e) return {};
  return Candidate{path,games,time,size};
}
inline bool Same(const Candidate& a, const Candidate& b) {
  return a.path == b.path && a.games == b.games && a.time == b.time && a.size == b.size;
}
inline bool Current(const Candidate& c) {
  // Refuse a link replacing a directory or file while the menu is open.
  std::error_code e;
  if (!fs::is_directory(fs::symlink_status(c.path.parent_path(),e)) || e) return false;
  const auto now = Stat(c.path,c.games);
  return now && Same(c,*now);
}
inline bool Valid(const Candidate& c) {
  if (!Current(c)) return false;
  std::ifstream in(c.path,std::ios::binary);
  if (!in) return false;
  z_stream z{};
  if (inflateInit2(&z,16+MAX_WBITS) != Z_OK) return false;
  struct End { z_stream* z; ~End() { inflateEnd(z); } } end{&z};
  std::array<unsigned char,32768> incoming{}, outgoing{};
  std::array<unsigned char,17> header{};
  size_t decoded = 0;
  constexpr size_t limit = 512u*1024u*1024u;
  int result = Z_OK;
  while (result == Z_OK) {
    if (!z.avail_in) {
      in.read(reinterpret_cast<char*>(incoming.data()),incoming.size());
      if (in.gcount() == 0 || in.bad()) return false;
      z.next_in = incoming.data(); z.avail_in = static_cast<uInt>(in.gcount());
    }
    z.next_out = outgoing.data(); z.avail_out = static_cast<uInt>(outgoing.size());
    result = inflate(&z,Z_NO_FLUSH);
    const size_t n = outgoing.size()-z.avail_out;
    if (decoded < header.size()) std::copy_n(outgoing.begin(),std::min(n,header.size()-decoded),header.begin()+decoded);
    if (decoded > limit-n) return false;
    decoded += n;
  }
  // Single complete gzip member with verified trailer; no extra bytes.
  if (result != Z_STREAM_END || z.avail_in || in.peek() != std::char_traits<char>::eof() || in.bad() || decoded <= header.size()) return false;
  constexpr unsigned char sig[] = "H4_SAVE_GAME";
  if (!std::equal(std::begin(sig),std::end(sig),header.begin())) return false;
  const unsigned version = unsigned(header[13]) | unsigned(header[14])<<8 | unsigned(header[15])<<16 | unsigned(header[16])<<24;
  return version >= 12 && version <= 58 && Current(c);
}
using Cache = std::map<fs::path,std::pair<Candidate,bool>>;
// Merged guest directory layers, supplied in native precedence order. Scan
// only these exact dirs, not subdirectories (backups, snapshots, etc.).
inline std::optional<Candidate> Latest(const std::vector<std::pair<fs::path,bool>>& dirs, Cache& cache) {
  std::vector<Candidate> files;
  std::map<std::pair<bool,std::string>,bool> seen;
  for (const auto& [dir,games] : dirs) {
    std::error_code e;
    if (!fs::is_directory(fs::symlink_status(dir,e)) || e) continue;
    for (fs::directory_iterator it(dir,e); !e && it != fs::directory_iterator(); it.increment(e)) {
      const auto path = it->path();
      if (!SaveName(path)) continue;
      // Do not select an install-layer file masked by an overlay name.
      if (!seen.emplace(std::make_pair(games,Lower(path.filename().string())),true).second) continue;
      if (auto c = Stat(path,games)) files.push_back(*c);
    }
  }
  std::sort(files.begin(),files.end(),[](const auto& a,const auto& b) {
    if (a.time != b.time) return a.time > b.time;
    return a.path < b.path;
  });
  for (const auto& c : files) {
    auto found = cache.find(c.path);
    if (found == cache.end() || !Same(c,found->second.first))
      found = cache.insert_or_assign(c.path,std::make_pair(c,Valid(c))).first;
    if (found->second.second && Current(c)) return c;
  }
  return {};
}
} // namespace h4::continue_save
