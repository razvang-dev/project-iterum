#pragma once
#include "firmware.hpp"
#include "mmc_identity.hpp"
namespace iterum {
// UPP MMC host controller (0C120600) with one MultiMediaCard behind it.
// Card contents are a raw 512-byte-block image held in memory.
struct MemoryCard {
 enum Status:uint32_t{DataBusy=4,CommandBusy=8,TimedOut=0x40,Responded=0x100};
 enum class State:uint8_t{Idle,Ready,Identify,Standby,Transfer,Sending,Receiving,Programming,Inactive};
 enum class Flow:uint8_t{None,FromCard,ToCard};
 // Measured on a NEM-4 with its 32 MB card, in CPU cycles of 104 MHz. Other
 // cards will differ. Groups are the 64 KiB of addresses last read or written.
 static constexpr uint64_t identityTail=1000;       // nominal
 static constexpr uint64_t nearAccess=12280,farAccess=23120; // response to first byte
 static constexpr uint64_t nextBlock=528,storeOne=30600,storeGroup=2341120,storeLast=85200,storeNext=768;
 uint64_t commandTicks=1320;                        // by the card's clock
 void setClock(unsigned bits);                      // bits 7-10 of the clock control
 std::array<uint32_t,16> regs{0x00a500a5};
 uint32_t status=0;
 Bytes contents;
 std::array<uint8_t,16> cid{},csd{};
 bool fitted=false,powered=true,inserted=false,writeProtected=false,changed=false;
 bool ordinarySynthetic=false; // only ordinary cards eligible for persistent synthetic identity
 std::optional<mmc::CachedRecovery> digestRecovery;
 bool digestCacheHit=false;
 uint64_t commands=0,blocksRead=0,blocksWritten=0,refused=0,eraseCommands=0,blocksErased=0;
 bool traceMMC=false;
 uint64_t eraseGroupBytes() const;
 void insert(Bytes image,bool readOnly);
 void replaceMedia(MemoryCard&& staged); // preserve controller registers, slot power and counters
 // Registers read from the owner's physical card. Hex, 16 bytes, checked.
 void identify(const std::string& cidHex);
 // Select one identity for the entire mounted image, before any guest command.
 // The manual value is considered only when explicitly enabled.
 std::string identify(bool manualEnabled,const std::string& savedCid,const Bytes* firmware=nullptr,size_t keyOffset=0,const std::optional<mmc::Cid>& candidate={},const mmc::RecoveryOptions* recovery=nullptr,const std::optional<mmc::CachedRecovery>& cache={});
 // No inspection of the contents: the identity of an ordinary memory card.
 std::string identifyGeneric();
 void restoreSyntheticIdentity(const std::string& saved);
 void describe(const std::string& csdHex);
 void supply(bool on);
 void controllerReset(); // the phone restarted: registers and card start over
 void setInserted(bool in); // the card physically in the slot (QD hot-swap)
 uint32_t read(unsigned reg);
 void write(unsigned reg,uint32_t value,uint64_t now);
 void advance(uint64_t now);
 uint64_t next() const;
 bool present() const {return fitted&&powered&&inserted;}
 bool portReady(Flow way) const {return present()&&flow==way&&remaining&&!(status&CommandBusy)&&!programDone&&!dataReady;}
 static uint8_t crc7(const uint8_t*,size_t);
 // The slot's pins also reach the NEM-4 audio DSP's second MMC controller. A
 // command from there: the response into out (index byte first), its length, 0
 // for none. Then up to n bytes of the read it started.
 int otherHostCommand(unsigned index,uint32_t argument,uint8_t out[17],uint64_t now);
 int otherHostRead(uint8_t* out,int n);
 uint64_t otherCommands=0,otherBytes=0;
private:
 friend struct Snapshot;
 mmc::Cid imageSynthetic{};
 State state=State::Idle;
 Flow flow=Flow::None;
 uint16_t address=0;
 std::array<uint32_t,4> words{};
 unsigned wordCount=0,wordAt=0;
 uint32_t position=0,remaining=0,otherPosition=0;
 bool otherReading=false;
 bool open=false,closing=false,stopNow=false,tailPassed=false;
 uint64_t commandDone=0,tailDone=0,programDone=0,dataReady=0;
 uint32_t readGroup=~0u,writeGroup=~0u;
 // Byte ranges, [start,end), rounded to the CSD erase-group geometry.
 uint64_t eraseStart=0,eraseEnd=0;
 bool eraseStartSet=false,eraseEndSet=false,erasePending=false;
 void clearErase();
 void clearCommand();
 void endFlow();
 void offBus();
 bool execute(unsigned index,uint32_t argument,uint64_t now);
 bool answer(uint32_t extra=0);
 bool answer(const std::array<uint8_t,16>&);
 uint32_t portRead();
 void portWrite(uint32_t,uint64_t now);
};
}
