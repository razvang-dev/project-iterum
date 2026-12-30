#include "cpu.hpp"
#include <iomanip>
#include <algorithm>
#include <iostream>
namespace iterum {
std::string hex32(uint32_t n){std::ostringstream s;s<<"0x"<<std::hex<<std::setw(8)<<std::setfill('0')<<n;return s.str();}
static uint32_t mask(unsigned n){return n==4?~0u:(1u<<(8*n))-1;}
namespace {
inline uint32_t hostLoad(const uint8_t* p,unsigned n){
 if(n==4)return uint32_t(p[0])|uint32_t(p[1])<<8|uint32_t(p[2])<<16|uint32_t(p[3])<<24;
 if(n==2)return uint32_t(p[0])|uint32_t(p[1])<<8;
 return p[0];
}
inline void hostStore(uint8_t* p,unsigned n,uint32_t v){
 p[0]=uint8_t(v);if(n>=2)p[1]=uint8_t(v>>8);if(n==4){p[2]=uint8_t(v>>16);p[3]=uint8_t(v>>24);}
}
// Instruction classes that bits 27-20 and 7-4 identify without ambiguity.
// Everything else falls through the complete decoder below.
enum ArmClass:uint8_t{AnyClass,DataClass,SingleClass,BlockClass,BranchClass};
constexpr std::array<uint8_t,4096> makeArmClasses(){
 std::array<uint8_t,4096> t{};
 for(unsigned i=0;i<4096;i++){
  uint32_t w=((i&0xff0)<<16)|((i&15)<<4);
  if((w&0x0e000000)==0x0a000000)t[i]=BranchClass;
  else if((w&0x0e000000)==0x08000000)t[i]=BlockClass;
  else if((w&0x0c000000)==0x04000000)t[i]=SingleClass;
  else if((w&0x0c000000)==0){
   bool extension=(w&0x0e000090)==0x90,status=(w&0x01900000)==0x01000000;
   if(!extension&&!status)t[i]=DataClass;
  }
 }
 return t;
}
// Worked out by the compiler: clang 17 left the table empty when this ran at
// startup, which was exact but slow.
constexpr std::array<uint8_t,4096> armClasses=makeArmClasses();
static_assert(armClasses[0x1a0]==DataClass&&armClasses[0x590]==SingleClass&&armClasses[0x890]==BlockClass&&armClasses[0xa00]==BranchClass);
}
uint8_t* Bus::hostPage(uint32_t a,bool writing){
 a&=~1023u;
 if(a>=0x0a000000&&a-0x0a000000u<ram.size())return ram.data()+(a-0x0a000000u);
 if(writing)return nullptr;
 for(size_t j=0;j<image.banks.size();++j){
  const auto& b=image.model.flash[j];if(a<b.base||a-b.base>=b.size)continue;
  if(bringup&&(flashState[j]==3||flashStatus[j]||erase[j].active||programming(j)))return nullptr;
  auto& bank=flashOverlay[j].empty()?image.banks[j]:flashOverlay[j];
  return a-b.base+1024<=bank.size()?bank.data()+(a-b.base):nullptr;
 }
 return nullptr;
}
bool Bus::deviceAt(uint32_t a) const{
 if(a>=0x0a000000&&a-0x0a000000u<ram.size())return false;            // SDRAM
 for(size_t j=0;j<image.banks.size();++j){const auto& b=image.model.flash[j];if(a>=b.base&&a-b.base<b.size)return false;} // NOR
 if(image.model.hotSwap&&a>=0x0c000000&&a-0x0c000000u<internal.size())return false; // internal SRAM
 return true;                                                        // CBUS/UEM/ASIC register
}
void CPU::fastFill(std::array<FastPage,1024>& set,uint32_t va,uint32_t pa,bool writing){
 if(!cacheTranslations)return;
 if(auto* host=bus.hostPage(pa,writing)){
  auto& tlb=&set==&fastFetch?timing.codeTLB:timing.dataTLB;
  int slot=measured&&(cpControl&1)?tlb.find(modified(va)):-1;
  set[(va>>10)&1023]={(va&~1023u)|(asUser()?2u:1u),bus.mapEpoch,host,pa&~1023u,slot<0?0:tlb.serial[unsigned(slot)],uint8_t(slot<0?0:slot),lastWalk.attributes};
 }
}
uint32_t Bus::read(uint32_t a,unsigned n){
 ++reads;
 if(a>=0x0a000000&&uint64_t(a-0x0a000000)+n<=ram.size())return little(ram.data()+a-0x0a000000,n);
 for(size_t j=0;j<image.banks.size();++j){
  const auto& b=image.model.flash[j];if(a>=b.base&&uint64_t(a-b.base)+n<=b.size){
   uint32_t output;if(bringup&&(flashState[j]==3||flashStatus[j]||erase[j].active||programming(j))&&diagnosticRead(a,n,output))return output;
   return little((flashOverlay[j].empty()?image.banks[j]:flashOverlay[j]).data()+a-b.base,n);
  }
 }

 // The interrupt controller answers alike until an event; so does on-chip RAM.
 const bool controllerRead=a>=0x0c120100&&a<0x0c120280,onChip=a>=0x0c004000&&a<0x0c008000;
 if(!controllerRead&&!onChip)++restlessReads;
 irqNext=0;uint32_t output;if(bringup&&diagnosticRead(a,n,output))return output;
 if(std::string(image.model.name)=="NEM-4"&&a>=0x0c004000&&a<0x0c008000&&((a&2047)+n<=2048))return little(internal.data()+(a&2047),n);
 if(controller&&n==4&&a>=0x08000000&&a<0x08000080&&!(a&3)){
  // As a running phone reads them. +00's low half is a status whose bit 11 is
  // up while +04 bit 6 is; bits 24 and 28-30 of the chip selects read 0.
  auto word=[&](uint32_t off){auto at=memctl.find(0x08000000+off);return at==memctl.end()?0u:at->second;};
  const auto& v=image.model.values();
  switch(const uint32_t off=a&127){
  case 0x00:return (word(0)&0xffff0000u)|0x1040u|(word(4)&0x40?0x800u:0);
  case 0x14:case 0x18:case 0x1c:return word(off)&~0x71000000u;
  case 0x0c:return v.memctl0c|(word(4)&0x800);
  case 0x2c:case 0x6c:return v.memctl2c;
  case 0x3c:case 0x7c:return 0x001ff5ffu;
  case 0x4c:return v.memctl4c;
  case 0x48:return word(8);
  case 0x5c:return word(0x1c)&~0x71000000u;
  default:return word(off);
  }
 }
 throw Stop("unmodelled read "+hex32(a)+" width="+std::to_string(n));
}
void Bus::write(uint32_t a,unsigned n,uint32_t v){
 ++writes;
 if(a>=0x0a000000&&uint64_t(a-0x0a000000)+n<=ram.size()){for(unsigned k=0;k<n;++k)ram[a-0x0a000000+k]=uint8_t(v>>(k*8));return;}
 irqNext=0;if(bringup&&diagnosticWrite(a,n,v))return;
 auto put=[&](Bytes& b,uint32_t off){for(unsigned k=0;k<n;++k)b[off+k]=uint8_t(v>>(k*8));};
 if(std::string(image.model.name)=="NEM-4"&&a>=0x0c004000&&a<0x0c008000&&((a&2047)+n<=2048)){put(internal,a&2047);return;}
 if(controller&&n==4&&(a==0x08000000||a==0x08000004||a==0x08000008||a==0x08000010||a==0x08000014||a==0x08000018||a==0x0800001c)){memctl[a]=v;return;}
 throw Stop("unmodelled write "+hex32(a)+" width="+std::to_string(n)+" value="+hex32(v&mask(n)));
}
static unsigned statusBank(unsigned mode) {
 switch(mode&31){case 0x10:case 0x1f:return 0;case 0x11:return 1;case 0x12:return 2;case 0x13:return 3;case 0x17:return 4;case 0x1b:return 5;default:throw Stop("invalid processor mode");}
}
void CPU::setStatus(uint32_t value){
 auto old=statusBank(cpsr),next=statusBank(value);
 if(old!=next){
  stackLink[old]={r[13],r[14]};
  if(old==1||next==1){
   auto& sink=old==1?fiqHigh:ordinaryHigh;auto& source=next==1?fiqHigh:ordinaryHigh;
   for(unsigned j=0;j<5;++j){sink[j]=r[8+j];r[8+j]=source[j];}
  }
  r[13]=stackLink[next][0];r[14]=stackLink[next][1];
 }
 cpsr=value;
}
uint32_t& CPU::spsr(){auto b=statusBank(cpsr);if(!b)throw Stop("SPSR unavailable in user/system mode");return savedStatus[b];}
void CPU::exception(unsigned mode,uint32_t vector,uint32_t link){
 waiting=false;auto old=cpsr;setStatus((cpsr&~0x3fu)|mode|0x80u|(mode==0x11?0x40u:0u));spsr()=old;r[14]=link;r[15]=vector|((cpControl&0x2000)?0xffff0000u:0u);
}
bool CPU::condition(unsigned c)const{
 const bool n=cpsr>>31,z=(cpsr>>30)&1,k=(cpsr>>29)&1,v=(cpsr>>28)&1;
 switch(c){case 0:return z;case 1:return !z;case 2:return k;case 3:return !k;case 4:return n;case 5:return !n;case 6:return v;case 7:return !v;case 8:return k&&!z;case 9:return !k||z;case 10:return n==v;case 11:return n!=v;case 12:return !z&&n==v;case 13:return z||n!=v;case 14:return true;default:throw Stop("reserved ARM condition");}
}
struct Shift {uint32_t value;bool carry;};
#if defined(__GNUC__)
#define ITERUM_SHIFT __attribute__((always_inline))
#else
#define ITERUM_SHIFT
#endif
ITERUM_SHIFT static inline Shift sh(uint32_t x,unsigned type,unsigned count,bool c,bool immediate){
 if(!count){if(!immediate||type==0)return{x,c};if(type==3)return{(uint32_t(c)<<31)|(x>>1),bool(x&1)};count=32;}
 if(type==0)return{count<32?x<<count:0,count<=32?bool((x>>(32-count))&1):false};
 if(type==1)return{count<32?x>>count:0,count<=32?bool((x>>(count-1))&1):false};
 if(type==2){bool sign=x>>31;if(count>=32)return{sign?~0u:0u,sign};return{(x>>count)|(sign?(~0u<<(32-count)):0),bool((x>>(count-1))&1)};}
 count%=32;if(!count)return{x,bool(x>>31)};return{(x>>count)|(x<<(32-count)),bool((x>>(count-1))&1)};
}
CPU::Translation CPU::walk(uint32_t va){
 uint32_t mva=va<0x02000000u?va|fcse:va;
 const uint32_t firstAt=(ttbr&0xffffc000u)|((mva>>20)*4);uint32_t first=bus.read(firstAt,4),secondAt=0,entry=first;
 unsigned kind=first&3,domain=(first>>5)&15,ap=0;uint32_t physical=0,span=0;
 auto fault=[&](unsigned status)->Translation{fsr=status|(domain<<4);far=va;throw MMUFault("MMU fault VA="+hex32(va)+" FSR="+hex32(fsr));};
 if(kind==2){physical=(first&0xfff00000u)|(mva&0xfffffu);ap=(first>>10)&3;span=1u<<20;}
 else if(kind==1||kind==3){
  uint32_t base=kind==1?(first&0xfffffc00u):(first&0xfffff000u);
  uint32_t off=kind==1?((mva>>12)&255)*4:((mva>>10)&1023)*4;
  secondAt=base+off;uint32_t second=bus.read(secondAt,4);entry=second;unsigned page=second&3;
  if(page==1){physical=(second&0xffff0000u)|(mva&65535);ap=(second>>(4+2*((mva>>14)&3)))&3;span=65536;}
  else if(page==2){physical=(second&0xfffff000u)|(mva&4095);ap=(second>>(4+2*((mva>>10)&3)))&3;span=4096;}
  else if(page==3&&kind==3){physical=(second&0xfffffc00u)|(mva&1023);ap=(second>>4)&3;span=1024;}
  else return fault(7);
 }else return fault(5);
 return {mva&~1023u,physical&~1023u,span,uint8_t(domain),uint8_t(ap),uint8_t(kind),true,tlbGeneration,uint8_t((entry>>2)&3),firstAt,secondAt};
}
uint32_t CPU::permission(uint32_t va,bool writing,const Translation& t){
 auto fault=[&](unsigned status)->uint32_t{fsr=status|(t.domain<<4);far=va;throw MMUFault("MMU fault VA="+hex32(va)+" FSR="+hex32(fsr));};
 uint32_t physical=t.physicalPart|(va&1023u);
 unsigned policy=(dacr>>(t.domain*2))&3;
 if(policy==3)return physical;
 if(policy!=1)return fault(t.kind==2?9:11);
 bool user=asUser(),allowed=false;
 switch(t.ap){case 0:if(!writing){bool sys=cpControl&0x100,rom=cpControl&0x200;allowed=(!user&&sys&&!rom)||(rom&&!sys);}break;case 1:allowed=!user;break;case 2:allowed=!user||!writing;break;case 3:allowed=true;break;}
 if(!allowed)return fault(t.kind==2?13:15);
 return physical;
}
uint32_t CPU::translate(uint32_t va,bool writing){
 if(!(cpControl&1))return va;
 return permission(va,writing,walk(va));
}
uint32_t CPU::translateCached(uint32_t va,bool writing,bool instruction){
 if(!(cpControl&1)){lastWalk=Translation();lastWalk.span=1u<<20;return va;}
 if(!cacheTranslations){lastWalk=walk(va);return permission(va,writing,lastWalk);}
 uint32_t mva=va<0x02000000u?va|fcse:va,part=mva&~1023u;
 auto& tlb=instruction?instructionTLB:dataTLB;
 auto& t=tlb[((part>>10)^(part>>20))%tlb.size()];
 if(t.valid&&t.generation==tlbGeneration&&t.virtualPart==part){++tlbHits;lastWalk=t;return permission(va,writing,t);}
 ++tlbMisses;auto candidate=walk(va);auto pa=permission(va,writing,candidate);t=lastWalk=candidate;
 if(cycleTiming&&!measured)stepMemCycles+=(candidate.kind==2?1u:2u)*memWalk; // descriptor reads of the walk
 if(candidate.span==1u<<20)sectionsCached=true;
 return pa;
}
void CPU::invalidateTLB(unsigned crm,bool single,uint32_t address){
 ++bus.mapEpoch;
 for(auto* tlb:{&timing.codeTLB,&timing.dataTLB}){
  if(crm==(tlb==&timing.codeTLB?6u:5u))continue;
  if(single)tlb->drop(address);else tlb->flush();
 }
 // Whole-TLB operations, and single entries while sections are held, drop
 // everything: more misses than the guest asked for, never a stale entry.
 if(!single||sectionsCached){++tlbGeneration;sectionsCached=false;return;}
 for(uint32_t g=0,base=address&~65535u;g<64;g++){
  uint32_t part=base+g*1024;size_t slot=((part>>10)^(part>>20))%instructionTLB.size();
  auto drop=[&](Translation& t){if(t.virtualPart==part&&((address&~(t.span-1))==(part&~(t.span-1))))t.valid=false;};
  if(crm==5||crm==7)drop(instructionTLB[slot]);
  if(crm==6||crm==7)drop(dataTLB[slot]);
 }
}
// What an access costs under measured timing: a walk if the 64-entry TLB does
// not hold the page, then the cache, the write buffer or the bus.
void CPU::charge(Access kind,uint32_t va,uint32_t pa,unsigned attributes,unsigned width,FastPage* page,const Translation* found){
 const uint32_t mva=modified(va);
 if(!measured){ // a remembered page is always memory
  chargeMem(mva,uint8_t(((attributes>>1)&1)|((attributes&1)<<1)),kind==Access::Fetch,kind==Access::Store,!page&&bus.deviceAt(pa));return;
 }
 const bool code=kind==Access::Fetch,mapped=cpControl&1;
 if(code&&timing.lastFetchLine(mva)&&(cpControl&0x1000))return;
 timing.busDivider=bus.peripheralDivider();
 if(mapped){
  auto& tlb=code?timing.codeTLB:timing.dataTLB;
  if(!page||!page->serial||tlb.serial[page->slot]!=page->serial){
   int slot=tlb.find(mva);
   if(slot<0){
    Translation t;if(found&&found->firstEntry)t=*found;else t=walk(va);
    spent+=timing.walk(t.firstEntry,t.secondEntry,t.kind!=2,now());
    slot=int(tlb.take(mva,t.span,now()));
   }
   if(page){page->slot=uint8_t(slot);page->serial=tlb.serial[unsigned(slot)];}
  }
 }
 if(code)spent+=timing.fetch(mva,pa,(cpControl&0x1000)&&(!mapped||(attributes&2)),width,now());
 else if(kind==Access::Load)spent+=timing.load(mva,pa,mapped&&(cpControl&4)&&(attributes&2),width,now());
 else spent+=timing.store(mva,pa,mapped&&(cpControl&4)&&(attributes&2),mapped&&(attributes&1),width,now());
}
// The backing pointer is deliberately obtained again on write-back instead of
// retaining a host pointer across reset or NOR overlay replacement.
uint32_t CPU::readContents(uint32_t va,uint32_t pa,unsigned width,unsigned attributes,bool code){
 auto backing=[&](uint32_t address,bool writing)->uint8_t*{auto* p=bus.hostPage(address,writing);return p?p+(address&1023):nullptr;};
 uint32_t mva=modified(va);bool mapped=cpControl&1;
 if((mva&15)+width<=16){
  if(code&&(cpControl&0x1000)&&(!mapped||(attributes&2))){
   if(auto* l=codeContents.fill(mva,pa,backing))return codeContents.get(*l,mva,width);
  }else if(!code&&mapped&&(cpControl&4)&&(attributes&2)){
   if(auto* l=dataContents.fill(mva,pa,backing))return dataContents.get(*l,mva,width);
  }
 }
 return bus.read(pa,width);
}
bool CPU::writeContents(uint32_t va,uint32_t pa,unsigned width,unsigned attributes,uint32_t val){
 uint32_t mva=modified(va);
 if(!(cpControl&1)||!(cpControl&4)||!(attributes&2)||(mva&15)+width>16||!bus.hostPage(pa,true))return false;
 // Write allocate on reads only, as measured on the phone.
 if(auto* l=dataContents.find(mva)){
  dataContents.put(*l,mva,width,val);
  if(attributes&1){l->dirty=true;return true;}
 }
 return false; // write-through or write miss: send to memory
}
void CPU::maintainContents(unsigned crm,unsigned op2,uint32_t value){
 auto backing=[&](uint32_t address,bool writing)->uint8_t*{auto* p=bus.hostPage(address,writing);return p?p+(address&1023):nullptr;};
 if(crm==5||crm==7)codeContents.maintain(crm==7?0:op2,value,false,true,backing);
 if(crm==6||crm==7||crm==10||crm==14)if(op2<=2)dataContents.maintain(crm==7?0:op2,value,crm==10||crm==14,crm!=10,backing);
}
inline uint32_t CPU::read(uint32_t va,unsigned width){
 ++stepAccesses;
 if(auto* f=fastPath(fastRead,va)){
  if(measured||cycleTiming)charge(Access::Load,va,f->physical|(va&1023),f->attributes,width,f,nullptr);
  return cacheData?readContents(va,f->physical|(va&1023),width,f->attributes,false):hostLoad(f->host+(va&1023),width);
 }
 auto pa=translateCached(va,false,false);const auto found=lastWalk;
 if(measured||cycleTiming)charge(Access::Load,va,pa,found.attributes,width,nullptr,&found);
 auto v=cacheData?readContents(va,pa,width,found.attributes,false):bus.read(pa,width);fastFill(fastRead,va,pa,false);return v;
}
inline uint32_t CPU::fetch(uint32_t va,unsigned width){
 if(auto* f=fastPath(fastFetch,va)){
  if(measured||cycleTiming)charge(Access::Fetch,va,f->physical|(va&1023),f->attributes,width,f,nullptr);
  return cacheData?readContents(va,f->physical|(va&1023),width,f->attributes,true):hostLoad(f->host+(va&1023),width);
 }
 auto oldFsr=fsr,oldFar=far;
 try{
  auto pa=translateCached(va,false,true);const auto found=lastWalk;
  if(measured||cycleTiming)charge(Access::Fetch,va,pa,found.attributes,width,nullptr,&found);
  auto v=cacheData?readContents(va,pa,width,found.attributes,true):bus.read(pa,width);fastFill(fastFetch,va,pa,false);return v;
 }catch(MMUFault& e){ifsr=fsr;fsr=oldFsr;far=oldFar;e.fetch=true;throw;}
}
inline void CPU::write(uint32_t va,unsigned width,uint32_t val){
 storing=true;++effects;++stepAccesses;
 if(auto* f=fastPath(fastWrite,va)){
  if(measured||cycleTiming)charge(Access::Store,va,f->physical|(va&1023),f->attributes,width,f,nullptr);
  if(!cacheData||!writeContents(va,f->physical|(va&1023),width,f->attributes,val)) {hostStore(f->host+(va&1023),width,val);} return;
 }
 auto pa=translateCached(va,true,false);const auto found=lastWalk;
 if(measured||cycleTiming)charge(Access::Store,va,pa,found.attributes,width,nullptr,&found);
 if(!cacheData||!writeContents(va,pa,width,found.attributes,val)) {bus.write(pa,width,val);} fastFill(fastWrite,va,pa,true);
}
// Turn one memory access into a stall cost. Cacheable reads/fetches consult the
// matching cache tag model and pay a line fill only on a miss; uncacheable ones
// (MMIO, or anything while the MMU or the relevant cache is off) pay the bus
// latency every time. Bufferable writes post to the write buffer and don't
// stall; non-bufferable writes stall for the external access.
void CPU::chargeMem(uint32_t mva,uint8_t cb,bool instruction,bool writing,bool device){
 bool mmu=cpControl&1;
 uint32_t miss=device?memDevice:memUncached;
 if(writing){if(!(mmu&&(cb&2)))stepMemCycles+=miss;return;} // bufferable write: no stall
 bool cacheOn=instruction?(cpControl&(1u<<12)):(cpControl&(1u<<2));
 if(mmu&&cacheOn&&(cb&1)){if(!(instruction?icache:dcache).access(mva))stepMemCycles+=memLineFill;return;}
 // Uncacheable. Sequential instruction fetch streams through the prefetch
 // buffer / SDRAM page mode, so only entering a new 32-byte burst (or branching)
 // pays the latency; uncached data accesses pay it every time.
 if(instruction){uint32_t blk=mva>>5;if(blk!=lastFetchBlk){stepMemCycles+=miss;lastFetchBlk=blk;}return;}
 stepMemCycles+=miss;
}
// ARM9TDMI multiply timing: the integer unit does 8 bits of the multiplier per
// cycle with early termination once the remaining bits are all 0 or all 1. So a
// small multiplier settles in ~2 cycles, a full 32-bit one in ~5. This returns
// the issue latency in cycles (the accumulate/long variants add one on top).
static inline uint32_t armMulCycles(uint32_t rs){
 if(rs<0x100u||rs>=0xffffff00u)return 2;
 if(rs<0x10000u||rs>=0xffff0000u)return 3;
 if(rs<0x1000000u||rs>=0xff000000u)return 4;
 return 5;
}
// Alignment. The running system sets CP15 control bit 1, so an unaligned
// access is a data abort; with it clear the word around the address is used.
bool CPU::aligned(uint32_t va,unsigned width){
 if(!(va&(width-1)))return true;
 if(!bus.bringup)throw Stop("unaligned access "+hex32(va));
 if(cpControl&2){fsr=1;far=va;throw MMUFault("alignment fault VA="+hex32(va));}
 return false;
}
// A load's result is ready one cycle later (word) or two (byte, halfword); an
// instruction that needs it sooner waits. This finds out whether one does.
void CPU::waitFor(uint32_t w,bool thumbState){
 const unsigned x=resultRegister;
 if(resultAt<=retired){resultRegister=16;return;}
 bool uses=false;auto is=[&](unsigned n){uses|=n==x;};
 if(thumbState){
  unsigned d=w&7,m=(w>>3)&7,n=(w>>6)&7;
  switch(w>>13){
  case 0:is(m);if((w&0x1c00)==0x1800)is(n);break;
  case 1:if((w&0x1800))is((w>>8)&7);break;
  case 2:if((w&0xfc00)==0x4400){is((w>>3)&15);if((w&0x300)!=0x200&&(w&0x300)!=0x300)is(d|((w>>4)&8));}
   else if((w&0xfc00)==0x4000){is(d);is(m);}
   else if((w&0xf000)==0x5000){is(m);is(n);if((w&0xe00)<0x600)is(d);}
   break;
  case 3:is(m);if(!(w&0x800))is(d);break;
  case 4:if(w&0x1000){is(13);if(!(w&0x800))is((w>>8)&7);}else{is(m);if(!(w&0x800))is(d);}break;
  case 5:if((w&0xf000)==0xa000){if(w&0x800)is(13);}else{is(13);if((w&0xfe00)==0xb400)uses|=x<8&&((w>>x)&1);}break;
  case 6:if((w&0xf000)==0xc000){is((w>>8)&7);if(!(w&0x800))uses|=x<8&&((w>>x)&1);}break;
  default:break;}
 }else{
  unsigned rn=(w>>16)&15,rd=(w>>12)&15,rs=(w>>8)&15,rm=w&15;
  switch((w>>25)&7){
  case 0:
   if((w&0x90)==0x90){
    const bool swap=(w&0x0fb00ff0)==0x01000090,multiply=!(w&0x60)&&!swap;
    is(rm);
    // A multiply reads its accumulator only if it has one; SWP only loads Rd.
    if(multiply){is(rs);if(w&(1u<<21)){is(rd);if(w&(1u<<23))is(rn);}}
    else{is(rn);if(!swap&&!(w&(1u<<20)))is(rd);}
    break;}
   is(rm);if(w&16)is(rs);if((w&0x01a00000)!=0x01a00000)is(rn);break;
  case 1:if((w&0x01a00000)!=0x01a00000)is(rn);break;
  case 2:is(rn);if(!(w&(1u<<20)))is(rd);break;
  case 3:is(rn);is(rm);if(!(w&(1u<<20)))is(rd);break;
  case 4:is(rn);if(!(w&(1u<<20)))uses|=(w>>x)&1;break;
  case 7:if(!(w&(1u<<20)))is(rd);break;
  default:break;}
 }
 if(uses){spent+=uint32_t(resultAt-retired);resultRegister=16;}
}
namespace {
// Steps a multiplier takes for Rs: a byte at a time until the rest is all
// zeros, or for signed forms all ones.
unsigned multiplySteps(uint32_t rs,bool isSigned){
 for(unsigned n=1;n<4;n++){uint32_t top=rs>>(8*n);if(!top||(isSigned&&top==(0xffffffffu>>(8*n))))return n;}
 return 4;
}
}
bool CPU::maskRomEntry(){
 // Unreadable UPP mask ROM. Explicit bringup-only behavioral stand-in for
 // the known erased factory-record case, never a generic success return.
 // The table in ENOS (V4.10 for the QD, flash 0x2c873e) has a column for each
 // chip: +F28, +F2A and +F32 on the QD's in place of +CF4, +CF6 and +CFE, and
 // +908 before.
 if(!bus.bringup||(r[15]>>14)!=(0x58000000u>>14))return false;
 const uint32_t entry=r[15]>=0x58000f28&&r[15]<=0x58000f32?r[15]-0x234:r[15];
 if(translate(r[15],false)!=(r[15]-0x4c000000))return false;
 if(entry!=0x58000cf4&&entry!=0x58000cf6&&entry!=0x58000cfe&&entry!=0x58000908){
  if(bus.image.model.hotSwap)throw Stop("unknown mask-ROM routine "+hex32(r[15])+" lr="+hex32(r[14]));
  return false;
 }
 if(entry==0x58000908){ // the cipher unit's keys [assumed]; records are kept plain here
  const uint32_t target=r[14];cpsr=(cpsr&~32u)|((target&1)?32:0);
  r[15]=target&((target&1)?~1u:~3u);++instructions;++spent;stepPlain=true;++maskRomCalls;return true;
 }
 if(entry==0x58000cfe){
  // Supplied booting reference documents an unresolved leaf helper here.
  // Permit only this observed entry and record every approximate return.
  std::cerr<<"HYPOTHESIS: mask-ROM leaf +CFE, return 1 (unverified)\n";
 } else if(entry==0x58000cf6){
  // Called as (buffer, bytes, key in on-chip RAM, key bytes) with the same
  // wrapper as +CF4. The routine and any transform it applies are unknown;
  // the buffer is left as the guest wrote it.
  if((r[1]&7)||!r[1]||r[1]>0x400)throw Stop("unqualified mask-ROM +CF6 request");
  std::cerr<<"HYPOTHESIS: mask-ROM +CF6, "<<r[1]<<" bytes left unchanged (unverified) lr="<<hex32(r[14])<<"\n";
 } else if(r[3]==0x10&&r[1]&&!(r[1]&7)&&r[1]<=0x400){
  // The guest opens, with the same 16-byte key, records it sealed through
  // +CF6 earlier. Sealing left them unchanged here, so opening does too.
  std::cerr<<"HYPOTHESIS: mask-ROM +CF4, guest record of "<<r[1]<<" bytes opened unchanged (unverified) lr="<<hex32(r[14])<<"\n";
 } else {
 if(r[1]!=0x28||r[3]!=0x20)throw Stop("unqualified mask-ROM security record request");
 for(unsigned i=0;i<0x28;i++)if(read(r[0]+i,1)!=0xff)throw Stop("encrypted device record requires genuine mask-ROM implementation");
 std::array<uint8_t,40> record{};
 record[8]=0x12;record[9]=0x34;record[10]=0x50;
 std::copy(bus.deviceIdentity.begin(),bus.deviceIdentity.end(),record.begin()+13);
 unsigned sum=0;for(unsigned i=0;i<38;i++)sum+=record[i];
 record[38]=uint8_t(sum>>8);record[39]=uint8_t(sum);
 for(unsigned i=0;i<record.size();i++)write(r[0]+i,1,record[i]);
 }
 uint32_t target=r[14];r[0]=1;cpsr=(cpsr&~32u)|((target&1)?32:0);
 r[15]=target&((target&1)?~1u:~3u);++instructions;++spent;stepPlain=true;++maskRomCalls;return true;
}
void CPU::thumb(){
 if(maskRomEntry())return;
 uint32_t pc=r[15],next=pc+2,w=fetch(pc,2);opcode=w;
 if(measured&&resultRegister<16)waitFor(w,true);
 ++spent;
 // The result of a load is late by a cycle, or two for less than a word.
 auto late=[&](unsigned n,unsigned by){resultRegister=uint8_t(n);resultAt=now()+by;};
 auto fail=[&](){throw Undefined("unsupported Thumb instruction "+hex32(w));};
 auto nz=[&](uint32_t x){cpsr=(cpsr&0x3fffffffu)|(x&0x80000000u)|(x?0:0x40000000u);};
 auto nc=[&](Shift t){nz(t.value);cpsr=(cpsr&~(1u<<29))|(uint32_t(t.carry)<<29);return t.value;};
 auto add=[&](uint32_t a,uint32_t b,bool ci){uint64_t wide=uint64_t(a)+b+ci;uint32_t x=wide;nz(x);cpsr=(cpsr&0xcfffffffu)|(uint32_t(wide>>32)<<29)|((~(a^b)&(a^x)&0x80000000u)>>3);return x;};
 auto load=[&](uint32_t addr,unsigned width,bool sign){if(afterStore)++spent;afterStore=false;const bool whole=aligned(addr,width);uint32_t x=read(addr&~(width-1),width);if(!whole&&width==4)x=sh(x,3,(addr&3)*8,false,false).value;if(sign){if(width==1&&(x&128))x|=0xffffff00u;if(width==2&&(x&32768))x|=0xffff0000u;}return x;};
 auto store=[&](uint32_t addr,unsigned width,uint32_t val){aligned(addr,width);write(addr&~(width-1),width,val);};
 auto loadTo=[&](unsigned n,uint32_t addr,unsigned width,bool sign){r[n]=load(addr,width,sign);late(n,width==4?1:2);};
 unsigned d=w&7,m=(w>>3)&7,n=(w>>6)&7;bool carry=(cpsr>>29)&1;
 if((w&0xf800)==0x1800){uint32_t a=r[m],b=(w&0x400)?n:r[n];r[d]=(w&0x200)?add(a,~b,true):add(a,b,false);}
 else if((w&0xe000)==0){unsigned type=(w>>11)&3;if(type==3)fail();r[d]=nc(sh(r[m],type,(w>>6)&31,carry,true));}
 else if((w&0xe000)==0x2000){d=(w>>8)&7;unsigned imm=w&255;switch((w>>11)&3){case 0:r[d]=imm;nz(imm);break;case 1:add(r[d],~imm,true);break;case 2:r[d]=add(r[d],imm,false);break;case 3:r[d]=add(r[d],~imm,true);break;}}
 else if((w&0xfc00)==0x4000){uint32_t a=r[d],b=r[m],x=0;switch((w>>6)&15){
  case 0:x=a&b;break;case 1:x=a^b;break;case 2:++spent;r[d]=nc(sh(a,0,b&255,carry,false));goto done;case 3:++spent;r[d]=nc(sh(a,1,b&255,carry,false));goto done;case 4:++spent;r[d]=nc(sh(a,2,b&255,carry,false));goto done;
  case 5:r[d]=add(a,b,carry);goto done;case 6:r[d]=add(a,~b,carry);goto done;case 7:++spent;r[d]=nc(sh(a,3,b&255,carry,false));goto done;
  case 8:nz(a&b);goto done;case 9:r[d]=add(0,~b,true);goto done;case 10:add(a,~b,true);goto done;case 11:add(a,b,false);goto done;case 12:x=a|b;break;case 13:spent+=1+multiplySteps(a,true);stepMul=armMulCycles(a)-1;x=a*b;break;case 14:x=a&~b;break;case 15:x=~b;break;}
  r[d]=x;nz(x);
 }
 else if((w&0xfc00)==0x4400){unsigned hd=d|((w>>4)&8),hs=(w>>3)&15;auto tr=[&](unsigned j){return j==15?pc+4:r[j];};uint32_t b=tr(hs),a=tr(hd),x=0;switch((w>>8)&3){case 0:x=a+b;break;case 1:add(a,~b,true);goto done;case 2:x=b;break;case 3:if(w&128)fail();spent+=2;if(b&1)next=b&~1u;else{cpsr&=~32u;next=b&~3u;}goto done;}if(hd==15){next=x&~1u;spent+=2;}else r[hd]=x;}
 else if((w&0xf800)==0x4800){d=(w>>8)&7;loadTo(d,((pc+4)&~3u)+4*(w&255),4,false);}
 else if((w&0xf000)==0x5000){unsigned type=(w>>9)&7;uint32_t a=r[m]+r[n];switch(type){case 0:store(a,4,r[d]);break;case 1:store(a,2,r[d]);break;case 2:store(a,1,r[d]);break;case 3:loadTo(d,a,1,true);break;case 4:loadTo(d,a,4,false);break;case 5:loadTo(d,a,2,false);break;case 6:loadTo(d,a,1,false);break;case 7:loadTo(d,a,2,true);break;}}
 else if((w&0xe000)==0x6000){unsigned width=(w&0x1000)?1:4;uint32_t a=r[m]+((w>>6)&31)*width;if(w&0x800)loadTo(d,a,width,false);else store(a,width,r[d]);}
 else if((w&0xf000)==0x8000){uint32_t a=r[m]+2*((w>>6)&31);if(w&0x800)loadTo(d,a,2,false);else store(a,2,r[d]);}
 else if((w&0xf000)==0x9000){d=(w>>8)&7;uint32_t a=r[13]+4*(w&255);if(w&0x800)loadTo(d,a,4,false);else store(a,4,r[d]);}
 else if((w&0xf000)==0xa000){d=(w>>8)&7;r[d]=((w&0x800)?r[13]:((pc+4)&~3u))+4*(w&255);}
 else if((w&0xff00)==0xb000){uint32_t delta=4*(w&127);r[13]+=(w&128)?-delta:delta;}
 // An abort part way leaves every register as it was: nothing is written
 // until all accesses are done.
 else if((w&0xf600)==0xb400){
  bool pop=w&0x800,extra=w&256;unsigned list=w&255,count=extra;for(unsigned j=0;j<8;j++)count+=(list>>j)&1;if(!count)fail();
  uint32_t a=pop?r[13]:r[13]-count*4,values[8]{};const uint32_t end=pop?a+count*4:a;
  spent+=pop&&extra?count+3:count>1?count-1:1;
  for(unsigned j=0;j<8;j++)if(list&(1u<<j)){if(pop)values[j]=load(a,4,false);else store(a,4,r[j]);a+=4;}
  if(extra){if(pop)next=load(a,4,false)&~1u;else store(a,4,r[14]);}
  if(pop)for(unsigned j=0;j<8;j++)if(list&(1u<<j)){r[j]=values[j];if(count>1&&!extra)late(j,1);}
  r[13]=end;if(count==1)storing=false;
 }
 else if((w&0xf000)==0xc000){
  unsigned base=(w>>8)&7,list=w&255,count=0;if(!list)fail();uint32_t a=r[base],values[8]{};bool ld=w&0x800;
  for(unsigned j=0;j<8;j++)if(list&(1u<<j)){if(ld)values[j]=load(a,4,false);else store(a,4,r[j]);a+=4;++count;}
  spent+=count>1?count-1:1;
  if(ld)for(unsigned j=0;j<8;j++)if(list&(1u<<j)){r[j]=values[j];if(count>1)late(j,1);}
  if(!ld||!(list&(1u<<base)))r[base]=a;
  if(count==1)storing=false;
 }
 else if((w&0xf000)==0xd000){unsigned cc=(w>>8)&15;if(cc==15){spent+=2;exception(0x13,8,pc+2);++instructions;stepTrap=true;return;}if(cc==14)fail();if(condition(cc)){spent+=2;next=pc+4+uint32_t(int32_t(int8_t(w&255))*2);}}
 else if((w&0xf800)==0xe000){int32_t off=w&2047;if(off&1024)off-=2048;spent+=2;next=pc+4+uint32_t(off*2);}
 else if((w&0xf800)==0xf000){int32_t off=w&2047;if(off&1024)off-=2048;r[14]=pc+4+uint32_t(off*4096);}
 else if((w&0xf800)==0xf800){spent+=2;next=r[14]+((w&2047)*2);r[14]=(pc+2)|1;}
 else fail();
 done:r[15]=next;stepRefill=next!=pc+2;++instructions;
}
void CPU::traceAbort(const MMUFault& e,uint32_t pc) const{
 if(abortEntries>=4)return;
 std::cerr<<"GUEST ABORT: "<<e.what()<<" PC="<<hex32(pc)<<" CPSR="<<hex32(cpsr)<<" LR="<<hex32(r[14])<<" retired="<<retired<<"\n";
 if(!traceUser)return;
 for(unsigned j=0;j<16;j++)std::cerr<<"r"<<j<<"="<<hex32(r[j])<<(j%8==7?"\n":" ");
 auto dump=[&](const char* name,uint32_t from,unsigned words){
  auto& self=const_cast<CPU&>(*this);auto keepFsr=fsr,keepFar=far;
  for(unsigned j=0;j<words;j++){
   if(j%8==0)std::cerr<<(j?"\n":"")<<name<<" "<<hex32(from+4*j)<<":";
   try{uint32_t pa=self.permission(from+4*j,false,self.walk(from+4*j));auto* h=self.bus.hostPage(pa,false);if(h)std::cerr<<" "<<hex32(little(h+(pa&1023),4)).substr(2);else std::cerr<<" device";}catch(const MMUFault&){std::cerr<<" --------";}
  }
  self.fsr=keepFsr;self.far=keepFar;std::cerr<<"\n";
 };
 dump("CODE",(pc&~3u)-128,64);dump("STACK",r[13]&~3u,64);
 for(unsigned j=0;j<userTraceCount;j++){
  const auto& t=userTrace[(userTracePos+userTrace.size()-userTraceCount+j)%userTrace.size()];
  std::cerr<<"USER "<<t.at<<" "<<hex32(t.pc)<<" "<<hex32(t.psr)<<" r0="<<hex32(t.a)<<" r1="<<hex32(t.b)<<" r2="<<hex32(t.c)<<" r3="<<hex32(t.d)<<" lr="<<hex32(t.lr)<<"\n";
 }
}
namespace {
using ClockPhase=std::array<uint32_t,3>;
// LCM of every supported integer multiplier 1 through 64 (90 bits).
constexpr ClockPhase clockDenominator={0x6f93d040u,0x35c8f173u,0x03d1f2c0u};
ClockPhase clockUnit(uint32_t factor){
 ClockPhase unit{};uint64_t remainder=0;
 for(int i=2;i>=0;--i){uint64_t n=(remainder<<32)|clockDenominator[i];unit[i]=uint32_t(n/factor);remainder=n%factor;}
 return unit;
}
bool phaseAdd(ClockPhase& phase,const ClockPhase& unit){
 uint64_t carry=0;
 for(unsigned i=0;i<3;++i){uint64_t n=uint64_t(phase[i])+unit[i]+carry;phase[i]=uint32_t(n);carry=n>>32;}
 bool wrap=true;
 for(int i=2;i>=0;--i)if(phase[i]!=clockDenominator[i]){wrap=phase[i]>clockDenominator[i];break;}
 if(wrap){
  uint64_t borrow=0;
  for(unsigned i=0;i<3;++i){uint64_t a=phase[i],b=uint64_t(clockDenominator[i])+borrow;phase[i]=uint32_t(a-b);borrow=a<b;}
 }
 return wrap;
}
}
void CPU::setOverclock(uint32_t factor){
 if(factor<1||factor>maxOverclock)throw std::invalid_argument("OC multiplier must be 1..64");
 if(factor==clockMultiplier)return;
 // Anchor the old slope first, preserving even a fractional board tick.
 // Device deadlines, timer fractions and persisted RTC need no conversion.
 const uint64_t now=boardTime();
 const uint64_t remainder=(retired-clockCpuAnchor)%clockMultiplier;
 const auto oldUnit=clockUnit(clockMultiplier);
 for(uint64_t i=0;i<remainder;++i)phaseAdd(clockPhase,oldUnit);
 clockCpuAnchor=retired;clockBoardAnchor=now;
 clockMultiplier=factor;clockAdjusted=true;bus.tick=now;
 // Precompute the first remainder that crosses a board tick. The hot path
 // then needs only division and comparison, not 90-bit phase arithmetic.
 auto phase=clockPhase;const auto unit=clockUnit(factor);
 clockCarryAt=1;
 while(!phaseAdd(phase,unit))++clockCarryAt;
}
void CPU::devices(bool periodic){
 auto& b=bus;const auto now=b.tick;
 if(b.power.model.on)b.power.idleTicks=idleSkipped;
 if(now>=b.boardAt)b.boardEvents();
 if(b.sim.nextAt&&now>=b.sim.nextAt){b.sim.advance(now,b.groupPending[0]);b.irqNext=0;}
 if(b.bluetooth.due(now)){b.bluetooth.advance(now,b.groupPending[3]);b.irqNext=0;}
 if(b.nextDma&&now>=b.nextDma){b.syncDMA();b.irqNext=0;}
 if(b.mdi.running&&(b.mdi.dirty||periodic)){auto before=b.groupPending[2];b.mdi.advance(now,b.groupEnable[2],b.groupPending[2]);if(before!=b.groupPending[2])b.irqNext=0;}
}
bool CPU::peek(uint32_t va,uint8_t& out){
 auto keepFsr=fsr,keepFar=far;bool ok=false;
 try{uint32_t pa=permission(va,false,walk(va));if(auto* h=bus.hostPage(pa,false)){out=h[pa&1023];ok=true;}}catch(const MMUFault&){}
 fsr=keepFsr;far=keepFar;return ok;
}
// DoControl(this, function, a1, a2), recognized by its first instructions.
bool CPU::findCardDriver(){
 constexpr uint32_t start[]={0xe92d4070,0xe24dd004,0xe1a04000,0xe1a05002,0xe1a06003,0xe3e00004,0xe3510006,0x979ff101};
 const auto& b=bus.image.banks[0];
 for(uint32_t off=0;off+0x200<b.size();off+=4){
  unsigned k=0;while(k<8&&little(b.data()+off+4*k,4)==start[k])k++;
  if(k<8||little(b.data()+off+0x1e8,4)!=0xe28dd004)continue;
  cardTrace.entry=0x50000000u+off;cardTrace.leave=cardTrace.entry+0x1e8;return true;
 }
 return false;
}
void CPU::observeCardDriver(){
 if(r[15]==cardTrace.entry){cardTrace.function=r[1];cardTrace.buffer=r[2];return;}
 std::cerr<<"CARD DRIVER: DoControl("<<cardTrace.function<<") = "<<int32_t(r[0]);
 if(cardTrace.function==6&&!r[0]){
  std::array<uint8_t,20> info{};bool complete=true;
  std::cerr<<" data";for(unsigned i=0;i<info.size();i++){
   if(peek(cardTrace.buffer+i,info[i]))std::cerr<<" "<<hex32(info[i]).substr(8);
   else{complete=false;std::cerr<<" ??";}
  }
  if(complete){
   bool matches=true;std::cerr<<" token";
   for(unsigned i=0;i<8;i++){
    const auto observed=info[14-i];std::cerr<<" "<<hex32(observed).substr(8);
    matches&=observed==bus.card.cid[1+i];
   }
   std::cerr<<(matches?" (matches CID bytes 1-8)":" (CID mismatch)");
   std::cerr<<" media-type="<<little(info.data()+16,4);
  }
 }
 std::cerr<<" at "<<retired<<"\n";
}
// Calls out of the loop would force the guest's registers into memory each time.
#if defined(__GNUC__)
#define ITERUM_INLINE __attribute__((always_inline))
#else
#define ITERUM_INLINE
#endif
// The fast lane. execute() asks before every instruction whether a device, an
// interrupt or the scheduler wants something, and is ready for any instruction
// to fail. Between two moments at which anything can happen none of that has an
// answer worth asking for, so this runs the ordinary instructions there back to
// back: memory they already reached, no change of mode, no fault. Whatever else
// comes up is left untouched for execute(). Costs and results are the same to
// the cycle; tests/fast_lane_test.py compares the two.
CPU::Lane CPU::burst(uint64_t end){
 auto& b=bus;const uint64_t board=boardTime();
 if(board>=end||(b.mdi.dirty&&b.mdi.running)||(board>>8)!=mdiPollBucket||(cpControl&0x1001)!=0x1001)return Lane::None;
 uint64_t stop=std::min({end,((board>>8)+1)<<8,b.boardAt});
 for(const uint64_t at:{b.sim.nextAt,b.nextDma,b.bluetooth.resetAt,b.bluetooth.wakeAt})if(at)stop=std::min(stop,at);
 const uint32_t wanted=(cpsr&0x40u?0u:b.irqGate[1])|(cpsr&0x80u?0u:b.irqGate[0]);
 if(wanted){if(board>=b.irqNext||(b.irqCache&wanted))return Lane::None;stop=std::min(stop,b.irqNext);}
 if(stop<=board)return Lane::None;
 uint64_t limit=stop;
 if(clockAdjusted){const uint64_t room=stop-board-1;if(!room)return Lane::None;limit=retired+room*clockMultiplier;}
 timing.busDivider=b.peripheralDivider();
 std::array<uint32_t,16> R=r;uint32_t psr=cpsr,cost=spent,w=0,rr=resultRegister;
 uint64_t t=retired,late=resultAt,began=t,count=0,stores=0;const uint64_t room=4096-sampleIn; // the first instruction is counted already
 bool after=afterStore,stored=false;
 const uint32_t key=asUser()?2u:1u,epoch=b.mapEpoch,pid=fcse,sleepy=idlePC;const bool dataCache=cpControl&4;
 uint32_t codePage=1,codePhysical=0;Lane how=Lane::Stopped;const uint8_t* code=nullptr;
 auto mva=[&](uint32_t a) ITERUM_INLINE{return a<0x02000000u?a|pid:a;};
 auto page=[&](std::array<FastPage,1024>& set,const MemoryTiming::TLB& tlb,uint32_t a) ITERUM_INLINE->const FastPage*{
  const auto& f=set[(a>>10)&1023];
  return f.key==((a&~1023u)|key)&&f.epoch==epoch&&f.serial&&tlb.serial[f.slot]==f.serial?&f:nullptr;
 };
 auto load=[&](const FastPage& f,uint32_t a,unsigned width) ITERUM_INLINE->uint32_t{
  const uint32_t v=mva(a);const bool cached=dataCache&&(f.attributes&2);
  if(!cached||!timing.loadHits(v))cost+=timing.load(v,f.physical|(a&1023),cached,width,t+cost);
  return hostLoad(f.host+(a&1023),width);
 };
 auto store=[&](const FastPage& f,uint32_t a,unsigned width,uint32_t x) ITERUM_INLINE{
  const uint32_t v=mva(a);const bool cached=dataCache&&(f.attributes&2),buffered=f.attributes&1;
  stored=true;++stores;
  if(!cached||!buffered||!timing.storeHits(v))cost+=timing.store(v,f.physical|(a&1023),cached,buffered,width,t+cost);
  hostStore(f.host+(a&1023),width,x);
 };
 auto result=[&](unsigned n,unsigned by) ITERUM_INLINE{rr=n;late=t+cost+by;};
 auto nz=[&](uint32_t x) ITERUM_INLINE{psr=(psr&0x3fffffffu)|(x&0x80000000u)|(x?0:0x40000000u);};
 auto add=[&](uint32_t x,uint32_t y,bool ci) ITERUM_INLINE{const uint64_t wide=uint64_t(x)+y+ci;const uint32_t v=uint32_t(wide);
  psr=(psr&0x0fffffffu)|(v&0x80000000u)|(v?0:0x40000000u)|(uint32_t(wide>>32)<<29)|((~(x^y)&(x^v)&0x80000000u)>>3);return v;};
 auto shifted=[&](Shift x) ITERUM_INLINE{nz(x.value);psr=(psr&~(1u<<29))|(uint32_t(x.carry)<<29);return x.value;};
 // One bit a condition for each state of the four flags.
 static constexpr uint16_t passes[16]={0xf0f0,0x0f0f,0xcccc,0x3333,0xff00,0x00ff,0xaaaa,0x5555,0x0c0c,0xf3f3,0xaa55,0x55aa,0x0a05,0xf5fa,0xffff,0};
 while(t<limit&&count<room){
  const uint32_t pc=R[15];if(pc==sleepy&&count)break;
  if((pc&~1023u)!=codePage){
   const auto* f=page(fastFetch,timing.codeTLB,pc);
   if(!f||!(f->attributes&2)||(pc>>14)==(0x58000000u>>14))goto leave;
   codePage=pc&~1023u;code=f->host;codePhysical=f->physical;
  }
  const uint32_t at=mva(pc);
  if(psr&32){
   if(!timing.lastFetchLine(at))cost+=timing.fetch(at,codePhysical|(pc&1023),true,2,t);
   w=hostLoad(code+(pc&1023),2);
   if(rr<16){
    if(late<=t)rr=16;
    else{resultRegister=uint8_t(rr);resultAt=late;retired=t;spent=0;waitFor(w,true);cost+=spent;spent=0;rr=resultRegister;}
   }
   const unsigned d=w&7,m=(w>>3)&7,n=(w>>6)&7;uint32_t next=pc+2;
   switch(w>>11){
   case 0:case 1:case 2:++cost;R[d]=shifted(sh(R[m],w>>11,(w>>6)&31,(psr>>29)&1,true));break;
   case 3:{++cost;const uint32_t x=R[m],y=(w&0x400)?n:R[n];R[d]=(w&0x200)?add(x,~y,true):add(x,y,false);break;}
   case 4:++cost;R[(w>>8)&7]=w&255;nz(w&255);break;
   case 5:++cost;add(R[(w>>8)&7],~(w&255),true);break;
   case 6:{++cost;auto& x=R[(w>>8)&7];x=add(x,w&255,false);break;}
   case 7:{++cost;auto& x=R[(w>>8)&7];x=add(x,~(w&255),true);break;}
   case 8:{
    if(!(w&0x400)){
     ++cost;const uint32_t x=R[d],y=R[m];const bool carry=(psr>>29)&1;
     switch((w>>6)&15){
     case 0:nz(R[d]=x&y);break;case 1:nz(R[d]=x^y);break;
     case 2:++cost;R[d]=shifted(sh(x,0,y&255,carry,false));break;case 3:++cost;R[d]=shifted(sh(x,1,y&255,carry,false));break;
     case 4:++cost;R[d]=shifted(sh(x,2,y&255,carry,false));break;case 7:++cost;R[d]=shifted(sh(x,3,y&255,carry,false));break;
     case 5:R[d]=add(x,y,carry);break;case 6:R[d]=add(x,~y,carry);break;case 8:nz(x&y);break;case 9:R[d]=add(0,~y,true);break;
     case 10:add(x,~y,true);break;case 11:add(x,y,false);break;case 12:nz(R[d]=x|y);break;
     case 13:cost+=1+multiplySteps(x,true);nz(R[d]=x*y);break;case 14:nz(R[d]=x&~y);break;case 15:nz(R[d]=~y);break;
     }
     break;
    }
    const unsigned hd=d|((w>>4)&8),hs=(w>>3)&15,op=(w>>8)&3;if(op==3&&(w&128))goto leave;
    ++cost;const uint32_t y=hs==15?pc+4:R[hs],x=hd==15?pc+4:R[hd];
    if(op==1)add(x,~y,true);
    else if(op==3){cost+=2;if(y&1)next=y&~1u;else{psr&=~32u;next=y&~3u;}}
    else{const uint32_t v=op?y:x+y;if(hd==15){next=v&~1u;cost+=2;}else R[hd]=v;}
    break;}
   case 9:{const uint32_t a=((pc+4)&~3u)+4*(w&255);const auto* f=page(fastRead,timing.dataTLB,a);if(!f)goto leave;
    ++cost;if(after)++cost;const unsigned x=(w>>8)&7;R[x]=load(*f,a,4);result(x,1);break;}
   case 10:case 11:{
    static constexpr uint8_t widths[8]={4,2,1,1,4,2,1,2};const unsigned type=(w>>9)&7,width=widths[type];const uint32_t a=R[m]+R[n];if(a&(width-1))goto leave;
    if(type<3){const auto* f=page(fastWrite,timing.dataTLB,a);if(!f)goto leave;++cost;store(*f,a,width,R[d]);break;}
    const auto* f=page(fastRead,timing.dataTLB,a);if(!f)goto leave;
    ++cost;if(after)++cost;uint32_t x=load(*f,a,width);if(type==3)x=uint32_t(int32_t(int8_t(x)));else if(type==7)x=uint32_t(int32_t(int16_t(x)));
    R[d]=x;result(d,width==4?1:2);break;}
   case 12:case 13:case 14:case 15:case 16:case 17:case 18:case 19:{
    const unsigned kind=w>>12,width=kind==6?4:kind==7?1:kind==8?2:4;
    const unsigned reg=kind==9?(w>>8)&7:d;const uint32_t a=kind==9?R[13]+4*(w&255):R[m]+((w>>6)&31)*width;if(a&(width-1))goto leave;
    if(w&0x800){const auto* f=page(fastRead,timing.dataTLB,a);if(!f)goto leave;++cost;if(after)++cost;R[reg]=load(*f,a,width);result(reg,width==4?1:2);}
    else{const auto* f=page(fastWrite,timing.dataTLB,a);if(!f)goto leave;++cost;store(*f,a,width,R[reg]);}
    break;}
   case 20:++cost;R[(w>>8)&7]=((pc+4)&~3u)+4*(w&255);break;
   case 21:++cost;R[(w>>8)&7]=R[13]+4*(w&255);break;
   case 22:case 23:{
    if((w&0xff00)==0xb000){++cost;const uint32_t delta=4*(w&127);R[13]+=(w&128)?-delta:delta;break;}
    if((w&0xf600)!=0xb400)goto leave;
    const bool pop=w&0x800,extra=w&256;const unsigned list=w&255;unsigned count4=extra;for(unsigned j=0;j<8;j++)count4+=(list>>j)&1;if(!count4)goto leave;
    uint32_t a=pop?R[13]:R[13]-count4*4;const uint32_t finish=pop?a+count4*4:a;
    if((a&3)||((a^(a+4*count4-4))&~1023u))goto leave;
    const auto* f=pop?page(fastRead,timing.dataTLB,a):page(fastWrite,timing.dataTLB,a);if(!f)goto leave;
    ++cost;cost+=pop&&extra?count4+3:count4>1?count4-1:1;
    if(pop){
     if(after)++cost;
     for(unsigned j=0;j<8;j++)if(list&(1u<<j)){R[j]=load(*f,a,4);a+=4;}
     if(extra)next=load(*f,a,4)&~1u;
     else if(count4>1)for(unsigned j=8;j-->0;)if(list&(1u<<j)){result(j,1);break;}
    }else{
     for(unsigned j=0;j<8;j++)if(list&(1u<<j)){store(*f,a,4,R[j]);a+=4;}
     if(extra)store(*f,a,4,R[14]);
    }
    R[13]=finish;if(count4==1)stored=false;
    break;}
   case 24:case 25:{
    const unsigned base=(w>>8)&7,list=w&255;const bool ld=w&0x800;unsigned count4=0;for(unsigned j=0;j<8;j++)count4+=(list>>j)&1;
    uint32_t a=R[base];if(!list||(a&3)||((a^(a+4*count4-4))&~1023u))goto leave;
    const auto* f=ld?page(fastRead,timing.dataTLB,a):page(fastWrite,timing.dataTLB,a);if(!f)goto leave;
    const uint32_t finish=a+4*count4;++cost;
    if(ld){
     if(after)++cost;
     for(unsigned j=0;j<8;j++)if(list&(1u<<j)){R[j]=load(*f,a,4);a+=4;}
     cost+=count4>1?count4-1:1;
     if(count4>1)for(unsigned j=8;j-->0;)if(list&(1u<<j)){result(j,1);break;}
     if(!(list&(1u<<base)))R[base]=finish;
    }else{
     for(unsigned j=0;j<8;j++)if(list&(1u<<j)){store(*f,a,4,R[j]);a+=4;}
     cost+=count4>1?count4-1:1;R[base]=finish;if(count4==1)stored=false;
    }
    break;}
   case 26:case 27:{const unsigned cc=(w>>8)&15;if(cc>=14)goto leave;++cost;if((passes[cc]>>(psr>>28))&1){cost+=2;next=pc+4+uint32_t(int32_t(int8_t(w&255))*2);}break;}
   case 28:{cost+=3;int32_t off=w&2047;if(off&1024)off-=2048;next=pc+4+uint32_t(off*2);break;}
   case 30:{++cost;int32_t off=w&2047;if(off&1024)off-=2048;R[14]=pc+4+uint32_t(off*4096);break;}
   case 31:cost+=3;next=R[14]+((w&2047)*2);R[14]=(pc+2)|1;break;
   default:goto leave;
   }
   R[15]=next;
  }else{
   if(!timing.lastFetchLine(at))cost+=timing.fetch(at,codePhysical|(pc&1023),true,4,t);
   w=hostLoad(code+(pc&1023),4);uint32_t next=pc+4;const unsigned cc=w>>28;
   if(cc!=14){if(cc==15)goto leave;if(!((passes[cc]>>(psr>>28))&1)){++cost;R[15]=next;goto end;}}
   {
   if(rr<16){
    if(late<=t)rr=16;
    else{resultRegister=uint8_t(rr);resultAt=late;retired=t;spent=0;waitFor(w,false);cost+=spent;spent=0;rr=resultRegister;}
   }
   const unsigned rd=(w>>12)&15,rn=(w>>16)&15,rm=w&15;const bool carry=(psr>>29)&1;
   auto reg=[&](unsigned n,bool later=false) ITERUM_INLINE{return n==15?pc+(later?12:8):R[n];};
   auto lateTo=[&](unsigned n,unsigned by) ITERUM_INLINE{if(n<15)result(n,by);};
   switch(armClasses[((w>>16)&0xff0)|((w>>4)&15)]){
   case DataClass:{
    const unsigned op=(w>>21)&15;const bool s=w&(1u<<20),test=op>=8&&op<=11,byRegister=(w&0x02000010)==16;
    if((test&&!s)||(s&&rd==15&&!test))goto leave;
    ++cost;
    const Shift o=(w&(1u<<25))?sh(w&255,3,((w>>8)&15)*2,carry,false):sh(reg(rm,byRegister),(w>>5)&3,byRegister?(reg((w>>8)&15)&255):((w>>7)&31),carry,!byRegister);
    if(byRegister)++cost;
    if(rd==15&&!test)cost+=2;
    const uint32_t x=reg(rn,byRegister),y=o.value;uint32_t v=0,p=0,q=0;bool ci=false,arithmetic=false;
    switch(op){
    case 0:case 8:v=x&y;break;case 1:case 9:v=x^y;break;case 12:v=x|y;break;case 13:v=y;break;case 14:v=x&~y;break;case 15:v=~y;break;
    case 2:case 10:p=x;q=~y;ci=true;arithmetic=true;break;case 3:p=y;q=~x;ci=true;arithmetic=true;break;
    case 4:case 11:p=x;q=y;arithmetic=true;break;case 5:p=x;q=y;ci=carry;arithmetic=true;break;
    case 6:p=x;q=~y;ci=carry;arithmetic=true;break;case 7:p=y;q=~x;ci=carry;arithmetic=true;break;
    }
    if(arithmetic)v=s?add(p,q,ci):p+q+ci;
    else if(s)psr=(psr&0x1fffffffu)|(v&0x80000000u)|(v?0:0x40000000u)|(uint32_t(o.carry)<<29);
    if(!test){if(rd==15)next=v&~3u;else R[rd]=v;}
    break;}
   case SingleClass:{
    const bool pre=w&(1u<<24),wb=w&(1u<<21),ld=w&(1u<<20);const unsigned n=(w&(1u<<22))?1:4;
    if(((w&(1u<<25))&&(w&16))||(rn==15&&(!pre||wb))||(!pre&&wb))goto leave;
    const uint32_t base=reg(rn),offset=(w&(1u<<25))?sh(reg(rm),(w>>5)&3,(w>>7)&31,carry,true).value:(w&4095),updated=(w&(1u<<23))?base+offset:base-offset,a=pre?updated:base;
    if(a&(n-1))goto leave;
    if(ld){
     const auto* f=page(fastRead,timing.dataTLB,a);if(!f)goto leave;
     ++cost;if(after)++cost;const uint32_t x=load(*f,a,n);
     if(rd==15){next=x&~3u;cost+=4;}else{R[rd]=x;result(rd,n==1?2:1);}
    }else{const auto* f=page(fastWrite,timing.dataTLB,a);if(!f)goto leave;++cost;store(*f,a,n,reg(rd,true));}
    if(!pre||wb)R[rn]=updated;
    break;}
   case BlockClass:{
    const bool pre=w&(1u<<24),up=w&(1u<<23),wb=w&(1u<<21),ld=w&(1u<<20);const unsigned list=w&65535;
    if((w&(1u<<22))||!list||rn==15)goto leave;
    unsigned n=0;for(unsigned j=0;j<16;j++)n+=(list>>j)&1;
    const uint32_t base=R[rn];uint32_t a=up?base+(pre?4:0):base-4*n+(pre?0:4);
    if((a&3)||((a^(a+4*n-4))&~1023u))goto leave;
    const auto* f=ld?page(fastRead,timing.dataTLB,a):page(fastWrite,timing.dataTLB,a);if(!f)goto leave;
    ++cost;if(ld&&after)++cost;
    cost+=ld&&(list&0x8000)?n+3:n>1?n-1:1;
    unsigned last=0;
    if(ld){
     for(unsigned rest=list,j=0;rest;rest>>=1,j++)if(rest&1){const uint32_t x=load(*f,a,4);a+=4;last=j;if(j==15)next=x&~3u;else R[j]=x;}
     if(n>1&&!(list&0x8000))result(last,1);
    }else{
     for(unsigned rest=list,j=0;rest;rest>>=1,j++)if(rest&1){store(*f,a,4,j==rn?base:reg(j,true));a+=4;last=j;}
     if(n==1)stored=false;
    }
    if(wb&&!(ld&&n>1&&last==rn))R[rn]=up?base+4*n:base-4*n;
    break;}
   case BranchClass:{
    cost+=3;uint32_t off=(w&0xffffff)<<2;if(off&0x02000000)off|=0xfc000000;if(w&(1u<<24))R[14]=pc+4;next=pc+8+off;break;}
   default:
    if((w&0x0ffffff0)==0x012fff10){cost+=3;const uint32_t target=reg(rm);if(target&1){psr|=32;next=target&~1u;}else next=target&~3u;break;}
    if((w&0x0fc000f0)==0x00000090){
     const unsigned acc=rd,rs=(w>>8)&15;if(rn==15)goto leave;
     cost+=2+multiplySteps(reg(rs),true);uint32_t v=reg(rm)*reg(rs);if(w&(1u<<21))v+=reg(acc);R[rn]=v;if(w&(1u<<20))nz(v);break;}
    if((w&0x0f8000f0)==0x00800090){
     const unsigned rs=(w>>8)&15;if(rn==15||rd==15||rs==15||rm==15)goto leave;
     cost+=3+multiplySteps(R[rs],w&(1u<<22));
     uint64_t v=(w&(1u<<22))?uint64_t(int64_t(int32_t(R[rm]))*int64_t(int32_t(R[rs]))):uint64_t(R[rm])*R[rs];
     if(w&(1u<<21))v+=(uint64_t(R[rn])<<32)|R[rd];
     R[rd]=uint32_t(v);R[rn]=uint32_t(v>>32);
     if(w&(1u<<20))psr=(psr&0x3fffffffu)|(uint32_t(v>>32)&0x80000000u)|(v?0:0x40000000u);
     break;}
    if((w&0x0e000090)==0x00000090&&(w&0x60)){
     const bool pre=w&(1u<<24),wb=w&(1u<<21),ld=w&(1u<<20);const unsigned type=(w>>5)&3,n=type==2?1:2;
     if((!ld&&type!=1)||rd==15||(rn==15&&(!pre||wb)))goto leave;
     const uint32_t base=reg(rn),offset=(w&(1u<<22))?((w>>4)&0xf0)|(w&15):reg(rm),updated=(w&(1u<<23))?base+offset:base-offset,a=pre?updated:base;
     if(a&(n-1))goto leave;
     if(ld){const auto* f=page(fastRead,timing.dataTLB,a);if(!f)goto leave;++cost;if(after)++cost;uint32_t x=load(*f,a,n);
      if(type==2)x=uint32_t(int32_t(int8_t(x)));else if(type==3)x=uint32_t(int32_t(int16_t(x)));
      R[rd]=x;if(rd!=rn||(pre&&!wb))lateTo(rd,2);}
     else{const auto* f=page(fastWrite,timing.dataTLB,a);if(!f)goto leave;++cost;store(*f,a,n,reg(rd));}
     if(!pre||wb)R[rn]=updated;
     break;}
    if((w&0x0fff0fff)==0x010f0000&&rd!=15){++cost;R[rd]=psr;break;}
    goto leave;
   }
   }
   R[15]=next;
  }
 end:
  began=t;t+=cost;cost=0;++count;after=stored;stored=false;
 }
 how=Lane::Done;
leave:
 // Something for execute(): what fetching it has cost so far goes along.
 r=R;cpsr=psr;resultRegister=uint8_t(rr);resultAt=late;afterStore=after;effects+=stores;instructions+=count;
 if(count){sampleIn+=unsigned(count-1);opcode=w;retired=began;b.tick=boardTime();}
 retired=t;spent=cost;return count?how:Lane::None;
}
void CPU::run(uint64_t count){
 // measured: count is board ticks. The other time bases count instructions.
 const uint64_t end=boardTime()+count;auto more=[&]{return measured?boardTime()<end:count--!=0;};
 if(measured&&bus.bringup&&skipIdle&&!cardTrace.entry){
  const bool lane=fastLane&&!cacheData&&!traceUser&&cacheTranslations;bool direct=!lane;
  while(boardTime()<end){
   if(waiting)wait(end);
   else if(r[15]==idlePC)idle(end);
   else if(++sampleIn==4096){ // look for the loop where the CPU happens to be
    sampleIn=0;if(++idleTries>=4){idleTries=0;idlePC=r[15];idleMark.valid=false;}
   }
   const auto went=direct||waiting?Lane::None:burst(end);
   if(went==Lane::None)step();
   direct=!lane||went==Lane::Stopped;
  }
  return;
 }
 if(!cardTrace.entry){while(more())step();return;}
 while(more()){if(r[15]==cardTrace.entry||r[15]==cardTrace.leave)observeCardDriver();step();}
}
void CPU::idle(uint64_t end){
 auto& m=idleMark;
 const bool same=m.valid&&m.r==r&&m.cpsr==cpsr&&m.effects==effects&&m.restless==bus.restlessReads;
 // The bus clock's phase is part of the state: four CPU cycles a bus tick.
 if(same&&((retired-m.retired)&3)==0){
  idleTries=0;
  const uint64_t pass=retired-m.retired,steps=instructions-m.instructions;
  // The pass before must have cost the same: the first after an event still
  // brings lines into the caches.
  const bool steady=idlePass==std::array<uint64_t,2>{pass,steps};idlePass={pass,steps};
  // Stop short of the event, so that it is met by instructions really run.
  const uint64_t here=boardTime();bus.tick=here;const uint64_t until=std::min(end,bus.nextQuiet());
  if(steady&&pass&&until>here+2&&!bus.pendingInterrupt(cpsr)){
   const uint64_t n=(until-here-2)*overclock()/pass;
   if(n>1){retired+=(n-1)*pass;instructions+=(n-1)*steps;idleSkipped+=boardTime()-here;}
  }
 }else if(same&&retired-m.retired<20000)return; // only the phase differs: keep the mark
 m={r,cpsr,retired,instructions,effects,bus.restlessReads,true};
}
// Asleep: nothing changes until the next event, so that time is counted, not run.
void CPU::wait(uint64_t end){
 const uint64_t here=boardTime();bus.tick=here;if(bus.pendingInterrupt(0))return;
 const uint64_t until=std::min(end,bus.nextQuiet());if(until<=here+2)return;
 const uint64_t n=(until-here-2)*overclock();retired+=n;instructions+=n;idleSkipped+=boardTime()-here;
}
// The processor as it comes out of reset.
void CPU::reset(){
 r={};cpsr=0xd3;cpControl=0;ttbr=dacr=fcse=fsr=ifsr=far=0;
 ordinaryHigh={};fiqHigh={};stackLink={};savedStatus={};
 invalidateTLB();timing.reset();codeContents.reset();dataContents.reset();resultRegister=16;idleMark.valid=false;waiting=false;tiConfig=0;
}
void CPU::execute(){
 // Charges the instruction however it ends.
 struct Clock {CPU& c;uint64_t before;~Clock(){
  if(c.measured)c.retired+=std::max(c.spent,1u);
  else if(c.instructions!=before)c.retired+=!c.cycleTiming||c.stepPlain?1u:c.stepTrap?3u+c.stepMemCycles:
   1u+(c.stepAccesses>1u?c.stepAccesses-1u:0u)+(c.stepRefill?2u:0u)+c.stepMul+c.stepMemCycles;
  c.spent=0;c.afterStore=c.storing;c.storing=false;c.userAccess=false;}} clock{*this,instructions};
 bus.tick=boardTime();
 stepRefill=stepTrap=stepPlain=false;
 if(bus.bringup){
  const auto now=bus.tick;
  // Untouched stock flat and cycle timing keep the original poll test.
  // Elsewhere a tick can repeat or be stepped over, so each elapsed
  // board-time bucket is served once.
  const bool buckets=measured||clockAdjusted,periodic=buckets?(now>>8)!=mdiPollBucket:(retired&255)==0;
  if(buckets&&periodic)mdiPollBucket=now>>8;
  if((bus.sim.nextAt&&now>=bus.sim.nextAt)||now>=bus.boardAt||bus.nextDma||bus.mdi.dirty||bus.bluetooth.resetAt||bus.bluetooth.wakeAt||periodic){
   devices(periodic);
   if(bus.chipWatchdogFired){std::cerr<<"RESTART: the chip's watchdog ran out\n";bus.restart(2);reset();++instructions;return;}
  }
  if((!(cpsr&0x40u)&&bus.irqGate[1])||(!(cpsr&0x80u)&&bus.irqGate[0])){
   if(auto p=bus.pendingNow()){
    if(!(cpsr&0x40u)&&(p&bus.irqGate[1])){exception(0x11,0x1c,r[15]+4);++bus.irqEntries;spent+=3;}
    else if(!(cpsr&0x80u)&&(p&bus.irqGate[0])){exception(0x12,0x18,r[15]+4);++bus.irqEntries;spent+=3;}
   }
  }
 }
 if(waiting){
  if(!bus.pendingInterrupt(0)){spent=1;++instructions;stepPlain=true;return;}
  waiting=false;
 }
 uint32_t instructionPC=r[15];
 if(traceUser&&bus.bringup&&(cpsr&31)==0x10){
  userTrace[userTracePos]={retired,r[15],cpsr,r[0],r[1],r[2],r[3],r[14]};
  userTracePos=(userTracePos+1)%userTrace.size();
  if(userTraceCount<userTrace.size())++userTraceCount;
 }
 stepAccesses=0;stepMul=0;stepMemCycles=0;
 try{
 if(cpsr&32){thumb();return;}
 uint32_t pc=r[15];opcode=fetch(pc,4);uint32_t w=opcode,next=pc+4;
 ++spent;
 if((w>>28)!=14&&!condition(w>>28)){r[15]=next;++instructions;return;}
 if(measured&&resultRegister<16)waitFor(w,false);
 auto late=[&](unsigned n,unsigned by){if(n<15){resultRegister=uint8_t(n);resultAt=now()+by;}};
 const unsigned rd=(w>>12)&15,rn=(w>>16)&15,rm=w&15;
 bool carry=(cpsr>>29)&1;auto fail=[&](){throw Undefined("unsupported ARM instruction "+hex32(w));};
 auto assign=[&](unsigned dest,uint32_t val){if(dest==15)next=val&~3u;else r[dest]=val;};
 auto operand=[&](bool immediate)->Shift{
  if(immediate){unsigned rot=((w>>8)&15)*2;return sh(w&255,3,rot,carry,false);}
  bool byreg=w&16;if(byreg&&(w&128))fail();
  return sh(reg(rm,byreg),(w>>5)&3,byreg?(reg((w>>8)&15)&255):((w>>7)&31),carry,!byreg);
 };
 switch(armClasses[((w>>16)&0xff0)|((w>>4)&15)]){
 case DataClass:goto data;case SingleClass:goto single;case BlockClass:goto block;case BranchClass:goto branch;default:break;
 }
 if((w&0x0ffffff0)==0x012fff10){spent+=2;uint32_t target=reg(rm);if(target&1){cpsr|=32;next=target&~1u;}else next=target&~3u;}
 else if((w&0x0e000000)==0x0a000000){branch:spent+=2;uint32_t off=(w&0xffffff)<<2;if(off&0x02000000)off|=0xfc000000;if(w&(1u<<24))r[14]=pc+4;next=pc+8+off;}
 else if((w&0x0fbf0fff)==0x010f0000){if(rd==15)fail();assign(rd,(w&(1u<<22))?readSpsr():cpsr);}
 else if((w&0x0db0f000)==0x0120f000){if((w&(1u<<22))||(w&(1u<<16)))spent+=2;auto o=operand(w&(1u<<25));uint32_t bits=0;for(unsigned j=0;j<4;j++)if(w&(1u<<(16+j)))bits|=255u<<(8*j);if(w&(1u<<22)){if((cpsr&15)!=0&&(cpsr&15)!=15){auto& x=spsr();x=(x&~bits)|(o.value&bits);}}else{if((cpsr&31)==0x10)bits&=0xf0000000u;if((bits&32)&&((o.value^cpsr)&32))throw Stop("MSR changing T is unpredictable");setStatus((cpsr&~bits)|(o.value&bits));}}
 else if((w&0x0f000010)==0x0e000010){if(((w>>8)&15)!=15)fail();unsigned crn=(w>>16)&15,crm=w&15,op2=(w>>5)&7;bool isRead=w&(1u<<20);if(!isRead)++effects;
  if(isRead)late(rd,1);else if(crn!=7)spent+=4;
  if(isRead&&crn==0&&crm==0&&op2<=1)assign(rd,op2?bus.image.model.cacheId:bus.image.model.cpuId);
  else if(isRead&&crn==1&&crm==0&&op2==0)assign(rd,cpControl);
  else if(!isRead&&crn==1&&crm==0&&op2==0){auto x=reg(rd);if((x&0x1005)&&!bus.bringup)throw Stop("MMU/cache enable requires bringup profile");if((cpControl^x)&1)invalidateTLB();cpControl=x;++bus.mapEpoch;}
  else if(crn==2&&crm==0&&op2==0){if(isRead)assign(rd,ttbr);else{ttbr=reg(rd)&0xffffc000u;invalidateTLB();}}
  else if(crn==3&&crm==0&&op2==0){if(isRead)assign(rd,dacr);else{dacr=reg(rd);++bus.mapEpoch;}}
  else if(crn==5&&crm==0&&op2<=1){auto& status=op2?ifsr:fsr;if(isRead)assign(rd,status);else status=reg(rd);}
  else if(crn==6&&crm==0&&op2==0){if(isRead)assign(rd,far);else far=reg(rd);}
  else if(crn==13&&crm==0&&op2==0){if(isRead)assign(rd,fcse);else{fcse=reg(rd)&0xfe000000u;invalidateTLB();}}
  else if(!isRead&&bus.bringup&&crn==7&&crm==0&&op2==4)waiting=true;
  else if(crn==15&&crm==1&&op2==0){if(isRead)assign(rd,tiConfig);else tiConfig=uint16_t(reg(rd));}
  else if(!isRead&&bus.bringup&&((crn==7&&((crm==5&&op2<=1)||(crm==6&&op2<=1)||(crm==7&&op2==0)||(crm==10&&(op2<=2||op2==4))||(crm==14&&op2<=2)))||(crn==8&&(crm==5||crm==6||crm==7)&&op2<=1))){++maintenance;if(crn==7&&cacheData)maintainContents(crm,op2,op2==2?reg(rd):modified(reg(rd)));if(crn==7&&measured)spent+=timing.cacheOperation(crm,op2,crm==10&&(op2==0||op2==4)?0:op2==2?reg(rd):modified(reg(rd)),now())-1;if(crn==8)invalidateTLB(crm,op2==1,reg(rd));
   else if(crm==5)op2==1?icache.invalidateLine(reg(rd)):icache.reset(); // the other model's tags
   else if(crm==6||crm==14)op2==1?dcache.invalidateLine(reg(rd)):dcache.reset();
   else if(crm==7){icache.reset();dcache.reset();}}
  else fail();
 }
 else if((w&0x0f8000f0)==0x00800090){
  unsigned hi=(w>>16)&15,lo=(w>>12)&15,rs=(w>>8)&15;if(hi==15||lo==15||rs==15||rm==15)fail();
  spent+=2+multiplySteps(r[rs],w&(1u<<22));stepMul=armMulCycles(r[rs])+((w&(1u<<21))?1u:0u);
  uint64_t product=(w&(1u<<22))?uint64_t(int64_t(int32_t(r[rm]))*int64_t(int32_t(r[rs]))):uint64_t(r[rm])*r[rs];
  if(w&(1u<<21))product+=(uint64_t(r[hi])<<32)|r[lo];
  r[lo]=uint32_t(product);r[hi]=uint32_t(product>>32);
  if(w&(1u<<20))cpsr=(cpsr&0x3fffffffu)|(uint32_t(product>>32)&0x80000000u)|(product?0:0x40000000u);
 }
 else if((w&0x0fc000f0)==0x00000090){unsigned dest=(w>>16)&15,acc=(w>>12)&15,rs=(w>>8)&15;if(dest==15)fail();spent+=1+multiplySteps(reg(rs),true);stepMul=armMulCycles(r[rs])-1+((w&(1u<<21))?1u:0u);uint32_t val=reg(rm)*reg(rs);if(w&(1u<<21))val+=reg(acc);r[dest]=val;if(w&(1u<<20))cpsr=(cpsr&0x3fffffffu)|(val&0x80000000u)|(val?0:0x40000000u);}
 else if((w&0x0fb00ff0)==0x01000090){
  // SWP / SWPB. No guest interrupt may occur between the read and write.
  if(rd==15||rn==15||rm==15)fail();
  unsigned width=(w&(1u<<22))?1:4;uint32_t a=r[rn],value=r[rm];
  const bool whole=aligned(a,width);const uint32_t at=a&~(width-1);
  uint32_t old=read(at,width);write(at,width,value);r[rd]=whole?old:sh(old,3,(a&3)*8,false,false).value;++spent;late(rd,1);
 }
 else if((w&0x0e000090)==0x00000090){bool pre=w&(1u<<24),up=w&(1u<<23),imm=w&(1u<<22),wb=w&(1u<<21),load=w&(1u<<20);unsigned type=(w>>5)&3,n=type==2?1:2; if(!type||(!load&&type!=1)||rd==15||(rn==15&&(!pre||wb)))fail();uint32_t base=reg(rn),offset=imm?((w>>4)&0xf0)|(w&15):reg(rm),updated=up?base+offset:base-offset,a=pre?updated:base;
  aligned(a,n);a&=~(n-1);
  if(load){if(afterStore)++spent;uint32_t x=read(a,n);if(type==2&&x&128)x|=0xffffff00;if(type==3&&x&0x8000)x|=0xffff0000;assign(rd,x);if(rd!=rn||(pre&&!wb))late(rd,2);}else write(a,n,reg(rd));
  if(!pre||wb)r[rn]=updated;
 }
 else if((w&0x0c000000)==0x04000000){single:bool pre=w&(1u<<24),up=w&(1u<<23),byte=w&(1u<<22),wb=w&(1u<<21),load=w&(1u<<20);if((w&(1u<<25))&&(w&16))fail();if(rn==15&&(!pre||wb))fail();
  uint32_t base=reg(rn),offset=(w&(1u<<25))?operand(false).value:(w&4095),updated=up?base+offset:base-offset,a=pre?updated:base;unsigned n=byte?1:4;
  const bool whole=aligned(a,n);userAccess=!pre&&wb;
  if(load){if(afterStore)++spent;uint32_t x=read(a&~(n-1),n);if(!whole)x=sh(x,3,(a&3)*8,false,false).value;assign(rd,x);if(rd==15)spent+=4;else late(rd,byte?2:1);}
  else write(a&~(n-1),n,reg(rd,true));
  userAccess=false;
  if(!pre||wb)r[rn]=updated;
 }
 else if((w&0x0e000000)==0x08000000){block:bool pre=w&(1u<<24),up=w&(1u<<23),user=w&(1u<<22),wb=w&(1u<<21),load=w&(1u<<20);unsigned list=w&65535,n=0;if(!list||rn==15)fail();for(unsigned j=0;j<16;j++)n+=(list>>j)&1;
  uint32_t base=reg(rn),a=up?base+(pre?4:0):base-4*n+(pre?0:4);
  aligned(a,4);a&=~3u;
  if(load&&afterStore)++spent;
  spent+=load&&(list&0x8000)?n+3:n>1?n-1:1;
  std::array<uint32_t,16> loaded{}; // an abort part way must leave every register as it was
  const bool returning=user&&load&&(list&0x8000),userBank=user&&!returning;
  auto userRegister=[&](unsigned j)->uint32_t&{
   if(statusBank(cpsr)==0)return r[j]; // already the user's
   if(j>=13&&j<15)return stackLink[0][j-13];
   if(j>=8&&j<13&&statusBank(cpsr)==1)return ordinaryHigh[j-8];
   return r[j];
  };
  for(unsigned j=0;j<16;j++)if(list&(1u<<j)){
   if(load)loaded[j]=read(a,4);
   else write(a,4,userBank&&j!=15?userRegister(j):reg(j,true));
   a+=4;
  }
  if(load)for(unsigned j=0;j<16;j++)if(list&(1u<<j)){
   auto val=loaded[j];
   if(userBank&&j!=15)userRegister(j)=val;else if(returning&&j==15)next=val;else assign(j,val);
   if(n>1&&!(list&0x8000))late(j,1);
  }
  if(!load&&n==1)storing=false;
  if(wb){unsigned last=0;for(unsigned j=0;j<16;j++)if(list&(1u<<j))last=j;if(!(load&&n>1&&last==rn))r[rn]=up?base+4*n:base-4*n;}
  if(returning){setStatus(readSpsr());next&=(cpsr&32)?~1u:~3u;}
 }
 else if((w&0x0f000000)==0x0f000000){spent+=2;exception(0x13,8,pc+4);++instructions;stepTrap=true;return;}
 else if((w&0x0c000000)==0){data:unsigned op=(w>>21)&15;bool s=w&(1u<<20),test=op>=8&&op<=11;if(test&&!s)fail();auto o=operand(w&(1u<<25));if((w&0x02000010)==16)++spent;if(rd==15&&!test)spent+=2;uint32_t a=reg(rn,(w&0x02000010)==16),b=o.value,v=0;bool arithmetic=false,c=o.carry,ov=false;uint64_t wide=0;
  auto add=[&](uint32_t x,uint32_t y,bool ci){wide=uint64_t(x)+y+ci;v=uint32_t(wide);c=wide>>32;ov=(~(x^y)&(x^v))>>31;arithmetic=true;};
  switch(op){case 0:case 8:v=a&b;break;case 1:case 9:v=a^b;break;case 2:case 10:add(a,~b,true);break;case 3:add(b,~a,true);break;case 4:case 11:add(a,b,false);break;case 5:add(a,b,carry);break;case 6:add(a,~b,carry);break;case 7:add(b,~a,carry);break;case 12:v=a|b;break;case 13:v=b;break;case 14:v=a&~b;break;case 15:v=~b;break;}
  if(s&&rd==15&&!test){setStatus(readSpsr());next=v&((cpsr&32)?~1u:~3u);}
  else if(s||test){cpsr=(cpsr&0x1fffffffu)|(v&0x80000000u)|(v?0:0x40000000u)|(uint32_t(c)<<29);if(arithmetic)cpsr=(cpsr&0xefffffffu)|(uint32_t(ov)<<28);}
  if(!test&&!(s&&rd==15))assign(rd,v);
 }else fail();
 r[15]=next;stepRefill=next!=pc+4;++instructions;
 }catch(const MMUFault& e){
  // Guest MMU translation/domain/permission faults are architectural
  // aborts, unlike unknown physical bus devices which still halt.
  if(!bus.bringup)throw;
  traceAbort(e,instructionPC);
  exception(0x17,e.fetch?0x0c:0x10,instructionPC+(e.fetch?4:8));
  ++abortEntries;spent+=3;resultRegister=16;
 }catch(const GuestReset& e){
  std::cerr<<"RESTART: "<<e.what()<<"\n";bus.restart(e.cause);reset();++instructions;
 }catch(const Undefined& e){
  // User code that runs an undefined instruction gets the exception, and the
  // guest deals with it. In a privileged mode it is more likely to be this
  // core's gap, so that still stops with the reason.
  if(!bus.bringup||(cpsr&31)!=0x10)throw;
  if(undefinedEntries++<4)std::cerr<<"GUEST UNDEFINED: "<<e.what()<<" PC="<<hex32(instructionPC)<<"\n";
  exception(0x1b,4,instructionPC+((cpsr&32)?2:4));spent+=3;resultRegister=16;
 }
}
}
