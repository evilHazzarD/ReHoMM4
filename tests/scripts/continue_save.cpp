#include "continue_save.h"
#include <cassert>
#include <iostream>
using namespace h4::continue_save;
void Write(const fs::path& p,int version=58,bool sig=true) {
  auto file=gzopen(p.string().c_str(),"wb"); assert(file);
  const char content[]="H4_SAVE_GAME";
  assert(gzwrite(file,sig?content:"H4_BAD_MAGIC",13)==13);
  const unsigned char v[]={static_cast<unsigned char>(version),0,0,0};
  assert(gzwrite(file,v,4)==4);
  assert(gzwrite(file,"fixture",7)==7);
  assert(gzclose(file)==Z_OK);
}
int main(int argc,char** argv) {
  assert(argc==2); fs::path root=argv[1], games=root/"games", original=root/"original";
  fs::create_directories(games); fs::create_directories(original); fs::create_directories(games/"snapshots");
  const auto base=fs::file_time_type::clock::now();
  auto make=[&](fs::path p,int t,int version=58,bool sig=true){ Write(p,version,sig); fs::last_write_time(p,base+std::chrono::seconds(t)); };
  make(games/"old.h4s",1); make(root/"legacy.H4S",2); make(games/"auto_save_this_turn.h4s",3);
  make(games/"badversion.h4s",9,59); make(games/"badsig.h4s",10,58,false);
  make(games/"truncated.h4s",11); fs::resize_file(games/"truncated.h4s",20);
  make(games/"corrupt.h4s",12); { std::fstream f(games/"corrupt.h4s",std::ios::in|std::ios::out|std::ios::binary); f.seekg(-8,std::ios::end); char c; f.get(c); f.seekp(-8,std::ios::end); f.put(char(c^0xff)); }
  make(games/"trailer.h4s",13); { std::ofstream f(games/"trailer.h4s",std::ios::binary|std::ios::app); f.put('x'); }
  make(games/"new.part.h4s",14); make(games/"new.tmp.h4s",15); make(games/"new.bak.h4s",16); make(games/".hidden.h4s",17);
  make(games/"snapshots"/"newest.h4s",18); make(original/"AUTO_SAVE_THIS_TURN.h4s",19);
  fs::create_symlink(games/"snapshots"/"newest.h4s",games/"link.h4s");
  Cache cache; const std::vector<std::pair<fs::path,bool>> dirs={{games,true},{original,true},{root,false}};
  auto latest=Latest(dirs,cache); assert(latest && latest->games && latest->path.filename()=="auto_save_this_turn.h4s");
  assert(Valid(*latest)); const auto before=fs::file_size(latest->path); assert(Valid(*latest)); assert(fs::file_size(latest->path)==before);
  fs::remove(latest->path); assert(!Current(*latest));
  latest=Latest(dirs,cache); assert(latest && latest->path.parent_path()==original);
  fs::remove(latest->path);
  latest=Latest(dirs,cache); assert(latest && !latest->games && latest->path.filename()=="legacy.H4S");
  fs::last_write_time(latest->path,base); assert(!Current(*latest));
  latest=Latest(dirs,cache); assert(latest && latest->path.filename()=="old.h4s");
  std::cout<<"Continue save synthetic tests passed\n";
}
