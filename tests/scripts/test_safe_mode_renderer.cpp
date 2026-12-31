// Exercise actual platform-independent renderer preference code; no SDL/game files.
#include "../../h4/src/renderer.h"
#include <cassert>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <iostream>

namespace h4 {
void ShowNotice(const std::string&, int) {}
const char* TrIn(const std::string&, const char* english) { return english; }
std::string TrIn(const std::string&, const char* english, std::initializer_list<std::string>) { return english; }
}
namespace fs = std::filesystem;
static void Put(const fs::path& p, const char* text) { std::ofstream(p) << text; }
static std::string Read(const fs::path& p) { std::ifstream in(p); return {std::istreambuf_iterator<char>(in), {}}; }
int main(int argc, char** argv) {
  assert(argc == 2);
  const fs::path root = argv[1];
  assert(fs::create_directory(root));
  unsetenv("H4_GFX");
  Put(root / "renderer", "gpu");
  h4::LoadRenderer(root.string(), true, false);
  assert(std::string(getenv("H4_GFX")) == "soft");
  assert(Read(root / "renderer") == "gpu" && !fs::exists(root / "renderer_auto"));
  unsetenv("H4_GFX");
  h4::LoadRenderer(root.string(), false, true);
  assert(!getenv("H4_GFX"));  // explicit GPU preference defeats automatic recovery
  setenv("H4_GFX","gpu",1);
  h4::LoadRenderer(root.string(), true, true);
  assert(std::string(getenv("H4_GFX")) == "gpu");
  unsetenv("H4_GFX");
  Put(root / "renderer","auto");
  h4::LoadRenderer(root.string(), false, true);
  assert(std::string(getenv("H4_GFX")) == "soft");
  assert(Read(root / "renderer") == "auto" && Read(root / "renderer_auto") == "soft");
  unsetenv("H4_GFX");
  h4::LoadRenderer(root.string(), false, false);
  assert(std::string(getenv("H4_GFX")) == "soft"); // persisted Auto verdict
  h4::SetRenderer("gpu");
  h4::SetRenderer("auto");
  assert(!fs::exists(root / "renderer_auto"));
  // CPU scaling is independently persisted, applied on restart, and overridden by env.
  unsetenv("H4_CPU_FILTER");
  h4::LoadCpuFilter(root.string());
  assert(!h4::CpuFilterNearest() && std::string(getenv("H4_CPU_FILTER")) == "bilinear");
  h4::SetCpuFilterNearest(true);
  assert(h4::CpuFilterNearest() && Read(root / "cpu_filter") == "nearest");
  assert(std::string(getenv("H4_CPU_FILTER")) == "bilinear");  // no live change
  unsetenv("H4_CPU_FILTER");
  h4::LoadCpuFilter(root.string());
  assert(h4::CpuFilterNearest() && std::string(getenv("H4_CPU_FILTER")) == "nearest");
  setenv("H4_CPU_FILTER", "bilinear", 1);
  h4::LoadCpuFilter(root.string());
  assert(h4::CpuFilterNearest() && std::string(getenv("H4_CPU_FILTER")) == "bilinear");
  unsetenv("H4_CPU_FILTER");
  Put(root / "cpu_filter", "invalid");
  h4::LoadCpuFilter(root.string());
  assert(!h4::CpuFilterNearest() && std::string(getenv("H4_CPU_FILTER")) == "bilinear");
  std::cout << "PASS real renderer preference integration, CPU scaling, manual one-launch mode and persistent confirmed recovery\n";
}
