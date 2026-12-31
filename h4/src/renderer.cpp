// renderer.h: the GPU or the CPU draws the frame on phones and tablets.

#include "renderer.h"
#include "safe_mode.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>

#include "filter_notice.h"
#include "runtime/hle/touch_zoom.h"
#include "runtime/hle/touch_drag.h"
#include "runtime/gfx/cpu_filter.h"
#include "ui_text.h"

#if defined(_WIN32)
// POSIX's: an existing variable kept unless `overwrite`.
static int setenv(const char* name, const char* value, int overwrite) {
  if (!overwrite && std::getenv(name)) return 0;
  return _putenv_s(name, value);
}
#endif

namespace h4 {
namespace {

std::mutex g_mu;
std::string g_dir;           // the player folder
std::string g_choice = "auto";  // what <player>/renderer says
bool g_soft = false;         // the CPU draws now (H4_GFX=soft at start)
bool g_watch = false;        // auto on the GPU, nothing noted yet: presents are measured
std::string g_zoom_path;
int g_zoom_saved = 3, g_zoom_running = 3;
bool g_zoom_override = false;
std::string g_confirm_path;
bool g_confirm_saved = false, g_confirm_running = false, g_confirm_override = false;
std::string g_drag_path;
bool g_drag_saved = false, g_drag_running = false, g_drag_override = false;
std::string g_cpu_filter_path;
bool g_cpu_filter_saved = false, g_cpu_filter_running = false, g_cpu_filter_override = false;




std::string ReadWord(const std::string& path) {
  std::string w;
  if (FILE* f = std::fopen(path.c_str(), "r")) {
    char buf[16] = {};
    const size_t n = std::fread(buf, 1, sizeof buf - 1, f);
    std::fclose(f);
    w.assign(buf, n);
    while (!w.empty() && (w.back() == '\n' || w.back() == '\r' || w.back() == ' ')) w.pop_back();
  }
  return w;
}

bool WriteWord(const std::string& path, const char* w) {
  if (FILE* f = std::fopen(path.c_str(), "w")) {
    const bool wrote = std::fputs(w, f) >= 0;
    return std::fclose(f) == 0 && wrote;
  }
  return false;
}

// Auto's verdict: <player>/renderer_auto ("soft": the GPU was too slow; none: not known yet).
bool AutoSoft() { return ReadWord(g_dir + "/renderer_auto") == "soft"; }

}  // namespace

// CPU scaling is independent of the GPU's seven-filter preference.
void LoadCpuFilter(const std::string& data_dir) {
  std::lock_guard<std::mutex> l(g_mu);
  g_cpu_filter_path = data_dir + "/cpu_filter";
  g_cpu_filter_saved = recomp::gfx::cpu_filter::Nearest(ReadWord(g_cpu_filter_path));
  const char* existing = std::getenv("H4_CPU_FILTER");
  g_cpu_filter_override = existing != nullptr;
  g_cpu_filter_running = g_cpu_filter_override ? recomp::gfx::cpu_filter::Nearest(existing) : g_cpu_filter_saved;
  if (!g_cpu_filter_override && setenv("H4_CPU_FILTER", recomp::gfx::cpu_filter::Name(g_cpu_filter_saved), 0) != 0)
    g_cpu_filter_running = false;
}

bool CpuFilterNearest() {
  std::lock_guard<std::mutex> l(g_mu);
  return g_cpu_filter_saved;
}

std::string CpuFilterChoiceName(bool nearest, const std::string& lang) {
  std::lock_guard<std::mutex> l(g_mu);
  std::string name = TrIn(lang, nearest ? "Nearest" : "Bilinear");
  if (g_cpu_filter_override && nearest == g_cpu_filter_running) name += " (H4_CPU_FILTER)";
  else if (!g_cpu_filter_override && nearest == g_cpu_filter_saved && nearest != g_cpu_filter_running)
    name = TrIn(lang, "{1} (from the next start)", {name});
  return name;
}

void SetCpuFilterNearest(bool nearest) {
  std::lock_guard<std::mutex> l(g_mu);
  if (g_cpu_filter_path.empty() || nearest == g_cpu_filter_saved) return;
  const std::string tmp = g_cpu_filter_path + ".tmp";
  if (WriteWord(tmp, recomp::gfx::cpu_filter::Name(nearest)) && std::rename(tmp.c_str(), g_cpu_filter_path.c_str()) == 0)
    g_cpu_filter_saved = nearest;
  else
    std::remove(tmp.c_str());
}

void LoadTouchZoom(const std::string& data_dir) {
  std::lock_guard<std::mutex> l(g_mu);
  g_zoom_path = data_dir + "/touch_zoom_max";
  g_zoom_saved = int(recomp::TouchZoomLimit(ReadWord(g_zoom_path).c_str()));
  const char* existing = std::getenv("H4_TOUCH_ZOOM_MAX");
  g_zoom_override = existing != nullptr;
  g_zoom_running = g_zoom_override ? int(recomp::TouchZoomLimit(existing)) : g_zoom_saved;
  if (!g_zoom_override) setenv("H4_TOUCH_ZOOM_MAX", std::to_string(g_zoom_saved).c_str(), 0);
}

std::string TouchZoomLabel(bool uk) {
  std::lock_guard<std::mutex> l(g_mu);
  std::string label = uk ? "Масштаб жестом: " : "Pinch zoom: ";
  label += g_zoom_saved == 1 ? (uk ? "вимкнено" : "Off") : std::to_string(g_zoom_saved) + "x";
  if (g_zoom_override) label += uk ? " (перевизначено в env)" : " (overridden in env)";
  else if (g_zoom_saved != g_zoom_running) label += uk ? " (з наступного запуску)" : " (from the next start)";
  return label;
}

void NextTouchZoom() {
  std::lock_guard<std::mutex> l(g_mu);
  if (g_zoom_path.empty()) return;
  const int next = g_zoom_saved == 4 ? 1 : g_zoom_saved + 1;
  const std::string tmp = g_zoom_path + ".tmp";
  if (FILE* f = std::fopen(tmp.c_str(), "w")) {
    const bool wrote = std::fprintf(f, "%d", next) > 0;
    const bool closed = std::fclose(f) == 0;
    if (wrote && closed && std::rename(tmp.c_str(), g_zoom_path.c_str()) == 0) g_zoom_saved = next;
    else std::remove(tmp.c_str());
  }
}

void LoadBattlefieldConfirmation(const std::string& data_dir) {
  std::lock_guard<std::mutex> l(g_mu);
  g_confirm_path = data_dir + "/confirm_battlefield";
  g_confirm_saved = ReadWord(g_confirm_path) == "1";
  const char* existing = std::getenv("H4_CONFIRM_BATTLEFIELD");
  g_confirm_override = existing != nullptr;
  g_confirm_running = g_confirm_override ? std::strcmp(existing, "1") == 0 : g_confirm_saved;
  if (!g_confirm_override) setenv("H4_CONFIRM_BATTLEFIELD", g_confirm_saved ? "1" : "0", 0);
}

std::string BattlefieldConfirmationLabel(bool uk) {
  std::lock_guard<std::mutex> l(g_mu);
  std::string label = uk ? "Підтвердження дій на полі бою: " : "Confirm battlefield actions: ";
  label += g_confirm_saved ? (uk ? "два дотики" : "Two taps") : (uk ? "Вимкнено" : "Off");
  if (g_confirm_override) label += uk ? " (перевизначено в env)" : " (overridden in env)";
  else if (g_confirm_saved != g_confirm_running) label += uk ? " (з наступного запуску)" : " (from the next start)";
  return label;
}

void ToggleBattlefieldConfirmation() {
  std::lock_guard<std::mutex> l(g_mu);
  if (g_confirm_path.empty()) return;
  const std::string tmp = g_confirm_path + ".tmp";
  if (FILE* f = std::fopen(tmp.c_str(), "w")) {
    const bool wrote = std::fputs(g_confirm_saved ? "0" : "1", f) >= 0;
    const bool closed = std::fclose(f) == 0;
    if (wrote && closed && std::rename(tmp.c_str(), g_confirm_path.c_str()) == 0)
      g_confirm_saved = !g_confirm_saved;
    else std::remove(tmp.c_str());
  }
}

namespace {
std::filesystem::path DragPreferencePath(const std::string& path) {
#if defined(_WIN32) && defined(__cpp_char8_t)
  return std::filesystem::path(std::u8string(path.begin(), path.end()));
#elif defined(_WIN32)
  return std::filesystem::u8path(path);
#else
  return std::filesystem::path(path);
#endif
}
}

void LoadTouchDragMode(const std::string& data_dir) {
  std::lock_guard<std::mutex> l(g_mu);
  g_drag_path = data_dir + "/touch_drag_mode";
  char saved[16] = {};
  std::ifstream in(DragPreferencePath(g_drag_path), std::ios::binary);
  if (in) {
    in.read(saved, sizeof saved - 1);
    // The preference is a single byte; reject malformed or extra data.
    g_drag_saved = in.gcount() == 1 && recomp::TouchDragEnabled(saved);
  } else {
    g_drag_saved = false;
  }
  const char* existing = std::getenv("H4_TOUCH_DRAG_MODE");
  g_drag_override = existing != nullptr;
  g_drag_running = g_drag_override ? recomp::TouchDragEnabled(existing) : g_drag_saved;
  if (!g_drag_override) setenv("H4_TOUCH_DRAG_MODE", g_drag_saved ? "1" : "0", 0);
}

std::string TouchDragModeLabel(bool uk) {
  std::lock_guard<std::mutex> l(g_mu);
  std::string label = uk ? "Режим перетягування: " : "Touch Drag Mode: ";
  label += g_drag_saved ? (uk ? "Увімкнено" : "On") : (uk ? "Вимкнено" : "Off");
  if (g_drag_override) label += uk ? " (перевизначено в env)" : " (overridden in env)";
  else if (g_drag_saved != g_drag_running) label += uk ? " (з наступного запуску)" : " (from the next start)";
  return label;
}

void ToggleTouchDragMode() {
  std::lock_guard<std::mutex> l(g_mu);
  if (g_drag_path.empty()) return;
  const auto dst = DragPreferencePath(g_drag_path);
  const auto tmp = DragPreferencePath(g_drag_path + ".tmp");
  std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
  out.put(g_drag_saved ? '0' : '1');
  out.close();
  std::error_code ec;
  if (out) std::filesystem::rename(tmp, dst, ec);
  if (out && !ec) g_drag_saved = !g_drag_saved;
  else std::filesystem::remove(tmp, ec);
}

void LoadRenderer(const std::string& data_dir, bool manual_safe_mode, bool prior_gpu_failure) {
  std::lock_guard<std::mutex> l(g_mu);
  g_dir = data_dir;
  const std::string c = ReadWord(data_dir + "/renderer");
  g_choice = c == "gpu" || c == "soft" ? c : "auto";
  const char* explicit_gfx = std::getenv("H4_GFX");
  const auto reason = safe_mode::Select(explicit_gfx, manual_safe_mode, g_choice, AutoSoft(), prior_gpu_failure);
  if (safe_mode::RequestsCpu(reason) && setenv("H4_GFX", "soft", 0) != 0)
    std::fprintf(stderr, "h4: could not select CPU renderer\n");
  const char* gfx = std::getenv("H4_GFX");
  g_soft = gfx && !std::strcmp(gfx, "soft");
#if defined(__ANDROID__) || defined(__APPLE__)
  g_watch = g_choice == "auto" && !g_soft && !gfx;
#else
  // Do not introduce the phone/Mac performance-based heuristic on PCs.
  g_watch = false;
#endif
  if (reason == safe_mode::Reason::PriorGpuFailure && g_soft) {
    // The existing Auto preference, not the user-selected renderer, remembers
    // this verdict. Choosing GPU (then Auto to try it again) stays available.
    const bool saved = WriteWord(g_dir + "/renderer_auto", "soft");
    std::printf("h4: Safe Mode: prior GPU device creation failed; CPU %s\n",
                saved ? "selected by Auto" : "selected for this launch only (could not save Auto choice)");
  } else if (reason == safe_mode::Reason::Manual && g_soft) {
    std::printf("h4: Safe Mode: CPU requested for this launch; saved renderer unchanged\n");
  } else if (manual_safe_mode && reason == safe_mode::Reason::Environment) {
    std::printf("h4: Safe Mode request ignored: explicit H4_GFX wins\n");
  }
  std::printf("h4: renderer %s (%s)%s\n", g_soft ? "CPU" : "GPU", g_choice.c_str(),
              g_watch ? ", the GPU's speed watched" : "");
}

void NotePresent(double ms) {
  // From 20 s after the start (the intro movies and the first loading done) for 60 s: a GPU
  // that holds the game's present 50 ms and more at least 30 times is too slow for it (the
  // Adreno 610 does so about every frame; a fast one only now and then, loading a screen).
  static const auto start = std::chrono::steady_clock::now();
  static int slow = 0;
  if (!g_watch) return;
  const double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
  if (s < 20) return;
  if (s > 80) {
    g_watch = false;  // fast enough: watched again at the next start
    std::printf("h4: renderer: the GPU is fast enough (%d slow frames)\n", slow);
    return;
  }
  if (ms >= 50 && ++slow >= 30) {
    g_watch = false;
    std::lock_guard<std::mutex> l(g_mu);
    WriteWord(g_dir + "/renderer_auto", "soft");
    std::printf("h4: renderer: the GPU is too slow (%d frames of 50 ms and more): the CPU from the next start\n", slow);
    ShowNotice("The graphics card is slow: the CPU draws the game from the next start (Settings: Renderer)", 6);
  }
}

std::vector<std::string> RendererChoices() { return {"auto", "gpu", "soft"}; }

std::string RendererChoice() {
  std::lock_guard<std::mutex> l(g_mu);
  return g_choice;
}

std::string RendererChoiceName(const std::string& choice, const std::string& lang) {
  std::lock_guard<std::mutex> l(g_mu);
  const bool auto_soft = AutoSoft();
  const char* what = choice == "gpu" ? "GPU" : choice == "soft" ? "CPU" : auto_soft ? "Auto (CPU)" : "Auto (GPU)";
  std::string name = TrIn(lang, what);
  const bool soft_next = choice == "soft" || (choice == "auto" && auto_soft);
  if (choice == g_choice && soft_next != g_soft) name = TrIn(lang, "{1} (from the next start)", {name});
  return name;
}

void SetRenderer(const std::string& choice) {
  if (choice != "auto" && choice != "gpu" && choice != "soft") return;
  std::lock_guard<std::mutex> l(g_mu);
  if (choice == g_choice) return;
  g_choice = choice;
  if (g_choice == "auto") std::remove((g_dir + "/renderer_auto").c_str());  // measured anew
  WriteWord(g_dir + "/renderer", g_choice.c_str());
}

namespace {
int g_layout = 1280;  // the layout in use
}

int CurrentLayout() { return g_layout; }

namespace {
std::string g_layout_file = "layout";
}

void LoadLayout(const std::string& data_dir, const std::string& fallback, const std::string& file) {
  std::lock_guard<std::mutex> l(g_mu);
  g_dir = data_dir;
  g_layout_file = file;
  const std::string saved = ReadWord(data_dir + "/" + file);
  const bool chosen = saved == "800" || saved == "1024" || saved == "1280";
  const std::string layout = chosen ? saved : fallback;
  setenv("H4_LAYOUT", layout.c_str(), 0);  // (the environment's wins)
  const char* e = std::getenv("H4_LAYOUT");
  g_layout = e && !std::strncmp(e, "1024", 4) ? 1024 : e && !std::strncmp(e, "800", 3) ? 800 : 1280;
  std::printf("h4: layout %s (%s, %s)\n", e ? e : "", chosen ? "chosen" : "this device's default", file.c_str());
}

int UseLayoutFile(const std::string& file, int fallback) {
  std::lock_guard<std::mutex> l(g_mu);
  g_layout_file = file;
  const std::string saved = ReadWord(g_dir + "/" + file);
  return saved == "800" ? 800 : saved == "1024" ? 1024 : saved == "1280" ? 1280 : fallback;
}

void SaveLayout(int width) {
  std::lock_guard<std::mutex> l(g_mu);
  g_layout = width;
  if (!g_dir.empty()) WriteWord(g_dir + "/" + g_layout_file, width == 800 ? "800" : width == 1024 ? "1024" : "1280");
}

}  // namespace h4
