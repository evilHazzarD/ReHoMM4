#pragma once
#include <algorithm>
#include <regex>
#include <string>
#include "install/json.h"

namespace h4 {
struct AndroidUpdateAsset {
  std::string url, digest;
  long long size = 0;
  bool valid() const { return !url.empty(); }
};
inline AndroidUpdateAsset SelectAndroidUpdate(const install::Json& release) {
  const std::string tag = release["tag_name"].text();
  if (!std::regex_match(tag, std::regex("v[0-9]+\\.[0-9]+(\\.[0-9]+)?"))) return {};
  const std::string name = "reHoMM4-" + tag + "-android_arm64.apk";
  const std::string url = "https://github.com/evilHazzarD/ReHoMM4/releases/download/" + tag + "/" + name;
  for (size_t i = 0; i < release["assets"].size(); ++i) {
    const auto& a = release["assets"][i];
    if (a["name"].text() != name || a["browser_download_url"].text() != url) continue;
    const auto digest = a["digest"].text();
    const auto size = a["size"].integer();
    if (a["size"].type != install::Json::Number || size <= 0 || digest.size() != 71 || digest.compare(0, 7, "sha256:") ||
        !std::all_of(digest.begin() + 7, digest.end(), [](unsigned char c) {
          return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
        })) return {};  // no bypass for unsigned/unverified metadata
    return {url, digest.substr(7), size};
  }
  return {};
}
}  // namespace h4
