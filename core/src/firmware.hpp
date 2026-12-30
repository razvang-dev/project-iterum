#pragma once
#include <cstdint>
#include <vector>
#include <string>
#include <array>
#include <stdexcept>
namespace iterum {
using Bytes=std::vector<uint8_t>;
struct Bank { uint32_t base,size; uint16_t maker,device; };
// americas: GSM 850/1900 instead of 900/1800, and the phone's own IMEI type code.
// Values that differ between the phones. The N-Gage's and the QD's were read on
// real ones (ngage-emu docs/HARDWARE.md); the RH-47 is taken to be as the QD.
struct PhoneValues {
 uint16_t chipRevision,sensorId,sensor97,pins;    // 0x0c14b000, UEM companion 0x80 and 0x97, 0x0c14f000 after a reset
 uint16_t genioA,genioB;uint32_t gpioHigh;        // idle input levels
 uint32_t memctl0c,memctl2c,memctl4c;             // memory controller status words
 uint32_t eraseMs,bootEraseMs;                    // a 64 KiB sector and a boot sector
 bool sectorLock;                                 // every sector is protected after a reset
 unsigned dataFillFlash,codeFillFlash;            // cycles of a cache line fill from flash
 unsigned dmaTicks,dmaCycles,dmaRow,dmaFlash,dmaLcd; // a word copied: bus ticks and CPU cycles; cycles more between rows, from flash; ticks to the LCD
};
inline constexpr PhoneValues ngageValues{0x0082,0x0442,0x7f00,0,0x3c56,0x119f,0x00800000,0xbabf6dff,0x001d4cff,0x003d6dff,400,400,false,46,67,18,50,16,36,4};
inline constexpr PhoneValues qdValues{0x1081,0x0461,0x6e00,0x0a00,0x3450,0x021e,0x000c0000,0xbabf77ff,0x001d52ff,0x003d73ff,700,200,true,43,64,16,67,14,26,5};
struct Board { const char* name; std::vector<Bank> flash; bool adsp, hotSwap, americas=false; uint32_t resetHz=26000000, cpuId=0x54029152, cacheId=0x05109149; const PhoneValues& values() const {return hotSwap?qdValues:ngageValues;} };
Board board(const std::string&);
struct Image { Board model; std::vector<Bytes> banks; Bytes bluetooth; uint32_t blocks=0; uint64_t bytes=0; explicit Image(Board);
  uint8_t read(uint32_t) const;
  uint32_t damaged=0,skipped=0; // records with a bad checksum, or outside this board's flash
  // tolerant: load what can be placed and count what is wrong with it.
  void load(const std::string&,bool ppm,bool tolerant=false);
  void dump(const std::string&) const;
};
void decode(Image&);
// Which phone an MCU file is for, from the flash addresses in it; empty if
// they do not tell. RH-29 and RH-47 are alike and reported as rh29: their
// version text tells them apart.
std::string boardOf(const std::string& mcuFile);
Bytes loadFile(const std::string&);
inline uint32_t little(const uint8_t* p,unsigned n){
 uint32_t v=p[0];
 if(n>=2)v|=uint32_t(p[1])<<8;
 if(n>=3)v|=uint32_t(p[2])<<16;
 if(n>=4)v|=uint32_t(p[3])<<24;
 return v;
}
}
