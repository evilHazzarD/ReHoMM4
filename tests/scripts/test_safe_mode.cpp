#include "../../h4/src/safe_mode.h"
#include <cassert>
#include <fstream>
#include <iostream>

namespace fs = std::filesystem;
using namespace h4::safe_mode;
static void Put(const fs::path& p, const std::string& value) {
  std::ofstream out(p, std::ios::binary);
  out << value;
  assert(out);
}
int main(int argc, char** argv) {
  assert(argc == 2);
  const fs::path root = argv[1];
  assert(fs::create_directory(root));  // isolated data only
  const auto log = root / "h4.log.1";
  assert(!PreviousGpuStartupFailure(log, true));
  Put(log, "warning: gfx: SDL_CreateGPUDevice: failed\nFATAL: cannot create the graphics device\n");
  assert(!PreviousGpuStartupFailure(log, true)); // no marker from actual startup device failure
  Put(log, "h4: renderer GPU (auto)\n" + std::string(kStartupFailure) + "\nFATAL: cannot create the graphics device\n");
  assert(PreviousGpuStartupFailure(log, true));
  assert(!PreviousGpuStartupFailure(log, false)); // stale rotation
  Put(log, std::string(80000,'x') + "\n" + std::string(kStartupFailure) + "\r\nFATAL: cannot create the graphics device\r\n");
  assert(PreviousGpuStartupFailure(log, true));
  Put(log, std::string(kStartupFailure) + "\nFATAL: cannot create the graphics device\n" + std::string(80000,'x') + "\n");
  assert(!PreviousGpuStartupFailure(log, true)); // outside bounded tail
  Put(log, "prefix " + std::string(kStartupFailure) + "\n");
  assert(!PreviousGpuStartupFailure(log, true));
  Put(log, std::string(kStartupFailure) + "\n");  // no recorded fatal outcome
  assert(!PreviousGpuStartupFailure(log, true));
  Put(log, std::string(kStartupFailure)); // no completed line
  assert(!PreviousGpuStartupFailure(log, true));
  const auto link = root / "linked.log";
  fs::create_symlink(log, link);
  assert(!PreviousGpuStartupFailure(link, true));
  assert(!MarkerRequested(link)); // no symlink marker
  Put(root / "safe-mode", "");
  assert(MarkerRequested(root / "safe-mode"));
  assert(!MarkerRequested(root / "missing"));

  assert(Select(nullptr,false,"auto",false,true)==Reason::PriorGpuFailure);
  assert(Select(nullptr,false,"auto",false,false)==Reason::DefaultGpu);
  assert(Select(nullptr,false,"auto",true,false)==Reason::AutoCpu);
  assert(Select(nullptr,false,"gpu",true,true)==Reason::DefaultGpu);
  assert(Select(nullptr,false,"soft",false,true)==Reason::SavedCpu);
  assert(Select(nullptr,true,"gpu",false,false)==Reason::Manual);
  assert(Select("gpu",true,"soft",true,true)==Reason::Environment);
  assert(Select("",true,"auto",false,true)==Reason::Environment);
  assert(Select("soft",false,"gpu",false,false)==Reason::Environment);
  assert(RequestsCpu(Reason::PriorGpuFailure) && RequestsCpu(Reason::Manual));
  assert(!RequestsCpu(Reason::DefaultGpu) && !RequestsCpu(Reason::Environment));

  char prog[]="ReHoMM4", safe[]="--safe-mode", game[]="--game-dir", folder[]="game";
  char separator[]="--", guest[]="--safe-mode";
  char* args[]={prog,safe,game,folder,separator,guest,nullptr};
  int count=6;
  assert(ConsumeLaunchFlag(count,args));
  assert(count==5 && args[1]==game && args[2]==folder && args[3]==separator && args[4]==guest && args[5]==nullptr);
  assert(!ConsumeLaunchFlag(count,args)); // guest flag preserved
  std::cout << "PASS exact startup failure marker, bounded prior log, renderer precedence, manual flag and marker\n";
}
