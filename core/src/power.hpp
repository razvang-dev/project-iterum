#pragma once
#include <stdexcept>
#include <string>
#include <cstdint>
extern "C" {
#include "companion/battery.h"
}
namespace iterum {
// The current sensor (CBUS 0x80 to 0x9f). While bit 2 of 0x85 is set it measures
// over and over: length + 1 steps of 50 ms, the length in the low byte of 0x8d,
// each adding twice the sample less the reference to a sum from 0x7fff. The sum
// goes to 0x8e, its length to the high byte of 0x8d, and bit 6 of 0x81 asks for
// interrupt source 46 unless 0x82 masks it; writing a one clears it.
// Found and measured by the ngage-emu project, see THIRD-PARTY-NOTICES.md.
struct CurrentSensor {
 static constexpr uint64_t stepTicks=5200000;
 uint64_t due=~0ull;unsigned steps=0;int sum=0x7fff;
 template<class R> void reset(R& r,uint64_t t){r[0x85]=4;r[0x8d]=0x1300;r[0x8e]=0x8b64;start(t);}
 void start(uint64_t t){due=t+stepTicks;steps=0;sum=0x7fff;}
 template<class R> static bool asks(const R& r){return r[0x81]&~r[0x82]&0x40;}
 template<class R> void advance(R& r,uint64_t t,const NgSense& sense){
  while(t>=due){
   due+=stepTicks;sum+=2*int(sense.zocus_sample)-int(sense.zocus_ref);const unsigned length=r[0x8d]&255;
   if(++steps>length){r[0x8e]=uint32_t(sum<0?0:sum>0xffff?0xffff:sum);r[0x8d]=(steps-1)<<8|length;r[0x81]|=0x40;steps=0;sum=0x7fff;}
  }
 }
 template<class R> void written(R& r,unsigned a,uint32_t was,uint64_t t){
  if(a==0x81)r[a]=was&~r[a];
  else if(a==0x8d)r[a]=(was&0xff00)|(r[a]&255);
  else if(a==0x85){if(!(r[a]&4))due=~0ull;else if(!(was&4))start(t);}
 }
};
struct PowerSensors {
 CurrentSensor current;
 NgBattery model{};NgSense sense{};bool timed=false,chargerSeen=false,vbat=true,vbatNext=true;
 uint64_t adcReady=0,stepAt=0,pulseStart=0,pulseNumber=0,idleTicks=0;
 PowerSensors(){ng_battery_init(&model,0);ng_asic_sense_defaults(&sense,0);}
 void setQD(){ng_battery_init(&model,1);ng_asic_sense_defaults(&sense,1);} // its own readings and a BL-6C
 void configure(const std::string& config,uint64_t tick){
  char error[160]={};if(!ng_battery_set(&model,&sense,config.c_str(),error,sizeof(error)))throw std::invalid_argument(error);
  model.ticks=rtcTicks(tick);model.cycles=tick;model.idle=idleTicks;stepAt=tick;
 }
 uint64_t next() const {return model.on||sense.charger!=int(chargerSeen)?stepAt:~0ull;}
 static uint64_t rtcTicks(uint64_t t){return t/104000000*32768+(t%104000000)*32768/104000000;}
 void advance(uint64_t t,uint32_t ctrl,uint32_t pulse,uint32_t& flags){
  // Also when the simulation ends with a charger in: the phone sees it go.
  if(sense.charger!=int(chargerSeen)){chargerSeen=sense.charger;if(t)flags|=0x10;}
  if(!model.on)return;
  bool slow=(ctrl&11)==9;uint64_t phase=t-pulseStart;
  if(slow){uint64_t n=phase/104000000;if(n!=pulseNumber){pulseNumber=n;flags|=0x20;}}
  // Battery model receives the duty cycle directly; interrupts still follow
  // the slow-charge period. Guest writes control the switch, not the host.
  sense.charge_switch=slow?int(pulse&255):((ctrl&8)&&!(ctrl&2)?256-int(pulse&255):0);
  ng_battery_advance(&model,&sense,rtcTicks(t),t,idleTicks);
  stepAt=t+1040000; // 10 ms sampling while active
 }
 void select(uint64_t tick,bool next=true){adcReady=tick+3328;vbat=vbatNext;vbatNext=next;}
 // Conversions take their time only together with the bus (ITERUM_CBUS_TIMING):
 // over an immediate bus the phone would fetch a result before it is there.
 uint32_t adc(unsigned field,uint64_t tick){
  if(timed&&tick<adcReady)return 0;
  uint32_t v=(field&1)&&field/2<NG_ADC_CHANNELS?(timed&&field/2==NG_ADC_VBAT&&!vbat?13u:sense.adc[field/2]):0;
  return v|(timed?0x2000u:0u);
 }
};
}
