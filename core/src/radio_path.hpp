// Ported from ngage-emu, Copyright 2026 Michael Fitzmayer, MIT licence: see
// THIRD-PARTY-NOTICES.md. Reworked for ITERUM's own IT CELL (cell.hpp).
#pragma once
#include "cell.hpp"
extern "C" {
#include "radio_dsp_core.h"
#include "gsm_burst.h"
}
namespace iterum {
// The radio path between IT CELL and the cellular DSP running its own program:
// the cell's carrier as samples at the antenna, and the phone's bursts back.
// A perfect path: no noise, fading, frequency error or neighbour cells.
struct RadioPath {
 void start(TestCell& cell,uint32_t dspHz);
 static void receive(void* self,const RadioFront*,u64 cycle,s16* iq,int pairs);
 static void transmit(void* self,const RadioFront*,u64 cycle,const u16* iq,int n);
 static uint32_t tunedKHz(const RadioFront&); // the receiver's carrier
 static int gain(const RadioFront&);          // and its gain in dB
 uint64_t blocksHeard=0,accessesHeard=0,badBlocks=0;
 bool trace=false;
private:
 TestCell* cell=nullptr;
 uint32_t hz=1;
 uint64_t slot=~0ull;              // the timeslot in phase
 std::array<u16,GSM_SLOT> phase{};
 struct Block {u8 burst[4][GSM_BURST];uint64_t frame=~0ull;};
 std::array<Block,8> down{};       // what each timeslot is sending
 u8 up[4][GSM_BURST]{};uint64_t upFrame=0;int upCount=0;
 std::array<u16,1024> sent{};unsigned sentCount=0;uint64_t sentAt=0;
 uint64_t airTime(uint64_t cycle) const;
 void burst(u8* bits,uint64_t slot);
 void heard();
};
}
