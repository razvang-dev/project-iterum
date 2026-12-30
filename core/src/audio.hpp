#pragma once
#include "firmware.hpp"
#include <functional>
extern "C" {
#include "synth.h"
}
namespace iterum {

// The phone's audio front end, as ENOS drives it over the MCU/DSP mailbox.
// The cellular DSP has no program to run here, so PhoneAudio answers its two
// audible duties directly: key/alert tones (PhoNet resource 0xF3) and the
// DevSound PCM stream (resource 0xE8). Both feed one SoundSynth, mixed to
// 16-bit mono at AUDIO_HZ for the frontend. This is the protocol-level stand
// in; MP3/AAC playback is the separate audio DSP (audio_dsp).
struct PhoneAudio {
 // Reads one 16-bit guest sample at a byte address (DevSound's play buffer).
 using ReadSample=std::function<uint16_t(uint32_t)>;
 // Sends a finished PhoNet frame back to the MCU (the DSP-to-MCU ring).
 using SendFrame=std::function<void(const Bytes&)>;

 static constexpr uint32_t mcuHz=104000000u; // settled MCU clock
 static constexpr uint32_t streamHz=16000u;  // DevSound sample rate
 static constexpr uint32_t maxStreamLen=4096u;
 static constexpr uint8_t volumeLevels=10u;
 static constexpr uint8_t muted=0xFFu;

 SoundSynth synth{};
 // DevSound play state.
 bool streamOpen=false,streamRunning=false,sampleAsked=false;
 uint32_t playBuffer=0,requestLen=0;
 uint8_t ownerObject=0,dspObject=0,attenuation=muted;
 uint64_t nextCheck=0;

 // Carries the synthesizer's timeline to cycle now (fills in silence or tone).
 void run(uint64_t now){synth_run(&synth,now,mcuHz);}
 int take(int16_t* out,int max){return synth_take(&synth,out,max);}

 // Resource 0xF3: key/alert tone and its volume sub-block.
 void setTone(uint64_t now,bool on,uint16_t amp,uint32_t f1,uint32_t f2){
  synth_set_tone(&synth,now,mcuHz,on,amp,f1,f2);
 }
 void setVolume(uint8_t level,uint8_t fine);

 // Resource 0xE8: a DevSound request frame from the phone.
 void devSound(uint64_t now,const Bytes& frame,const ReadSample& readSample,const SendFrame& send);
 // Once a request's worth of stream is left to play, ask ENOS for more.
 void serviceStream(uint64_t now,const SendFrame& send);

private:
 void reply(uint8_t transaction,uint8_t id,const SendFrame& send) const;
 void requestSamples(const SendFrame& send);
};
}
