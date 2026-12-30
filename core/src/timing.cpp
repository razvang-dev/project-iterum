#include "timing.hpp"
#include <algorithm>
namespace iterum {
namespace {
enum class Kind{Sdram,Flash,Controller,Peripheral};
Kind kindOf(uint32_t pa){
 if(pa<0x08000000u)return Kind::Flash;
 if(pa>=0x0a000000u&&pa<0x0c000000u)return Kind::Sdram;
 return pa<0x0a000000u?Kind::Controller:Kind::Peripheral;
}
constexpr unsigned dataFillSdram=20,codeFillSdram=17;
constexpr unsigned writeBack=33,rowRead=8,rowWrite=11,cleanDirty=7,controllerCycles=4;
constexpr unsigned drainWord=610,drainPart=508; // hundredths of a cycle
// Ticks of the peripheral bus an access takes, by block. The slower blocks take
// some of the CPU's cycles as well, up to the bus's next edge.
unsigned busTicks(uint32_t pa,bool write,unsigned divider){
 auto with=[&](unsigned ticks,unsigned cycles){return ticks+(cycles+divider-1)/divider;};
 if(pa>=0x0c004000u&&pa<0x0c008000u)return write?6:8;             // on-chip RAM
 if(pa>=0x0c120000u&&pa<0x0c130000u)return write?5:7;             // timers, DMA, clocks, GPIO, LCD
 if(pa>=0x0c14b000u&&pa<0x0c14c000u&&!write)return with(7,9);     // chip revision
 return write?with(3,25):with(6,21);                              // DPLLs, interrupt groups, mailbox
}
}
bool MemoryTiming::openRow(uint32_t pa){
 auto& r=row[(pa>>22)&3];uint32_t want=(pa&~1023u)|1;
 if(r==want)return false;
 r=want;return true;
}
// Accesses start on an edge of the bus clock. The core goes on eight of its own
// cycles after an edge that comes 3 (read) or 2 (write) ticks before the last.
uint64_t MemoryTiming::peripheral(uint32_t pa,bool write,uint64_t from){
 uint64_t edge=(std::max(from,busFree)+busDivider-1)/busDivider;
 unsigned ticks=busTicks(pa,write,busDivider),early=write?2:3;
 busFree=(edge+ticks+(write?2:1)+(busDivider<=3))*busDivider;
 return (edge+ticks-early)*busDivider+8;
}
// Waits for the write buffer, then reads; when the core goes on.
uint64_t MemoryTiming::uncachedRead(uint32_t pa,unsigned width,uint64_t now){
 const bool held=empty>now;now=std::max(now,empty);waiting=0;
 switch(kindOf(pa)){
 case Kind::Sdram:return now+(width==4?13:12)+(openRow(pa)?rowRead:0);
 case Kind::Flash:return now+(width==4?27:24);
 case Kind::Controller:return now+controllerCycles;
 default:break;
 }
 return peripheral(pa,false,held?now+1:now);
}
uint64_t MemoryTiming::writeDone(uint32_t pa,unsigned width,uint64_t from){
 switch(kindOf(pa)){
 case Kind::Sdram:{unsigned t=drainFraction+(width==4?drainWord:drainPart);drainFraction=t%100;return from+t/100+(openRow(pa)?rowWrite:0);}
 case Kind::Peripheral:return peripheral(pa,true,from);
 default:return from+controllerCycles;
 }
}
uint64_t MemoryTiming::fill(uint32_t pa,bool victimDirty,bool instruction,uint64_t now){
 now=std::max(now,empty);waiting=0;
 if(victimDirty){now+=writeBack;++writeBacks;}
 switch(kindOf(pa)){
 case Kind::Sdram:return now+(instruction?codeFillSdram:dataFillSdram)+(openRow(pa)?rowRead:0);
 case Kind::Flash:return now+(instruction?codeFillFlash:dataFillFlash);
 default:for(unsigned i=0;i<4;i++)now=uncachedRead((pa&~15u)+4*i,4,now);return now;
 }
}
unsigned MemoryTiming::fetch(uint32_t mva,uint32_t pa,bool cached,unsigned width,uint64_t now){
 if(!cached){
  // No cache, no bursts. A jump drops the two instructions already fetched.
  uint64_t t=now;
  if(mva!=nextFetch)for(unsigned i=0;i<2;i++)t=uncachedRead(pa,width,t);
  nextFetch=mva+width;return unsigned(uncachedRead(pa,width,t)-now);
 }
 if((mva|15u)==line)return 0;
 unsigned set=(mva>>4)&(codeSets-1);uint32_t tag=(mva&~15u)|1;auto& s=code[set];line=mva|15u;
 if(s[0]==tag||s[1]==tag)return 0;
 ++codeMisses;s[codeVictim[set]]=tag;codeVictim[set]^=1;
 return unsigned(fill(pa,false,true,now)-now);
}
int MemoryTiming::findData(uint32_t mva) const{
 const auto& s=data[(mva>>4)&(dataSets-1)];uint32_t tag=(mva&~15u)|1;
 return (s[0]&~2u)==tag?0:(s[1]&~2u)==tag?1:-1;
}
unsigned MemoryTiming::load(uint32_t mva,uint32_t pa,bool cached,unsigned width,uint64_t now){
 if(!cached)return unsigned(uncachedRead(pa,width,now)-now);
 if(findData(mva)>=0)return 0;
 unsigned set=(mva>>4)&(dataSets-1);auto& victim=data[set][dataVictim[set]];dataVictim[set]^=1;
 bool wasDirty=victim&2;if(wasDirty)--dirty;
 victim=(mva&~15u)|1;++dataMisses;
 return unsigned(fill(pa,wasDirty,false,now)-now);
}
// Stores never bring a line in. One that hits a write-back line stays there;
// any other goes to the write buffer, or straight out if the page has none.
unsigned MemoryTiming::store(uint32_t mva,uint32_t pa,bool cached,bool buffered,unsigned width,uint64_t now){
 if(cached){
  int way=findData(mva);
  if(way>=0&&buffered){auto& t=data[(mva>>4)&(dataSets-1)][unsigned(way)];if(!(t&2)){t|=2;++dirty;}return 0;}
 }else if(!buffered){
  uint64_t t=std::max(now,empty);waiting=0;return unsigned(writeDone(pa,width,t)-now);
 }
 uint64_t t=now;
 while(waiting&&leaves[head]<=t){head=(head+1)%bufferDepth;--waiting;}
 if(waiting==bufferDepth){t=std::max(t,leaves[head]);head=(head+1)%bufferDepth;--waiting;}
 issued=std::max(t,empty);empty=writeDone(pa,width,issued);
 leaves[(head+waiting)%bufferDepth]=empty;++waiting;
 return unsigned(t-now);
}
unsigned MemoryTiming::walk(uint32_t first,uint32_t second,bool twoLevels,uint64_t now){
 uint64_t t=uncachedRead(first,4,now);if(twoLevels)t=uncachedRead(second,4,t)+2;
 busFree=std::max(busFree,t+2);return unsigned(t-now);
}
unsigned MemoryTiming::clean(unsigned set,unsigned way,bool invalidate){
 auto& t=data[set][way];unsigned n=8;
 if((t&3)==3){t&=~2u;--dirty;n+=cleanDirty;}
 if(invalidate)t=0;
 return n;
}
unsigned MemoryTiming::cacheOperation(unsigned crm,unsigned op2,uint32_t v,uint64_t now){
 auto dropCode=[&]{for(auto& s:code)s={};line=0;};
 auto dropData=[&]{for(auto& s:data)s={};dirty=0;};
 switch(crm<<4|op2){
 case 0x50:dropCode();return 6;
 case 0x51:{auto& s=code[(v>>4)&(codeSets-1)];for(auto& t:s)if(t==((v&~15u)|1))t=0;line=0;return 5;}
 case 0x60:dropData();return 5;
 case 0x70:dropCode();dropData();return 5;
 case 0x61:{int way=findData(v);if(way>=0){auto& t=data[(v>>4)&(dataSets-1)][unsigned(way)];if(t&2)--dirty;t=0;}return 5;}
 case 0xa0:{unsigned n=8+8*dirty;for(auto& s:data)for(auto& t:s)t&=~2u;dirty=0;return n;}
 case 0xa1:case 0xe1:{int way=findData(v);return way<0?8:clean((v>>4)&(dataSets-1),unsigned(way),crm==14);}
 case 0xa2:case 0xe2:return clean((v>>4)&(dataSets-1),v>>31,crm==14);
 case 0xa4:return std::max(5u,issued>now?unsigned(issued-now):0u); // until the last write has begun
 default:return 5;
 }
}
int MemoryTiming::TLB::find(uint32_t mva) const{
 for(unsigned i=0;i<entries;i++)if(serial[i]&&(mva&mask[i])==base[i])return int(i);
 return -1;
}
// The victim moves on by one a miss from the last flush on. Once entry 63 has
// been taken it runs freely with the clock, until the next flush.
unsigned MemoryTiming::TLB::take(uint32_t mva,uint32_t span,uint64_t now){
 unsigned slot=counting?unsigned((now-since)%entries):victim;
 if(!counting&&++victim==entries){counting=true;since=now;}
 mask[slot]=~(span-1);base[slot]=mva&mask[slot];
 if(!++next)++next;
 serial[slot]=next;return slot;
}
void MemoryTiming::TLB::flush(){serial.fill(0);victim=0;counting=false;}
void MemoryTiming::TLB::drop(uint32_t mva){int i=find(mva);if(i>=0)serial[unsigned(i)]=0;}
}
