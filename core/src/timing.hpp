#pragma once
#include <array>
#include <cstdint>
namespace iterum {
// What memory costs the ARM9 beyond an instruction's own cycles. The numbers
// are ngbench measurements of a real NEM-4 at 104 MHz with a 26 MHz peripheral
// bus (ngage-emu docs/HARDWARE.md, "CPU and memory timing"). RH-29 is
// assumed to be alike: it has not been measured.
//
// Tags and times only. The caches do not hold data of their own here: a load
// always gives what memory holds, so stale lines are not reproduced.
struct MemoryTiming {
 // CPU cycles a tick of the peripheral bus: four on the N-Gage, three on the QD.
 unsigned busDivider=4,dataFillFlash=46,codeFillFlash=67;
 static constexpr unsigned dataSets=256,codeSets=512,bufferDepth=16,entries=64;
 // Every function takes the cycle it starts at and returns the stall.
 unsigned fetch(uint32_t mva,uint32_t pa,bool cached,unsigned width,uint64_t now);
 unsigned load(uint32_t mva,uint32_t pa,bool cached,unsigned width,uint64_t now);
 unsigned store(uint32_t mva,uint32_t pa,bool cached,bool buffered,unsigned width,uint64_t now);
 unsigned walk(uint32_t firstPa,uint32_t secondPa,bool twoLevels,uint64_t now);
 // CP15 c7; the MCR's own cycles included.
 unsigned cacheOperation(unsigned crm,unsigned op2,uint32_t value,uint64_t now);
 void reset(){const MemoryTiming was=*this;*this=MemoryTiming();busDivider=was.busDivider;dataFillFlash=was.dataFillFlash;codeFillFlash=was.codeFillFlash;}
 // One of the two 64-entry TLBs: which mappings the processor still holds.
 struct TLB {
  std::array<uint32_t,entries> base{},mask{},serial{}; // serial 0: empty
  unsigned victim=0;bool counting=false;uint64_t since=0;
  int find(uint32_t mva) const;
  unsigned take(uint32_t mva,uint32_t span,uint64_t now); // a miss: the slot it fills
  void flush();
  void drop(uint32_t mva);
  uint32_t next=0;
 };
 TLB codeTLB,dataTLB;
 uint64_t codeMisses=0,dataMisses=0,writeBacks=0;
 bool lastFetchLine(uint32_t mva) const {return (mva|15u)==line;}
 // The commonest outcomes, for the fast lane in cpu.cpp: a load or a store that
 // costs nothing because the data cache holds the line.
 bool loadHits(uint32_t mva) const {const auto& s=data[(mva>>4)&(dataSets-1)];const uint32_t tag=(mva&~15u)|1;return (s[0]&~2u)==tag||(s[1]&~2u)==tag;}
 bool storeHits(uint32_t mva) const {const auto& s=data[(mva>>4)&(dataSets-1)];const uint32_t tag=(mva&~15u)|3;return s[0]==tag||s[1]==tag;}
private:
 std::array<std::array<uint32_t,2>,dataSets> data{}; // line address | 1 valid | 2 dirty
 std::array<std::array<uint32_t,2>,codeSets> code{};
 std::array<uint8_t,dataSets> dataVictim{};std::array<uint8_t,codeSets> codeVictim{};
 uint32_t line=0,nextFetch=0;
 unsigned dirty=0,drainFraction=0;
 std::array<uint64_t,bufferDepth> leaves{};unsigned head=0,waiting=0;uint64_t empty=0,issued=0;
 std::array<uint32_t,4> row{};
 uint64_t busFree=0;
 bool openRow(uint32_t pa);
 uint64_t peripheral(uint32_t pa,bool write,uint64_t from);
 uint64_t uncachedRead(uint32_t pa,unsigned width,uint64_t now);
 uint64_t writeDone(uint32_t pa,unsigned width,uint64_t from);
 uint64_t fill(uint32_t pa,bool victimDirty,bool instruction,uint64_t now);
 int findData(uint32_t mva) const;
 unsigned clean(unsigned set,unsigned way,bool invalidate);
};
}
