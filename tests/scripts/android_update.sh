#!/usr/bin/env bash
# Synthetic metadata and streams only. No APK, device, credentials, or game assets.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
cat > "$TMP/check.cpp" <<'CPP'
#include "android_update_asset.h"
#include <cassert>
#include <string>
using namespace h4;
using h4::install::Json;
int main() {
  const std::string sha(64, 'a');
  const std::string official = "https://github.com/evilHazzarD/ReHoMM4/releases/download/v0.5.8/reHoMM4-v0.5.8-android_arm64.apk";
  auto select = [&](const std::string& tag, const std::string& name, const std::string& url,
                    const std::string& digest, const std::string& size) {
    Json j;
    assert(Json::Parse("{\"tag_name\":\"" + tag + "\",\"assets\":["
      "{\"name\":\"reHoMM4-v0.5.8-ios.ipa\",\"browser_download_url\":\"https://example.com/\",\"size\":1},"
      "{\"name\":\"" + name + "\",\"browser_download_url\":\"" + url +
      "\",\"digest\":\"" + digest + "\",\"size\":" + size + "}]}", &j));
    return SelectAndroidUpdate(j);
  };
  const std::string n = "reHoMM4-v0.5.8-android_arm64.apk";
  auto a = select("v0.5.8", n, official, "sha256:" + sha, "1234");
  assert(a.valid() && a.url == official && a.digest == sha && a.size == 1234);
  assert(!select("v0.5.8", n, official, "", "1234").valid());
  assert(!select("v0.5.8", n, official, "sha256:test", "1234").valid());
  assert(!select("v0.5.8", n, official, "sha256:" + sha, "0").valid());
  assert(!select("v0.5.8", n, official, "sha256:" + sha, "\"1234\"").valid());
  assert(!select("v0.5.8", "reHoMM4-v0.5.8-android_x86.apk", official, "sha256:" + sha, "1234").valid());
  assert(!select("v0.5.9", n, official, "sha256:" + sha, "1234").valid());
  assert(!select("v0.5.8", n, "https://example.com/" + n, "sha256:" + sha, "1234").valid());
}
CPP
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Wno-missing-field-initializers -Werror -I"$ROOT/h4/src" "$TMP/check.cpp" "$ROOT/h4/src/install/json.cpp" -o "$TMP/check"
"$TMP/check"
cat > "$TMP/ApkUpdateTest.java" <<'JAVA'
package games.hazzard.heroes4;
import java.io.ByteArrayInputStream;
import java.nio.charset.StandardCharsets;
public final class ApkUpdateTest {
    private static void check(boolean ok) { if (!ok) throw new AssertionError(); }
    public static void main(String[] args) throws Exception {
        String digest = "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";
        String url = "https://github.com/evilHazzarD/ReHoMM4/releases/download/v0.5.8/reHoMM4-v0.5.8-android_arm64.apk";
        byte[] abc = "abc".getBytes(StandardCharsets.UTF_8);
        check(ApkUpdatePolicy.valid(url, "v0.5.8", 3, digest));
        check(!ApkUpdatePolicy.valid(url, "v0.5.7", 3, digest));
        check(!ApkUpdatePolicy.valid(url, "v0.5.8", 0, digest));
        check(!ApkUpdatePolicy.valid(url, "v0.5.8", 3, ""));
        check(!ApkUpdatePolicy.valid(url.replace("https:", "http:"), "v0.5.8", 3, digest));
        check(ApkUpdatePolicy.versionCode("v0.5.8") == 508);
        check(ApkUpdatePolicy.versionCode("v1.2") == 10200);
        for (String state : new String[]{"pending","downloading|25","verifying","ready"})
            check(ApkUpdatePolicy.reusable(state));
        for (String state : new String[]{"none","failed|space","failed|verification"})
            check(!ApkUpdatePolicy.reusable(state));
        check(ApkUpdatePolicy.progress(50, 100) == 50);
        check(ApkUpdatePolicy.progress(110, 100) == 99);
        check(ApkUpdatePolicy.progress(-1, 100) == 0);
        check(ApkUpdatePolicy.verify(new ByteArrayInputStream(abc), 3, digest));
        check(!ApkUpdatePolicy.verify(new ByteArrayInputStream(abc), 2, digest));
        check(!ApkUpdatePolicy.verify(new ByteArrayInputStream(abc), 4, digest));
        check(!ApkUpdatePolicy.verify(new ByteArrayInputStream("abd".getBytes(StandardCharsets.UTF_8)), 3, digest));
    }
}
JAVA
"${JAVAC:-javac}" -d "$TMP" "$ROOT/platforms/android/app/src/main/java/games/hazzard/heroes4/ApkUpdatePolicy.java" "$TMP/ApkUpdateTest.java"
"${JAVA:-java}" -cp "$TMP" games.hazzard.heroes4.ApkUpdateTest
echo "Android update asset, progress, retry and SHA-256 policy tests passed"
