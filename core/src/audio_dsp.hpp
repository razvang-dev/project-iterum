#pragma once
#include "firmware.hpp"
#include "memory_card.hpp"
#include <deque>
#include <utility>
extern "C" {
#include "audio_dsp_core.h"
}
namespace iterum {
// NEM-4's audio DSP (TMS320DA250), the far end of the ADSPComm serial link.
// With its flash image loaded (loadFirmware) this runs the real DSP: the
// DSP core decodes MP3/AAC and drives the codec, and its link bytes and DAC
// samples cross into the emulator. Without an image it falls back to a
// functional peer that only acknowledges frames, so the phone still boots.
struct AudioDSP {
 static constexpr uint64_t byteTicks=18056;   // ten bits at 57600 bit/s, 104 MHz
 static constexpr uint64_t bootTicks=1040000; // nominal 10 ms, unmeasured (stub)
 static constexpr uint16_t receiveEvent=0x20,transmitEvent=0x10;
 static constexpr uint32_t mcuHz=104000000u;  // the MCU clock the link is timed against
 static constexpr uint32_t sliceTicks=5200u;  // ~50 us: how often the DSP is serviced
 bool fitted=false,running=false;
 // Serial transport to the MCU (shared by both the real DSP and the stub).
 std::array<uint8_t,16> fifo{};
 unsigned fifoWrite=0,fifoRead=0,syncBytes=0;
 std::deque<uint8_t> line;
 Bytes incoming;
 uint8_t sequence=0;
 uint64_t readyAt=0,lineAt=0,sentAt=0;
 uint64_t framesIn=0,framesOut=0,badFrames=0,requests=0;
 // Real DSP core, used when a flash image is loaded.
 AudioDspCore core{};
 Bytes firmware;                               // the ADSP flash image
 bool real=false,booted=false,dspStopped=false;
 uint64_t mcuAt=0,frac=0;                       // MCU-cycle base and the fraction carried
 std::deque<std::pair<uint64_t,uint8_t>> toDsp; // MCU->DSP bytes with their MCU cycle
 // Loads the ADSP flash image; on success later power-ons run the real DSP.
 bool loadFirmware(const uint8_t* data,size_t size);
 MemoryCard* card=nullptr; // the slot its second MMC controller shares, if any
 ~AudioDSP(){audio_dsp_free(&core);}
 AudioDSP()=default;
 AudioDSP(const AudioDSP&)=delete;
 AudioDSP& operator=(const AudioDSP&)=delete;
 int audio(int16_t* out,int max); // decoded samples (16-bit mono, 48 kHz)

 uint64_t next() const;
 void power(bool on,uint64_t now);
 void advance(uint64_t now,uint16_t& pending);
 uint16_t positions() const {return uint16_t(fifoWrite<<4|fifoRead);}
 uint16_t take();
 void put(uint8_t byte,uint64_t now);
 void burst(unsigned bytes,uint64_t now){sentAt=now+bytes*byteTicks;}
private:
 void send(Bytes frame,uint64_t now); // stub: queue a DSP->MCU frame on the line
 void frame(const Bytes&,uint64_t now); // stub: fake an answer to one frame
 void follow(uint64_t now);           // real: shuttle bytes and run the DSP
};
}
