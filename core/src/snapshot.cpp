#include "snapshot.hpp"
#include "network.hpp"
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <type_traits>
namespace iterum {
namespace {
constexpr char magic[9]="ITFROST1";
constexpr uint32_t revision=1; // one more whenever a field is added or its meaning changes
constexpr size_t page=4096;
uint64_t mix(uint64_t h,const void* p,size_t n){
 auto b=static_cast<const uint8_t*>(p);size_t k=0;
 for(;k+8<=n;k+=8){uint64_t w;std::memcpy(&w,b+k,8);h=(h^w)*1099511628211ull;h^=h>>29;}
 for(;k<n;k++)h=(h^b[k])*1099511628211ull;
 return h;
}
constexpr uint64_t seed=14695981039346656037ull;
uint64_t digest(const Bytes& b){return mix(seed^b.size(),b.data(),b.size());}
uint64_t hostMs(){const auto n=std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();return n>0?uint64_t(n):0;}
// The sizes of everything that is copied as it lies in memory.
uint64_t layout(){
 const uint64_t sizes[]={revision,sizeof(void*),sizeof(LCDPanel),sizeof(PowerSensors),sizeof(SoundSynth),sizeof(DspCpu),sizeof(DspChip),sizeof(AudioDspCore),
  sizeof(MemoryTiming),sizeof(CPU::Translation),sizeof(CPU::CacheModel),sizeof(Bus::Timer),sizeof(Bus::FlashErase),sizeof(Bus::FlashProgram),sizeof(Bus),sizeof(CPU)};
 return mix(seed,sizes,sizeof sizes);
}
// One list of fields serves both ways. Plain data is copied as it is.
template<class T> constexpr bool plain=std::is_trivially_copyable_v<T>&&!std::is_pointer_v<T>;
struct Writer {
 static constexpr bool reading=false;
 Bytes out;
 void raw(const void* p,size_t n){auto b=static_cast<const uint8_t*>(p);out.insert(out.end(),b,b+n);}
 size_t count(size_t n){uint64_t v=n;raw(&v,8);return n;}
 // Large memories: a page is left out if it is of one value or the same as in
 // the original.
 void memory(uint8_t* p,size_t n,const uint8_t* original=nullptr){
  for(size_t a=0;a<n;a+=page){
   const size_t part=std::min(page,n-a);uint8_t how=2,value=p[a];
   if(original&&!std::memcmp(p+a,original+a,part))how=0;
   else if(part==1||!std::memcmp(p+a,p+a+1,part-1))how=1;
   out.push_back(how);if(how==1)out.push_back(value);else if(how==2)raw(p+a,part);
  }
 }
};
struct Reader {
 static constexpr bool reading=true;
 const Bytes& in;size_t at;
 void raw(void* p,size_t n){if(n>in.size()-at)throw Stop("frozen phone ends early");std::memcpy(p,in.data()+at,n);at+=n;}
 size_t count(size_t){uint64_t v;raw(&v,8);if(v>(1u<<28))throw Stop("frozen phone is damaged");return size_t(v);}
 void memory(uint8_t* p,size_t n,const uint8_t* original=nullptr){
  for(size_t a=0;a<n;a+=page){
   const size_t part=std::min(page,n-a);uint8_t how,value;raw(&how,1);
   if(how==0&&original)std::memcpy(p+a,original+a,part);
   else if(how==1){raw(&value,1);std::memset(p+a,value,part);}
   else if(how==2)raw(p+a,part);
   else throw Stop("frozen phone is damaged");
  }
 }
};
template<class A,class T,std::enable_if_t<plain<T>,int> =0> void one(A& a,T& v){a.raw(&v,sizeof v);}
template<class A> void one(A& a,Bytes& v){v.resize(a.count(v.size()));a.memory(v.data(),v.size());}
template<class A> void one(A& a,VirtualSIM::File& f);
template<class A,class T> void one(A& a,std::deque<T>& v){v.resize(a.count(v.size()));for(auto& x:v)one(a,x);}
template<class A,class T,std::enable_if_t<!std::is_same_v<T,uint8_t>,int> =0> void one(A& a,std::vector<T>& v){v.resize(a.count(v.size()));for(auto& x:v)one(a,x);}
template<class A,class K,class V> void one(A& a,std::map<K,V>& m){
 const size_t n=a.count(m.size());
 if constexpr(A::reading){m.clear();for(size_t i=0;i<n;i++){K k{};one(a,k);V v{};one(a,v);m.emplace(k,std::move(v));}}
 else for(auto& [k,v]:m){K key=k;one(a,key);one(a,v);}
}
template<class A> void one(A& a,VirtualSIM::File& f){one(a,f.parent);one(a,f.type);one(a,f.structure);one(a,f.recordSize);one(a,f.bytes);}
template<class A,class U,class V> void one(A& a,std::pair<U,V>& p){one(a,p.first);one(a,p.second);}
template<class A,class... T> void all(A& a,T&... v){(one(a,v),...);}
// A structure with pointers in it: they stay those of the phone that reads.
template<class A,class T,class Keep> void around(A& a,T& live,Keep keep){
 T copy=live;if constexpr(!A::reading){T none{};keep(copy,none);}
 a.raw(&copy,sizeof copy);
 if constexpr(A::reading){keep(copy,live);live=copy;}
}
}
template<class A> void Snapshot::parts(A& a,MDI& m){
 auto& c=m.cell;
 all(a,c.powered,c.announced,c.searching,c.camped,c.dedicated,c.burst,c.assign,c.registered,c.releasing,c.wanted,c.carrier,c.scanDone,c.scanBands,
  c.origin,c.frame,c.sent,c.dropped,c.registrations,c.reference,c.sendState,c.receiveState,c.burstFrame,c.downlink);
 auto& s=m.sound;
 all(a,s.synth,s.streamOpen,s.streamRunning,s.sampleAsked,s.playBuffer,s.requestLen,s.ownerObject,s.dspObject,s.attenuation,s.nextCheck);
 all(a,m.memory,m.running,m.helloPending,m.dirty,m.helloAt,m.received,m.sent,m.unhandled);
}
template<class A> void Snapshot::parts(A& a,Bluetooth& b){
 all(a,b.control,b.status,b.grant,b.reason,b.inquiryAt,b.resetAt,b.wakeAt,b.commands,b.unsupported,b.tests,b.dropped,b.input,b.output,b.queued,b.position,b.lengthRead,b.name);
}
template<class A> void Snapshot::parts(A& a,SIMUART& s){
 auto& c=s.card;
 all(a,c.files,c.dir,c.selected,c.record,c.command,c.data,c.response,c.waiting,c.transactions,c.unsupported);
 all(a,s.powered,s.status,s.regs,s.tx,s.rx,s.out,s.want,s.got,s.nextAt,s.powerUps,s.txBytes,s.rxBytes,s.overflows);
}
template<class A> void Snapshot::parts(A& a,FBus& f){all(a,f.wake,f.rx,f.div,f.txAt,f.rxAt,f.dropped,f.incoming,f.outgoing);}
template<class A> void Snapshot::parts(A& a,Keypad& k){all(a,k.held,k.lowLines,k.script,k.scriptAt);}
template<class A> void Snapshot::parts(A& a,MemoryCard& c){
 all(a,c.commandTicks,c.regs,c.status,c.powered,c.inserted,c.commands,c.blocksRead,c.blocksWritten,c.refused,c.eraseCommands,c.blocksErased,c.otherCommands,c.otherBytes);
 all(a,c.state,c.flow,c.address,c.words,c.wordCount,c.wordAt,c.position,c.remaining,c.otherPosition,c.otherReading,c.open,c.closing,c.stopNow,c.tailPassed,
  c.commandDone,c.tailDone,c.programDone,c.dataReady,c.readGroup,c.writeGroup,c.eraseStart,c.eraseEnd,c.eraseStartSet,c.eraseEndSet,c.erasePending);
}
template<class A> void Snapshot::parts(A& a,AudioDSP& d){
 all(a,d.running,d.fifo,d.fifoWrite,d.fifoRead,d.syncBytes,d.line,d.incoming,d.sequence,d.readyAt,d.lineAt,d.sentAt,d.framesIn,d.framesOut,d.badFrames,d.requests,
  d.booted,d.dspStopped,d.mcuAt,d.frac,d.toDsp);
 auto& c=d.core;uint8_t made=c.ram!=nullptr;one(a,made);if(!made)return;
 if constexpr(A::reading){char why[256]={};if(!c.ram&&!audio_dsp_boot(&c,why,sizeof why))throw Stop(std::string("audio DSP: ")+why);}
 else dsp_cpu_settle(&c.cpu);
 Bytes original(AUDIO_DSP_FLASH_SIZE,0xff);std::copy_n(d.firmware.begin(),std::min<size_t>(d.firmware.size(),original.size()),original.begin());
 a.memory(c.flash,AUDIO_DSP_FLASH_SIZE,original.data());a.memory(reinterpret_cast<uint8_t*>(c.ram),DSP_CPU_RAM_WORDS*sizeof *c.ram);
 around(a,c.cpu,[](DspCpu& to,const DspCpu& from){to.ram=from.ram;to.flash=from.flash;to.ext_read=from.ext_read;to.ext_write=from.ext_write;to.io_read=from.io_read;to.io_write=from.io_write;to.io_ctx=from.io_ctx;to.fast=from.fast;to.mark=from.mark;});
 around(a,*c.io,[](DspChip& to,const DspChip& from){to.mem_read=from.mem_read;to.mem_write=from.mem_write;to.mem_ctx=from.mem_ctx;to.i2c_byte=from.i2c_byte;to.mmc_cmd=from.mmc_cmd;to.mmc_data=from.mmc_data;});
 all(a,c.flash_cmd,c.flash_reads,c.flash_writes,c.dac_words,c.link_free_at,c.link_warned,c.codec,c.codec_n,c.codec_b0,c.codec_bclk_hz,c.codec_bclks,c.dac_left,c.dac,c.link_out,c.link_out_head,c.link_out_n,c.card_now);
 if constexpr(A::reading)c.fast=dsp_cpu_fast(&c.cpu,c.fast); // what it remembers of the code belongs to the other memory
}
template<class A> void Snapshot::parts(A& a,Bus& b){
 all(a,b.ram,b.internal,b.dspMemory,b.memctl,b.groupEnable,b.groupPending,b.flashState,b.flashStatus,b.flashLockSetup,b.erase,b.sectorOpen,b.lockCycle,b.idBank,b.lockedOperations);
 for(size_t i=0;i<b.image.banks.size();i++){
  uint8_t own=!b.flashOverlay[i].empty();one(a,own);
  if(own&&b.flashOverlay[i].empty())b.flashOverlay[i]=b.image.banks[i];
  if(own)a.memory(b.flashOverlay[i].data(),b.flashOverlay[i].size(),b.image.banks[i].data());else b.flashOverlay[i].clear();
 }
 all(a,b.flashPrograms,b.flashErases,b.flashEraseCompleted,b.cDrivePrograms,b.cDriveEraseCompleted,b.resetCause,b.restarts,b.rtcBase,b.rtcFraction,b.rtcAnchorTick,b.rtcInterruptConfigured,b.rtcEvent,
  b.flashConfiguration,b.latch,b.restlessReads,b.reads,b.writes,b.lcdTransfers,b.traceWrites,b.panel,b.power,b.cbusReadyAt);
 parts(a,b.mdi);parts(a,b.bluetooth);parts(a,b.fbus);parts(a,b.sim);parts(a,b.audio);parts(a,b.keypad);parts(a,b.card);
 all(a,b.boardAt,b.startKeyHeld,b.watchdogEnd,b.chipWatchdogEnd,b.chipWatchdogFired,b.cbusFrame,b.cbusCommand,b.cbusHigh,b.cbusLow,b.companions,b.adcSelect,b.cbusDone,b.cbusTransactions,b.timers,b.tick,
  b.frameAnchor,b.frameRemainder,b.frameCounter,b.frameReload,b.frameNumber,b.frameCompare,b.gpioOutput,b.gpioDirection,b.gpioConfig,b.irqEnable,b.irqGate,b.irqNext,b.irqCache,b.mapEpoch,b.irqEntries,
  b.dmaWaiting,b.dma,b.dmaDue,b.dmaConfig,b.clockControl,b.program,b.nextDma,b.dmaCompleted);
}
template<class A> void Snapshot::parts(A& a,CPU& c){
 all(a,c.r,c.cpsr,c.cpControl,c.ttbr,c.dacr,c.fcse,c.fsr,c.ifsr,c.far,c.undefinedEntries,c.maintenance,c.maskRomCalls,c.abortEntries,c.instructionTLB,c.dataTLB,c.userAccess,c.timing,
  c.spent,c.resultAt,c.resultRegister,c.afterStore,c.storing,c.idleSkipped,c.idlePass,c.idlePC,c.idleTries,c.sampleIn,c.effects,c.lastWalk,c.tlbGeneration,c.sectionsCached,c.tlbHits,c.tlbMisses,
  c.ordinaryHigh,c.fiqHigh,c.stackLink,c.savedStatus,c.retired,c.instructions,c.opcode,c.clockPhase,c.clockCpuAnchor,c.clockBoardAnchor,c.mdiPollBucket,c.clockMultiplier,c.clockCarryAt,c.clockAdjusted,
  c.stepAccesses,c.stepMul,c.stepMemCycles,c.icache,c.dcache,c.lastCB,c.lastFetchBlk,c.stepRefill,c.stepTrap,c.stepPlain);
 if constexpr(A::reading){c.idleMark={};c.fastFetch={};c.fastRead={};c.fastWrite={};} // addresses in the other phone's memory
}
std::string Snapshot::kind(const Bus& b,const std::string& settings){
 std::string s=b.image.model.name;auto add=[&](uint64_t v){s+=" "+std::to_string(v);};
 for(auto& bank:b.image.banks)add(digest(bank));
 add(b.ram.size());add(b.guestClockDivider);add(b.power.timed);add(b.cbusTimed);add(b.fbus.enabled);add(b.audio.real?digest(b.audio.firmware):0);
 for(auto v:b.deviceIdentity)add(v);
 return s+" "+NetworkProfile::current().label()+" "+settings;
}
namespace {
std::string prevented(const CPU& c){
 if(c.cacheData)return "functional caches are on";
 if(c.bus.bluetooth.firmwareEnabled())return "the Bluetooth module runs its own firmware";
 if(c.bus.radio.wanted||c.bus.radio.running)return "the cellular DSP runs its own program";
 if(c.bus.mdi.packetCell)return "packet data is on";
 if(c.waiting||c.tiConfig)return "it does not run Nokia's firmware";
 return "";
}
uint64_t slot(const MemoryCard& c){return c.inserted?digest(c.contents)^uint64_t(c.writeProtected)^mix(seed,c.cid.data(),c.cid.size()):0;}
}
void Snapshot::freeze(CPU& c,const std::string& settings,const std::string& path){
 if(const auto why=prevented(c);!why.empty())throw std::invalid_argument("this phone cannot be frozen: "+why);
 Writer w;w.out.reserve(24u<<20);const uint64_t shape=layout(),now=hostMs(),card=slot(c.bus.card);
 std::string is=kind(c.bus,settings);w.raw(magic,8);w.raw(&shape,8);w.raw(&now,8);w.raw(&card,8);w.count(is.size());w.raw(is.data(),is.size());
 parts(w,c.bus);parts(w,c);
 const uint64_t check=mix(seed,w.out.data(),w.out.size());w.raw(&check,8);
 const std::string temp=path+".tmp";
 {std::ofstream f(temp,std::ios::binary|std::ios::trunc);f.write(reinterpret_cast<const char*>(w.out.data()),std::streamsize(w.out.size()));f.close();
  if(!f){std::error_code ignored;std::filesystem::remove(temp,ignored);throw std::invalid_argument("the frozen phone could not be written");}}
 std::filesystem::rename(temp,path);
 std::cerr<<"FROZEN: "<<path<<", "<<w.out.size()/1024<<" KiB\n";
}
std::string Snapshot::thaw(CPU& c,const std::string& settings,const std::string& path,const std::array<Bytes,3>& flash,bool elapse){
 if(const auto why=prevented(c);!why.empty())return why;
 std::ifstream f(path,std::ios::binary|std::ios::ate);if(!f)return "there is none";
 Bytes b(size_t(f.tellg()));f.seekg(0);if(b.size()<48||!f.read(reinterpret_cast<char*>(b.data()),std::streamsize(b.size())))return "it cannot be read";
 uint64_t check;std::memcpy(&check,b.data()+b.size()-8,8);b.resize(b.size()-8);
 if(std::memcmp(b.data(),magic,8)||mix(seed,b.data(),b.size())!=check)return "the file is damaged";
 Reader r{b,8};uint64_t shape,then,card;r.raw(&shape,8);r.raw(&then,8);r.raw(&card,8);
 if(shape!=layout())return "another version wrote it";
 std::string is(r.count(0),0);r.raw(is.data(),is.size());
 if(is!=kind(c.bus,settings))return "it is of another phone or other settings";
 if(card!=slot(c.bus.card))return "it had another memory card";
 // Into a second phone first: this one stays as it was if anything is wrong.
 auto next=std::make_unique<Bus>(c.bus.image,uint32_t(c.bus.ram.size()>>20));
 {Reader look=r;auto& n=*next;all(look,n.ram,n.internal,n.dspMemory,n.memctl,n.groupEnable,n.groupPending,n.flashState,n.flashStatus,n.flashLockSetup,n.erase,n.sectorOpen,n.lockCycle,n.idBank,n.lockedOperations);
  for(size_t i=0;i<n.image.banks.size();i++){
   uint8_t own;one(look,own);if(own){n.flashOverlay[i]=n.image.banks[i];look.memory(n.flashOverlay[i].data(),n.flashOverlay[i].size(),n.image.banks[i].data());}
   const auto& kept=flash[i].empty()?n.image.banks[i]:flash[i];
   if((own?n.flashOverlay[i]:n.image.banks[i])!=kept)return "the phone has been used since";
  }}
 next.reset();
 parts(r,c.bus);parts(r,c);if(r.at!=b.size())throw Stop("frozen phone has something left over");
 const uint64_t now=hostMs();
 if(elapse&&now>then){
  c.bus.tick=c.boardTime();c.bus.setRunningClock(std::nullopt,int64_t((now-then)/1000));
 }
 std::cerr<<"THAWED: "<<path<<", frozen for "<<(now>then?(now-then)/1000:0)<<" s\n";
 return "";
}
}
