#include "../../h4/src/diagnostics.h"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>

namespace fs = std::filesystem;
int main(int argc, char** argv) {
  assert(argc == 2);
  const fs::path root(argv[1]);
  fs::create_directories(root / "logs");
  fs::create_directories(root / "data/h4/crashes");
  std::ofstream(root / "logs/h4.log") << "h4: renderer GPU (auto)\n"
      << std::string(150000, 'x') << "\nFATAL: /private/My Save.h4s token=secret\n";
  std::ofstream(root / "logs/h4.log.1") << "CreateFile failed: Illegal byte sequence /home/person\n";
  std::ofstream(root / "data/h4/crashes/crash-123-456.txt") << "FATAL: C0000005 account foo@bar.test\n";
  const auto outside = root / "outside.txt";
  std::ofstream(outside) << "invalid pthread_t outside secret\n";
  fs::create_symlink(outside, root / "data/h4/crashes/crash-99-99.txt");
  fs::create_symlink(outside, root / "logs/ignore.txt");
  const auto report = h4::diagnostics::Report(root.string(), "0.5.8", "test");
  std::cout << report << "\n";
  assert(report.find("Renderer: GPU") != std::string::npos);
  assert(report.find("Current log: fatal=1") != std::string::npos);
  assert(report.find("Previous log: filename encoding=1") != std::string::npos);
  assert(report.find("Latest crash: fatal=1, access violation=1") != std::string::npos);
  for (const char* forbidden : {"private", "person", "foo@bar", "token=", "secret", "thread=1", "My Save", "outside"})
    assert(report.find(forbidden) == std::string::npos);
  fs::remove(root / "logs/h4.log.1");
  fs::create_symlink(outside, root / "logs/h4.log.1");
  assert(h4::diagnostics::Report(root.string(), "0.5.8", "test").find("Previous log: not available") != std::string::npos);
  fs::rename(root / "logs", root / "logs-old");
  fs::create_directory_symlink(root / "logs-old", root / "logs");
  assert(h4::diagnostics::Report(root.string(), "0.5.8", "test").find("Current log: not available") != std::string::npos);
  const auto preview = h4::diagnostics::LegacyPreview(report);
  assert(preview.find("REHOMM4") != std::string::npos);
  for (char ch : preview)
    assert(ch == ' ' || ch == '-' || ch == '\n' ||
           (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9'));
  const auto first = h4::diagnostics::Export(root.string(), preview);
  const auto second = h4::diagnostics::Export(root.string(), "SECOND REPORT");
  assert(first == "diagnostics-1" && second == "diagnostics-2");
  std::ifstream saved(root / first / "report.txt", std::ios::binary);
  const std::string bytes((std::istreambuf_iterator<char>(saved)), {});
  assert(bytes == preview);
  fs::create_directory_symlink(root / first, root / "diagnostics-3");
  assert(h4::diagnostics::Export(root.string(), "THIRD") == "diagnostics-4");
  assert(h4::diagnostics::Export((root / "logs").string(), preview).empty());
}
