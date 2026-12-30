#include "cpu.hpp"
#include <fstream>
#include <filesystem>
#include <algorithm>
#include <iostream>
#include <chrono>
#include <limits>
namespace iterum {
namespace {
constexpr uint32_t block=65536;
const char magic[]="ITFLASH1";
uint64_t fingerprint(const Bytes& b){
 uint64_t h=14695981039346656037ull;
 for(auto v:b){h^=v;h*=1099511628211ull;}
 return h;
}
void put(std::ostream& f,uint64_t n,unsigned bytes){for(unsigned j=0;j<bytes;j++)f.put(char(n>>(j*8)));}
uint64_t get(std::istream& f,unsigned bytes){
 uint64_t v=0;for(unsigned j=0;j<bytes;j++){int c=f.get();if(c==EOF)throw Stop("truncated flash state");v|=uint64_t(c)<<(8*j);}return v;
}
}
bool Bus::loadFlashState(const std::string& path){
 if(!std::filesystem::exists(path))return false;
 std::ifstream f(path,std::ios::binary);char header[8];
 if(!f.read(header,sizeof header)||!std::equal(header,header+8,magic))throw Stop("invalid flash state header");
 if(get(f,4)!=image.banks.size())throw Stop("flash state board mismatch");
 std::array<Bytes,3> loaded;
 for(unsigned i=0;i<image.banks.size();i++){
  const auto& b=image.banks[i];const auto& geom=image.model.flash[i];
  if(get(f,4)!=geom.base||get(f,4)!=b.size()||get(f,8)!=fingerprint(b))throw Stop("flash state firmware mismatch");
  unsigned n=get(f,4);
  if(n>b.size()/block)throw Stop("flash state block count invalid");
  if(n)loaded[i]=b;
  uint32_t last=0;
  for(unsigned j=0;j<n;j++){
   uint32_t offset=get(f,4);
   if(offset%block||uint64_t(offset)+block>b.size()||(j&&offset<=last))throw Stop("flash state block offset invalid");
   last=offset;uint64_t check=get(f,8);
   Bytes data(block);
   if(!f.read(reinterpret_cast<char*>(data.data()),block))throw Stop("truncated flash state block");
   if(fingerprint(data)!=check)throw Stop("flash state block checksum mismatch");
   std::copy(data.begin(),data.end(),loaded[i].begin()+offset);
  }
 }
 if(f.peek()!=EOF)throw Stop("trailing flash state data");
 flashOverlay=std::move(loaded);
 std::cerr<<"FLASH STATE loaded: "<<path<<"\n";return true;
}
void Bus::saveFlashState(const std::string& path){
 // Commit finished sector operations, never fabricate completion of pending ones.
 for(unsigned i=0;i<image.banks.size();i++)syncErase(i);
 std::string temp=path+".tmp";
 if(std::filesystem::exists(temp))throw Stop("flash state temporary path already exists");
 try{
  std::ofstream f(temp,std::ios::binary|std::ios::trunc);
  if(!f)throw Stop("cannot open temporary flash state");
  f.write(magic,8);put(f,image.banks.size(),4);
  for(unsigned i=0;i<image.banks.size();i++){
   const auto& b=image.banks[i];const auto& g=image.model.flash[i];const auto& copy=flashOverlay[i];
   put(f,g.base,4);put(f,b.size(),4);put(f,fingerprint(b),8);
   std::vector<uint32_t> changed;
   if(!copy.empty()){
    if(copy.size()!=b.size()||copy.size()%block)throw Stop("invalid flash overlay size");
    for(uint32_t off=0;off<b.size();off+=block)if(!std::equal(b.begin()+off,b.begin()+off+block,copy.begin()+off))changed.push_back(off);
   }
   put(f,changed.size(),4);
   for(auto off:changed){
    Bytes data(copy.begin()+off,copy.begin()+off+block);
    put(f,off,4);put(f,fingerprint(data),8);f.write(reinterpret_cast<const char*>(data.data()),block);
   }
  }
  f.close();if(!f)throw Stop("flash state write failed");
  std::filesystem::rename(temp,path);
 }catch(...){std::filesystem::remove(temp);throw;}
 std::cerr<<"FLASH STATE saved: "<<path<<"\n";
}
namespace {
uint64_t hostClockMs(){
 const auto ms=std::chrono::duration_cast<std::chrono::milliseconds>(
  std::chrono::system_clock::now().time_since_epoch()).count();
 return ms>0?uint64_t(ms):0;
}
}
bool Bus::loadClockState(const std::string& path,bool advanceOffline){
 return loadClockStateAt(path,hostClockMs(),advanceOffline);
}
bool Bus::loadClockStateAt(const std::string& path,uint64_t hostMs,bool advanceOffline){
 std::ifstream f(path);
 if(!f){if(std::filesystem::exists(path))throw Stop("clock state unreadable");return false;}
 std::string tag;uint64_t seconds=0,fraction=0,savedMs=0;uint32_t r[3]={};
 if(!(f>>tag>>seconds>>r[0]>>r[1]>>r[2])||(r[0]|r[1]|r[2])>65535)
  throw Stop("invalid clock state");
 if(tag=="ITUEM2"){
  if(!(f>>fraction>>savedMs)||fraction>=rtcRate)throw Stop("invalid clock state fraction or timestamp");
 }else if(tag!="ITUEM1")throw Stop("invalid clock state version");
 std::string extra;if(f>>extra)throw Stop("trailing clock state data");
 // Never replace the guest's clock with host time. Add only nonnegative
 // elapsed time while powered off, preserving its arbitrary date/time.
 // The original format has no reliable timestamp, so migrate without an
 // invented elapsed interval. Host clock rollback never rewinds the guest.
 uint64_t elapsedMs=tag=="ITUEM2"&&advanceOffline&&hostMs>=savedMs?hostMs-savedMs:0;
 uint64_t sub=fraction+(elapsedMs%1000)*(rtcRate/1000);
 uint64_t add=elapsedMs/1000+sub/rtcRate;
 if(seconds>std::numeric_limits<uint64_t>::max()-add-rtcRate)
  throw Stop("clock state overflow");
 rtcBase=seconds+add;rtcFraction=sub%rtcRate;rtcAnchorTick=tick;
 for(unsigned i=0;i<3;i++)companions[0x22+i]=r[i];
 std::cerr<<"CLOCK STATE loaded: "<<path<<" (backup elapsed_ms="<<elapsedMs<<")"
          <<(tag=="ITUEM1"?"; legacy state migrated without offline time":"")<<"\n";
 return true;
}
void Bus::saveClockState(const std::string& path) const{
 saveClockStateAt(path,hostClockMs());
}
void Bus::saveClockStateAt(const std::string& path,uint64_t hostMs) const{
 const std::string temp=path+".tmp";
 if(std::filesystem::symlink_status(temp).type()!=std::filesystem::file_type::not_found)
  throw Stop("clock state temporary path already exists");
 try{
  std::ofstream f(temp,std::ios::trunc);
  f<<"ITUEM2 "<<rtcSeconds()<<" "<<companions[0x22]<<" "<<companions[0x23]<<" "
   <<companions[0x24]<<" "<<rtcSubticks()<<" "<<hostMs<<"\n";
  f.close();if(!f)throw Stop("clock state write failed");
  std::filesystem::rename(temp,path);
 }catch(...){std::filesystem::remove(temp);throw;}
 std::cerr<<"CLOCK STATE saved: "<<path<<"\n";
}
}
