#pragma once
#include "firmware.hpp"
#include "display.hpp"
#include "mdi.hpp"
#include "bluetooth.hpp"
#include "sim.hpp"
#include "audio_dsp.hpp"
#include "radio_dsp.hpp"
#include "keypad.hpp"
#include "memory_card.hpp"
#include "timing.hpp"
#include "cache_data.hpp"
#include "power.hpp"
#include "fbus.hpp"
#include <algorithm>
#include <array>
#include <map>
#include <optional>
#include <sstream>
namespace iterum {
struct Stop:std::runtime_error{using std::runtime_error::runtime_error;};
// The guest or the UEM removed the supply. An orderly end, not an error.
struct PowerOff:Stop {using Stop::Stop;};
struct MMUFault:Stop {bool fetch=false;using Stop::Stop;};
struct Undefined:Stop {using Stop::Stop;};
// The guest asked the hardware to restart it.
struct GuestReset:Stop {uint16_t cause=0;using Stop::Stop;};
struct Bus {
 Image& image; Bytes ram,internal,dspMemory; bool controller=false, bringup=false;
 std::map<uint32_t,uint32_t> memctl;
 std::array<uint16_t,7> groupEnable{},groupPending{};
 std::array<uint8_t,3> flashState{};
 std::array<bool,3> flashStatus{},flashLockSetup{};
 struct FlashErase {bool active=false,suspended=false;uint32_t offset=0,length=0;uint16_t toggle=0;uint64_t end=0,remaining=0;};
 std::array<FlashErase,3> erase{};
 static constexpr uint64_t eraseTicks=41600000; // nominal 400 ms at 104 MHz
 uint64_t eraseTime(uint32_t length) const {const auto& v=image.model.values();return (length<0x10000?v.bootEraseMs:v.eraseMs)*104000ull;}
 // The QD's flash protects its sectors until the software opens them: 0x60
 // twice, then 0x60 to the sector, with address bit 7 set to open it.
 std::array<std::array<bool,264>,3> sectorOpen{};
 std::array<uint8_t,3> lockCycle{};std::array<uint32_t,3> idBank{};
 size_t sectorAt(size_t bank,uint32_t offset) const;
 uint32_t flashPartition(size_t bank) const {return !image.model.hotSwap?0x200000u:bank?0x80000u:0x100000u;}
 bool sectorLocked(size_t bank,uint32_t offset) const {return image.model.values().sectorLock&&!sectorOpen[bank][sectorAt(bank,offset)];}
 uint64_t lockedOperations=0;
 void syncErase(size_t);
 std::array<Bytes,3> flashOverlay{};
 uint64_t flashPrograms=0,flashErases=0,flashEraseCompleted=0,cDrivePrograms=0,cDriveEraseCompleted=0;
 bool tracePMM=false,traceFlash=false;
 // A restart as from power-on that keeps what a phone keeps: SDRAM, on-chip
 // RAM, NOR, the card, the UEM's clock and battery registers, keys held.
 void restart(uint16_t cause);
 uint16_t resetCause=0;uint64_t restarts=0;
 // First tick at which anything can happen without the CPU's doing.
 uint64_t nextQuiet() const;
 bool provisionFresh();
 // Optional pre-boot host calendar provisioning; never invoked by the guest.
 void syncStartupClockAt(int year,int month,int day,int hour,int minute,int second);
 // Sets the clock of a phone that is running, without the phone's doing. Its
 // kernel counts ticks since 2000 and the UEM the seconds since the day it was
 // switched on began; all of it moves together, forward only. target: the wanted
 // date and time in seconds since 1970, or nothing for so many seconds on. False:
 // it has to be restarted for that.
 bool setRunningClock(std::optional<int64_t> target,int64_t ahead=0);
 bool cDriveErased() const;
 bool loadFlashState(const std::string&);
 void saveFlashState(const std::string&);
 // Battery-backed UEM domain. Guest calendar date remains in firmware's
 // own permanent memory. The hardware day/time counter and UEM 2-4 survive
 // resets, main-battery loss and (normally) elapsed host time between runs.
 static constexpr uint64_t rtcRate=104000000;
 uint64_t rtcBase=0,rtcFraction=0,rtcAnchorTick=0;
 // RTC timing events are latched in UEM interrupt status 0x35, and
 // enabled through its active-low interrupt mask 0x36.
 bool rtcInterruptConfigured=false;
 uint64_t rtcEvent=~0ull;
 void scheduleRTC();
 void advanceRTC();
 void resetRTCDay();
 void loadRTCTime(unsigned hour,unsigned minute);
 bool traceRTC=false;
 uint64_t rtcSeconds() const {return rtcBase+(tick-rtcAnchorTick)/rtcRate+(rtcFraction+(tick-rtcAnchorTick)%rtcRate)/rtcRate;}
 uint64_t rtcSubticks() const {return (rtcFraction+(tick-rtcAnchorTick)%rtcRate)%rtcRate;}
 // Explicit host timestamps make the battery domain testable. Default
 // parameters use the system clock, not the host's calendar date in the guest.
 bool loadClockState(const std::string&,bool advanceOffline=true);
 bool loadClockStateAt(const std::string&,uint64_t hostMs,bool advanceOffline=true);
 void saveClockState(const std::string&) const;
 void saveClockStateAt(const std::string&,uint64_t hostMs) const;
 std::array<uint32_t,3> flashConfiguration{};
 std::map<uint32_t,uint32_t> latch;
 // Reads of devices whose answer can change without an event nextQuiet knows.
 uint64_t restlessReads=0;
 uint64_t reads=0,writes=0,lcdTransfers=0,traceWrites=0;
 std::string debugLine;
 std::vector<std::pair<uint32_t,uint32_t>> lcdTrace;
 LCDPanel panel;
 MDI mdi;
 Bluetooth bluetooth;
 PowerSensors power; FBus fbus;
 bool cbusTimed=false;uint64_t cbusReadyAt=0;
 SIMUART sim;
 AudioDSP audio;
 RadioDSP radio; // the cellular DSP with its own program, when wanted
 Keypad keypad;
 // The device identity the fabricated mask-ROM security record carries. Default
 // is a structurally valid NEM-4 IMEI (TAC 35152100, which every NEM-4 shares,
 // with a 000000 placeholder serial), encoded as 'A'+14 digits+'F' nibble-
 // swapped. ITERUM_IMEI / ITERUM_DEVICE_ID override it with a real unit's IMEI.
 std::array<uint8_t,8> deviceIdentity={0x3a,0x15,0x25,0x01,0x00,0x00,0x00,0xf0};
 // Keypad lines, UEM interrupt output and power key.
 static constexpr uint64_t powerHoldTicks=520000000; // operator holds the key 5 s nominal
 uint64_t boardAt=0; // next audio link or key event
 bool startKeyHeld=true;
 // UEM watchdog: 32 units after reset, restarted by 8-bit writes to register
 // 12h; about 1.13 s a unit as measured on a phone. Zero switches off.
 static constexpr uint64_t watchdogUnit=117520000;
 uint64_t watchdogEnd=32*watchdogUnit;
 // The ASIC's own watchdog, 0x0c150006: ENOS writes 28h every 2.9 s, in units of
 // 0.2 s. It runs from the first write on and restarts the phone.
 uint64_t chipWatchdogEnd=~0ull;bool chipWatchdogFired=false;
 uint32_t gpioLevels() const;
 void keysChanged();
 void setKeys(uint32_t held);
 void boardEvents();
 void rescheduleBoard();
 void uemLine();
 uint16_t cbusFrame=0,cbusCommand=0,cbusHigh=0,cbusLow=0;
 std::array<uint32_t,512> companions{};
 uint16_t adcSelect=0;
 bool cbusDone=false;
 uint64_t cbusTransactions=0;
 struct Timer {uint32_t mode=0,served=0,prescale=0,counter=0,reload=0;uint64_t anchor=0,fraction=0;};
 std::array<Timer,6> timers{};
 uint64_t tick=0;
 uint64_t frameAnchor=0,frameRemainder=0;
 uint16_t frameCounter=159,frameReload=159,frameNumber=0,frameCompare=0;
 void syncFrame();
 uint32_t gpioOutput=0,gpioDirection=0,gpioConfig=0;
 void syncTimer(unsigned);
 std::array<uint32_t,6> irqEnable{};
 // Sources 0 to 31 as the CPU's checks see them, for IRQ and FIQ. Of the
 // others only 46, the current sensor, is there; it stands in for bit 31.
 static constexpr uint32_t sensorBit=1u<<31;
 std::array<uint32_t,2> irqGate{};
 void gateIrq(){for(unsigned k=0;k<2;k++)irqGate[k]=(irqEnable[3*k]&~sensorBit)|(irqEnable[3*k+1]&(1u<<14)?sensorBit:0u);}
 uint32_t timerPending();
 // The interrupt inputs only change at a scheduled device event or when the
 // guest touches a device. pendingNow() keeps the last evaluation until then.
 uint64_t irqNext=0;uint32_t irqCache=0;
 uint64_t nextIrqEvent() const;
 uint32_t pendingNow(){if(tick>=irqNext){irqCache=timerPending();irqNext=nextIrqEvent();}return irqCache;}
 // An interrupt the CPU would take now, given its masks.
 bool pendingInterrupt(uint32_t cpsr){auto p=pendingNow();return (!(cpsr&0x40u)&&(p&irqGate[1]))||(!(cpsr&0x80u)&&(p&irqGate[0]));}
 // Bumped whenever a remembered host page may stop being valid.
 uint32_t mapEpoch=1;
 uint8_t* hostPage(uint32_t physical,bool writing);
 // True when a physical address is a slow peripheral register rather than main
 // memory (SDRAM/NOR/internal SRAM), used by the timing model to pick a latency.
 bool deviceAt(uint32_t a) const;
 uint64_t irqEntries=0;
 MemoryCard card;
 std::array<bool,7> dmaWaiting{};
 static bool cardPort(uint32_t);
 bool cardReadyFor(unsigned channel) const;
 uint64_t cardTicks(unsigned channel) const;
 void cardSupply();
 // Runtime card removal/insertion. Only the QD can hot-swap; NEM-4 refuses.
 bool removeCard();
 bool insertCard();
 void syncMMC();
 std::array<std::array<uint32_t,16>,7> dma{};
 std::array<uint64_t,7> dmaDue{};
 uint32_t dmaConfig=0x97643272;
 // Clock control, a set (+14) and clear (+18) pair; its value on a running
 // NEM-4. Bits 7-10 choose the memory card's clock.
 uint32_t clockControl=0x2a118480;
 // The peripheral bus and timers 0 to 4 run at the CPU's clock / (bits 15-19 + 1):
 // 26 MHz on the N-Gage, 34.67 MHz on the QD.
 bool guestClockDivider=image.model.hotSwap;
 unsigned peripheralDivider() const {return guestClockDivider?((clockControl>>15)&31)+1:4;}
 uint64_t timerDivisor(unsigned i)const{return (i==5?3174ull:uint64_t(peripheralDivider()))*(timers[i].prescale+1ull);}
 // A word program keeps its 2 MiB bank busy for a time, typical by the data
 // sheet: 11.5 us.
 struct FlashProgram {bool active=false;uint32_t offset=0;uint16_t data=0,toggle=0;uint64_t end=0;};
 std::array<FlashProgram,3> program{};
 static constexpr uint64_t programTicks=1196;
 bool programming(size_t bank); // still under way; ends it when its time is up
 uint64_t nextDma=0,dmaCompleted=0;
 void scheduleDMA(unsigned channel,uint32_t command);
 void syncDMA();
 uint32_t dmaStep(uint32_t) const;
 bool diagnosticRead(uint32_t,unsigned,uint32_t&);
 bool diagnosticWrite(uint32_t,unsigned,uint32_t);
 // Expanded SDRAM must end before the ASIC aperture at 0x0c000000.
 static size_t ramBytes(uint32_t mib){if(mib<16||mib>32)throw std::invalid_argument("SDRAM must be 16..32 MiB");return size_t(mib)<<20;}
 explicit Bus(Image& i,uint32_t ramMiB=16):image(i),ram(ramBytes(ramMiB)),internal(i.model.hotSwap?65536:2048),dspMemory(0xf0000),panel(i.model.hotSwap),keypad(i.model.hotSwap){power.current.reset(companions,0);audio.fitted=i.model.adsp;audio.card=&card;card.powered=!i.model.hotSwap;mdi.cell.carrier=i.model.americas?128:0;latch[0x0c14f000]=i.model.values().pins;if(i.model.hotSwap)power.setQD();
  // The RH-47 firmware runs only with a type code of its own model (or a test
  // range) in the IMEI: 01033900, serial number zero as above.
  if(i.model.americas)deviceIdentity={0x0a,0x01,0x33,0x09,0x00,0x00,0x00,0xf0};
  // DevSound reads its play buffer straight from guest SDRAM (0x0a000000).
  mdi.readSample=[this](uint32_t a)->uint16_t{uint64_t off=uint64_t(a)-0x0a000000ull;return a>=0x0a000000&&off+2<=ram.size()?uint16_t(ram[off]|(ram[off+1]<<8)):0;};}
 uint32_t read(uint32_t,unsigned);
 void write(uint32_t,unsigned,uint32_t);
};
struct CPU {
 Bus& bus;std::array<uint32_t,16> r{}; uint32_t cpsr=0xd3,cpControl=0,ttbr=0,dacr=0,fcse=0,fsr=0,ifsr=0,far=0;
 uint64_t undefinedEntries=0,maintenance=0,maskRomCalls=0,abortEntries=0;
 struct UserTrace {uint64_t at=0;uint32_t pc=0,psr=0,a=0,b=0,c=0,d=0,lr=0;};
 std::array<UserTrace,1024> userTrace{};
 unsigned userTracePos=0,userTraceCount=0;
 void traceAbort(const MMUFault&,uint32_t) const;
 bool maskRomEntry();
 struct Translation {
  uint32_t virtualPart=0,physicalPart=0,span=0;
  uint8_t domain=0,ap=0,kind=0;
  bool valid=false;
  uint32_t generation=0;
  uint8_t attributes=0;                // the page's C (2) and B (1) bits
  uint32_t firstEntry=0,secondEntry=0; // where the walk read them
 };
 std::array<Translation,1024> instructionTLB{},dataTLB{};
 bool cacheTranslations=false,traceUser=false;
 // Host pointers for 1 KiB granules whose translation and permission were
 // already checked at this privilege. Memory only, never device space.
 struct FastPage {uint32_t key=0,epoch=0;uint8_t* host=nullptr;uint32_t physical=0,serial=0;uint8_t slot=0,attributes=0;};
 std::array<FastPage,1024> fastFetch{},fastRead{},fastWrite{};
 bool userAccess=false; // LDRT and STRT: checked as user code whatever the mode
 bool asUser() const {return userAccess||(cpsr&31)==0x10;}
 FastPage* fastPath(std::array<FastPage,1024>& set,uint32_t va){
  auto& f=set[(va>>10)&1023];
  return f.key==((va&~1023u)|(asUser()?2u:1u))&&f.epoch==bus.mapEpoch?&f:nullptr;
 }
 // Three time bases. measured: what a real NEM-4 takes, from published
 // measurements (timing.hpp, cpu.cpp). cycleTiming: the calibrated ARM920T
 // model below. Neither: one cycle an instruction. measured has precedence.
 bool measured=false;
 bool cacheData=false; // opt-in while guest firmware regression is pending
 DataCache<512> codeContents; DataCache<256> dataContents;
 uint32_t readContents(uint32_t va,uint32_t pa,unsigned width,unsigned attributes,bool code);
 bool writeContents(uint32_t va,uint32_t pa,unsigned width,unsigned attributes,uint32_t val);
 void maintainContents(unsigned crm,unsigned op2,uint32_t value);
 MemoryTiming timing;
 uint32_t spent=0;                 // by the instruction under way
 uint64_t resultAt=0;uint8_t resultRegister=16; // a load's result is late
 bool afterStore=false,storing=false;
 uint64_t now() const {return retired+spent;}
 // ENOS polls in a loop while it has nothing to do. Once a pass has left the
 // CPU exactly as it found it, the passes up to the next event are counted
 // instead of run, with the same result.
 bool skipIdle=true;
 // These two lie where the record had room: frozen phones depend on its size.
 // MCR p15,0,Rd,c7,c0,4: asleep until an interrupt is pending, masked or not.
 // Nokia's firmware never does this; other operating systems do.
 bool waiting=false;
 uint16_t tiConfig=0;              // the ARM925T's own register; kept, without effect
 uint64_t idleSkipped=0;           // ticks counted that way
 void idle(uint64_t end);
 void wait(uint64_t end);
 struct IdleMark {std::array<uint32_t,16> r{};uint32_t cpsr=0;uint64_t retired=0,instructions=0,effects=0,restless=0;bool valid=false;} idleMark;
 std::array<uint64_t,2> idlePass{};
 uint32_t idlePC=~0u;unsigned idleTries=0,sampleIn=0;
 uint64_t effects=0;               // stores and system operations
 void reset();
 uint32_t modified(uint32_t va) const {return va<0x02000000u?va|fcse:va;}
 enum class Access{Fetch,Load,Store};
 void charge(Access,uint32_t va,uint32_t pa,unsigned attributes,unsigned width,FastPage*,const Translation*);
 void waitFor(uint32_t opcode,bool thumbState);
 bool aligned(uint32_t va,unsigned width);
 Translation lastWalk;             // the mapping translateCached just used
 void execute();
 // Ordinary instructions up to the next possible event, with the same results as
 // execute(). None: nothing done, the next one is for execute(). Stopped: the
 // one it came to is for execute().
 enum class Lane{None,Done,Stopped};
 Lane burst(uint64_t end);
 bool fastLane=true;       // ITERUM_NO_FAST_LANE=1: every instruction through execute()
 void fastFill(std::array<FastPage,1024>& set,uint32_t va,uint32_t pa,bool writing);
 uint32_t tlbGeneration=1;bool sectionsCached=false;
 uint64_t tlbHits=0,tlbMisses=0;
 Translation walk(uint32_t va);
 uint32_t permission(uint32_t va,bool writing,const Translation&);
 uint32_t translateCached(uint32_t va,bool writing,bool instruction);
 void invalidateTLB(unsigned crm=7,bool single=false,uint32_t address=0);
 uint32_t translate(uint32_t,bool);
 uint32_t read(uint32_t,unsigned);
 uint32_t fetch(uint32_t,unsigned);
 void write(uint32_t,unsigned,uint32_t);
 std::array<uint32_t,5> ordinaryHigh{},fiqHigh{};
 std::array<std::array<uint32_t,2>,6> stackLink{};
 std::array<uint32_t,6> savedStatus{};
 void setStatus(uint32_t);
 uint32_t& spsr();
 // User and system mode have no SPSR. The ARM manual leaves its use there open;
 // the ARM920T reads the CPSR in its place, so that MOVS PC,LR is a plain return,
 // and has nowhere to write. Games rely on it (Tomb Raider).
 uint32_t readSpsr(){return (cpsr&15)==0||(cpsr&15)==15?cpsr:spsr();}
 void exception(unsigned mode,uint32_t vector,uint32_t link);
 void thumb();
 uint64_t retired=0;               // CPU cycles, whatever the time base charges
 uint64_t instructions=0;uint32_t opcode=0;
 // Optional performance mode. CPU cycles remain in retired; every device
 // sees the unchanged stock-rate board timeline through Bus::tick.
 static constexpr uint32_t maxOverclock=64;
 uint32_t overclock() const{return clockMultiplier;}
 uint64_t boardTime() const{
  if(!clockAdjusted)return retired; // untouched stock path
  const uint64_t elapsed=retired-clockCpuAnchor;
  if(clockMultiplier==1)return clockBoardAnchor+elapsed;
  return clockBoardAnchor+elapsed/clockMultiplier+(elapsed%clockMultiplier>=clockCarryAt);
 }
 void setOverclock(uint32_t factor);
private:
 friend struct Snapshot;
 // Fractional board tick at the anchor, represented exactly over LCM(1..64).
 // Little-endian 32-bit limbs avoid nonportable wide-integer dependencies.
 std::array<uint32_t,3> clockPhase{};
 uint64_t clockCpuAnchor=0,clockBoardAnchor=0,mdiPollBucket=~0ull;
 uint32_t clockMultiplier=1,clockCarryAt=1;
 bool clockAdjusted=false;
public:
 // ARM920T cycle timing (the default without measured): each instruction advances the clock by
 // its true cost (data accesses, pipeline refills on taken branches, multiply
 // penalty) rather than a flat one cycle. ITERUM_TIMING=flat restores the legacy
 // 1:1 time base for bit-exact regression digests.
 bool cycleTiming=true; uint32_t stepAccesses=0,stepMul=0,stepMemCycles=0;
 // ARM920T caches, modeled for timing only: the data itself lives in real
 // memory, these tags just predict hit/miss so line-fill and wait-state stalls
 // land where the hardware would take them. 16 KiB each, 32-byte lines, 64-way,
 // 8 sets, virtually tagged by MVA, round-robin replacement per set.
 struct CacheModel{
  static constexpr unsigned SETS=8,WAYS=64,NONE=0xffffffffu;
  std::array<std::array<uint32_t,WAYS>,SETS> line; std::array<uint8_t,SETS> victim;
  void reset(){for(auto& s:line)s.fill(NONE);victim.fill(0);}
  bool access(uint32_t mva){uint32_t la=mva>>5,set=la&(SETS-1);for(unsigned w=0;w<WAYS;w++)if(line[set][w]==la)return true;line[set][victim[set]]=la;victim[set]=uint8_t((victim[set]+1)&(WAYS-1));return false;}
  void invalidateLine(uint32_t mva){uint32_t la=mva>>5,set=la&(SETS-1);for(unsigned w=0;w<WAYS;w++)if(line[set][w]==la)line[set][w]=NONE;}
 };
 CacheModel icache,dcache;
 // Calibratable AMBA latencies in FCLK cycles (see ITERUM_MEM_* env vars):
 // a cache line fill from SDRAM, an uncacheable access to main memory (SDRAM or
 // NOR - a few cycles, no cache but still fast per access), and an access to a
 // slow CBUS/UEM/ASIC peripheral register.
 uint32_t memLineFill=16,memUncached=3,memDevice=8,memWalk=4;
 uint8_t lastCB=0; // C/B of the most recent translation, for fastFill + slow path
 uint32_t lastFetchBlk=0xffffffffu; // last 32-byte block fetched, for uncached streaming
 void chargeMem(uint32_t mva,uint8_t cb,bool instruction,bool writing,bool device);
 // How the instruction under way ends, for cycleTiming.
 bool stepRefill=false,stepTrap=false,stepPlain=false;
 explicit CPU(Bus& b):bus(b){timing.dataFillFlash=b.image.model.values().dataFillFlash;timing.codeFillFlash=b.image.model.values().codeFillFlash;icache.reset();dcache.reset();}
 uint32_t reg(unsigned n,bool late=false)const{return n==15?r[15]+(late?12:8):r[n];}
 bool condition(unsigned)const;
 void step(){execute();}
 void run(uint64_t count);
 void devices(bool periodic);
 // Observation only: logs what GD1DRV.ldd answers programs about the card.
 struct CardTrace {uint32_t entry=0,leave=0,function=0,buffer=0;} cardTrace;
 bool findCardDriver();
 void observeCardDriver();
 bool peek(uint32_t va,uint8_t& out);
};
std::string hex32(uint32_t);
}
