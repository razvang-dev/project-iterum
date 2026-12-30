#pragma once
#include "cpu.hpp"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>
namespace iterum {
// Explicit debugger-style mailbox; not an emulated hardware register. Native
// guest helper owns the single aligned page and performs real RFs operations.
// No general RAM read/write interface. Disabled unless explicitly requested.
class StorageBridge {
 static constexpr size_t page=4096,dataOffset=1088,maxData=page-dataOffset;
 const std::array<uint8_t,16> magic={'I','T','E','R','U','M','S','T','O','R','E','0','2','1','!','!'};
 CPU& cpu;
 uint32_t sequence=0;
 size_t locate()const{
  const auto& r=cpu.bus.ram;size_t found=r.size();
  for(size_t a=0;a+page<=r.size();a+=page){
   if(!std::equal(magic.begin(),magic.end(),r.begin()+a)||little(r.data()+a+16,4)!=1)continue;
   if(found!=r.size())throw std::invalid_argument("multiple bridge pages; restart and launch a single helper");
   found=a;
  }
  return found;
 }
 static void put(uint8_t* p,uint32_t n){for(unsigned k=0;k<4;k++)p[k]=uint8_t(n>>(k*8));}
public:
 struct Result {int32_t error;uint32_t arg;Bytes data;};
 explicit StorageBridge(CPU& c):cpu(c){}
 bool available()const{return locate()!=cpu.bus.ram.size();}
 bool idle()const{auto a=locate();return a!=cpu.bus.ram.size()&&little(cpu.bus.ram.data()+a+20,4)==0;}
 Result request(const Bytes& payload,uint64_t limit){
  if(payload.size()>page-28||payload.size()<16)throw std::invalid_argument("invalid storage request length");
  if(cpu.cacheData)throw std::invalid_argument("storage bridge requires default timing-only cache");
  auto& r=cpu.bus.ram;const auto a=locate();
  if(a==r.size())throw std::invalid_argument("native storage service not running");
  if(little(r.data()+a+20,4)!=0)throw std::invalid_argument("storage bridge busy; restart helper if stalled");
  const uint32_t op=little(payload.data(),4),len=little(payload.data()+12,4);
  if(op<1||op>10||len>maxData||payload.size()<16||(len&&payload.size()<dataOffset-28+len))throw std::invalid_argument("invalid storage operation");
  auto* p=r.data()+a;std::fill(p+28,p+page,0);std::copy(payload.begin(),payload.end(),p+28);put(p+24,++sequence);put(p+20,1);
  const auto start=cpu.boardTime();const auto epoch=cpu.bus.restarts;
  // Run the genuine guest scheduler while the service completes the request.
  while(cpu.boardTime()-start<1040000000ull&&cpu.boardTime()<limit){
   cpu.run(std::min<uint64_t>(10400000ull,limit-cpu.boardTime()));
   if(cpu.bus.restarts!=epoch||!std::equal(magic.begin(),magic.end(),p)||little(p+24,4)!=sequence)
    throw std::invalid_argument("native service terminated or phone restarted");
   if(little(p+20,4)==3){
    uint32_t n=little(p+40,4);if(n>maxData)throw std::invalid_argument("invalid storage bridge reply length");
    Result result{int32_t(little(p+32,4)),little(p+36,4),Bytes(p+dataOffset,p+dataOffset+n)};
    put(p+20,0);return result;
   }
  }
  // Never overwrite a pending or ambiguous request: it might still execute.
  throw std::invalid_argument("storage request timed out; check guest service; operation outcome may be unknown");
 }
};
}
