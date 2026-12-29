#include "install/manifest.h"

#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#if defined(_WIN32)
#include <direct.h>
#include <windows.h>
#else
#include <sys/statvfs.h>
#endif

#include <algorithm>
#include <cctype>
#include <cstring>
#include <cstdio>
#include <set>
#include <vector>

#include "install/hash.h"

namespace h4::install {

namespace {

const std::vector<ManifestFile> kManifest = {
#include "install/manifest_en.inc"
};

std::string Folded(const std::string& p) {
  std::string s = p;
  for (char& c : s) c = c == '\\' ? '/' : char(std::tolower((unsigned char)c));
  return s;
}

}  // namespace

const std::vector<ManifestFile>& Manifest() { return kManifest; }

uint64_t ManifestBytes() {
  uint64_t n = 0;
  for (const ManifestFile& f : kManifest) n += f.size;
  return n;
}

const ManifestFile* FindInManifest(const std::string& path) {
  const std::string want = Folded(path);
  for (const ManifestFile& f : kManifest)
    if (Folded(f.path) == want) return &f;
  return nullptr;
}

std::vector<std::string> VerifyDir(const std::string& dir,
                                   const std::function<void(uint64_t, uint64_t)>& progress,
                                   const std::atomic<bool>& cancel) {
  std::vector<std::string> bad;
  const uint64_t total = ManifestBytes();
  uint64_t done = 0;
  std::vector<uint8_t> buf(1 << 20);
  for (const ManifestFile& f : kManifest) {
    if (cancel) break;
    const std::string p = dir + "/" + f.path;
    struct stat st;
    if (stat(p.c_str(), &st) != 0 || uint64_t(st.st_size) != f.size) {
      bad.push_back(f.path);
      done += f.size;
      continue;
    }
    int fd = open(p.c_str(), O_RDONLY);
    if (fd < 0) {
      bad.push_back(f.path);
      done += f.size;
      continue;
    }
    Sha256 h;
    ssize_t n;
    while (!cancel && (n = read(fd, buf.data(), buf.size())) > 0) {
      h.Update(buf.data(), size_t(n));
      done += uint64_t(n);
      if (progress) progress(done, total);
    }
    close(fd);
    if (h.HexDigest() != f.sha256) bad.push_back(f.path);
  }
  return bad;
}

ExecutablePreflight InspectExecutable(const std::string& path, const ManifestFile& expected) {
  ExecutablePreflight result;
  FILE* f = fopen(path.c_str(), "rb");
  if (!f) return result;
  Sha256 h;
  std::vector<uint8_t> buf(1 << 20);
  for (size_t n; (n = fread(buf.data(), 1, buf.size(), f)) > 0;) {
    result.size += n;
    h.Update(buf.data(), n);
  }
  result.readable = !ferror(f);
  fclose(f);
  if (!result.readable) return result;
  result.sha256 = h.HexDigest();
  result.matches = result.size == expected.size && result.sha256 == expected.sha256;
  return result;
}

std::string DescribeExecutable(const ExecutablePreflight& result, const ManifestFile& expected) {
  if (result.matches)
    return "Detected executable: GOG Complete 3.0 win11 GOG 0.2 (76223), English.";
  std::string text = "Detected executable: unknown version/language. ";
  if (!result.readable) return text + "heroes4.exe is missing or unreadable.";
  return text + "heroes4.exe: " + std::to_string(result.size) + " bytes; expected " +
         std::to_string(expected.size) + ". SHA-256: " + result.sha256 +
         "; expected " + expected.sha256 + ".";
}

std::vector<std::string> MissingManifestFiles(const std::vector<std::string>& paths) {
  std::set<std::string> have;
  for (const std::string& p : paths) have.insert(Folded(p));
  std::vector<std::string> missing;
  for (const ManifestFile& m : Manifest())
    if (!have.count(Folded(m.path))) missing.push_back(m.path);
  return missing;
}

bool MakeDirs(const std::string& p) {
  for (size_t i = 1; i <= p.size(); i++)
    if (i == p.size() || p[i] == '/') {
#if defined(_WIN32)
      _mkdir(p.substr(0, i).c_str());
#else
      mkdir(p.substr(0, i).c_str(), 0755);
#endif
    }
  return IsDirectory(p);
}

bool IsDirectory(const std::string& p) {
  struct stat st;
  return stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

bool IsFile(const std::string& p) {
  struct stat st;
  return stat(p.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

long long FreeBytes(const std::string& dir) {
#if defined(_WIN32)
  ULARGE_INTEGER available{};
  return GetDiskFreeSpaceExA(dir.c_str(), &available, nullptr, nullptr)
             ? static_cast<long long>(available.QuadPart)
             : -1;
#else
  struct statvfs s;
  if (statvfs(dir.c_str(), &s) != 0) return -1;
  return (long long)s.f_bavail * (long long)s.f_frsize;
#endif
}

bool RemoveTree(const std::string& p) {
  struct stat st;
#if defined(_WIN32)
  if (stat(p.c_str(), &st) != 0) return true;
#else
  if (lstat(p.c_str(), &st) != 0) return true;
#endif
  if (S_ISDIR(st.st_mode)) {
    if (DIR* d = opendir(p.c_str())) {
      while (dirent* e = readdir(d)) {
        if (!std::strcmp(e->d_name, ".") || !std::strcmp(e->d_name, "..")) continue;
        RemoveTree(p + "/" + e->d_name);
      }
      closedir(d);
    }
    return rmdir(p.c_str()) == 0;
  }
  return unlink(p.c_str()) == 0;
}

}  // namespace h4::install
