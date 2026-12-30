#pragma once
#include "radio_path.hpp"
#include <memory>
namespace iterum {
// The cellular DSP (a first-revision C55x inside the UPP) running the program
// that is part of the phone's own firmware, in place of the functional peer in
// mdi.cpp. The MCU leads; the DSP follows in short slices.
struct RadioDSP {
 // The DPLL at 0C148000, which ENOS sets to 9 x 26 MHz, halved: a hypothesis.
 static constexpr uint32_t dspHz=117000000,mcuHz=104000000;
 static constexpr uint64_t sliceTicks=5200; // 50 us
 static constexpr uint16_t sentEvent=0x400,takenEvent=0x200; // interrupt group 2
 bool wanted=false,running=false,stopped=false,traceAir=false;
 // On the heap: together a few hundred KiB, too much for some hosts' stacks.
 struct Parts {RadioDspCore core{};RadioPath path;};
 std::unique_ptr<Parts> parts=std::make_unique<Parts>();
 RadioDspCore& core=parts->core;
 RadioPath& path=parts->path;
 RadioDSP()=default;
 RadioDSP(const RadioDSP&)=delete;
 RadioDSP& operator=(const RadioDSP&)=delete;
 ~RadioDSP(){radio_dsp_free(&core);}
 // Lets it go with what the MCU put in its memory. False: out of memory.
 bool start(const Bytes& memory,const Bytes& flash,Bytes& sdram,TestCell& cell,uint64_t now);
 void follow(uint64_t now,uint16_t& pending);
 uint64_t next() const {return running?mcuAt+sliceTicks:~0ull;}
 int audio(int16_t* out,int max){return running?pcm_take(&core.pcm,out,max):0;}
private:
 uint64_t mcuAt=0,fraction=0;
};
}
