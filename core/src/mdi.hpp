#pragma once
#include "firmware.hpp"
#include "cell.hpp"
#include "audio.hpp"
#include <deque>
extern "C" {
#include "companion/cell.h"
}
namespace iterum {
// UPP MCU/DSP dual-port memory and explicitly functional PhoNet peer.
// This does not execute the DSP instruction set.
struct MDI {
 TestCell cell;
 bool packetCell=false; NgCell packet{}; std::deque<Bytes> packetOutput; uint64_t packetDropped=0;
 uint64_t packetDue()const{return packetCell?ng_cell_next(&packet):~0ull;}
 PhoneAudio sound;                 // tones + DevSound PCM (resources 0xF3/0xE8)
 PhoneAudio::ReadSample readSample; // reads a guest sample for DevSound; set by Bus
 static constexpr unsigned words=250, tx=0, rx=0x1f4, txWrite=0x3e8,txRead=0x3ea,rxWrite=0x3ec,rxRead=0x3ee;
 Bytes memory=Bytes(0x20000);
 bool traceRadio=false,running=false,helloPending=false,dirty=false;
 uint64_t helloAt=0,received=0,sent=0,unhandled=0;
 uint16_t get(unsigned offset) const;
 void put(unsigned offset,uint16_t value);
 void release(uint64_t tick);
 bool enqueue(const Bytes&,uint16_t& pending);
 void advance(uint64_t tick,uint16_t enabled,uint16_t& pending);
};
}
