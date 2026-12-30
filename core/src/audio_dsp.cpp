#include "audio_dsp.hpp"
#include "dsp_log.h"
#include <algorithm>
#include <iostream>
#include <iomanip>
#include <cstdlib>
namespace iterum {
namespace {
// ---- functional-peer stub (used when no DSP firmware is loaded) ----
constexpr uint8_t media=0x20,device=0x10,acknowledge=0x7f,control=0xd0,program=0x82;
constexpr uint8_t answerOffset=0x60,selfTest=0x2b;
constexpr size_t longest=520;
void seal(Bytes& f){
 if(f.size()&1)f.push_back(0);
 uint8_t sum[2]={0,0};for(size_t i=0;i<f.size();i++)sum[i&1]^=f[i];
 f.push_back(sum[0]);f.push_back(sum[1]);
}
void show(const char* way,const Bytes& f){
 std::cerr<<way<<std::hex<<std::setfill('0');
 for(size_t i=0;i<f.size()&&i<40;i++)std::cerr<<" "<<std::setw(2)<<unsigned(f[i]);
 std::cerr<<std::dec<<"\n";
}
}
bool AudioDSP::loadFirmware(const uint8_t* data,size_t size){
 char err[256]={0};AudioDspCoreInfo info;
 if(!audio_dsp_check(data,size,&info,err,sizeof err)){std::cerr<<"ADSP: image rejected: "<<err<<"\n";return false;}
 firmware.assign(data,data+size);
 if(!audio_dsp_load(&core,firmware.data(),firmware.size())){std::cerr<<"ADSP: out of memory loading image\n";return false;}
 if(std::getenv("ITERUM_TRACE_ADSP"))dsp_log_set_level(DSP_LOG_DEBUG);
 core.card_ctx=this;
 core.card_command=[](void* self,unsigned index,u32 arg,u8* out,u64 now){auto* c=static_cast<AudioDSP*>(self)->card;return c?c->otherHostCommand(index,arg,out,now):0;};
 core.card_data=[](void* self,u8* out,int n){auto* c=static_cast<AudioDSP*>(self)->card;return c?c->otherHostRead(out,n):0;};
 real=true;std::cerr<<"ADSP: firmware loaded ("<<info.version<<")\n";
 return true;
}
int AudioDSP::audio(int16_t* out,int max){return booted?audio_dsp_audio(&core,out,max):0;}

uint64_t AudioDSP::next() const{
 uint64_t t=~0ull;for(auto at:{lineAt,sentAt})if(at)t=std::min(t,at);
 if(real){if(running&&booted&&!dspStopped)t=std::min(t,mcuAt+sliceTicks);}
 else if(readyAt)t=std::min(t,readyAt);
 return t;
}
void AudioDSP::power(bool on,uint64_t now){
 if(!fitted||on==running)return;
 running=on;line.clear();lineAt=0;incoming.clear();syncBytes=0;toDsp.clear();
 if(real){
  if(on){
   char err[256]={0};
   if(audio_dsp_boot(&core,err,sizeof err)){
    booted=true;dspStopped=false;audio_dsp_link_clock(&core,AUDIO_DSP_LINK_CLKX_HZ);
    mcuAt=now;frac=0;std::cerr<<"ADSP: started (real DSP)\n";
   }else{std::cerr<<"ADSP: boot failed, falling back to peer: "<<err<<"\n";real=false;}
  }else{booted=false;std::cerr<<"ADSP: held\n";}
 }
 if(!real){readyAt=on?now+bootTicks:0;std::cerr<<(on?"ADSP: released (functional peer)\n":"ADSP: stopped\n");}
}
uint16_t AudioDSP::take(){
 if(fifoRead==fifoWrite)return 0;
 auto b=fifo[fifoRead];fifoRead=(fifoRead+1)&15;return uint16_t(b<<8);
}
void AudioDSP::send(Bytes f,uint64_t now){
 seal(f);show("ADSP->MCU:",f);++framesOut;
 line.insert(line.end(),f.begin(),f.end());if(!lineAt)lineAt=now+byteTicks;
}
void AudioDSP::frame(const Bytes& f,uint64_t now){
 uint8_t sum[2]={0,0};for(size_t i=0;i<f.size();i++)sum[i&1]^=f[i];
 if(sum[0]||sum[1]){++badFrames;return;}
 ++framesIn;show("MCU->ADSP:",f);
 size_t length=size_t(f[4])<<8|f[5];
 if(f[3]==acknowledge||length<2)return;
 uint8_t fragments=f[4+length],order=f[5+length];
 if(!(order&0x80))send({f[0],f[2],f[1],acknowledge,0,2,f[3],uint8_t(order&7)},now);
 // One complete request to the DSP program. The answer keeps the body,
 // exchanges the two objects and moves the message id up by 60h.
 if(f[3]!=program||length<6||!(order&0x40)||fragments!=1||f[9]>=answerOffset)return;
 ++requests;
 Bytes reply(f.begin(),f.begin()+6+length);
 std::swap(reply[1],reply[2]);std::swap(reply[6],reply[7]);reply[9]=uint8_t(reply[9]+answerOffset);
 if(f[9]==selfTest&&length>=10)reply[14]=reply[15]=0; // result field: passed
 reply[5+length]=uint8_t(0x40|(sequence++&7));
 send(std::move(reply),now);
}
// Real DSP: shuttle the queued bytes in, run the DSP for the elapsed MCU time
// (converted to DSP cycles), and bring its link bytes out onto the line.
void AudioDSP::follow(uint64_t now){
 if(!booted||dspStopped)return;
 uint32_t dspHz=dsp_chip_cpu_hz(core.io);
 for(auto& e:toDsp){
  uint64_t ahead=(dspHz&&e.first>mcuAt)?(e.first-mcuAt)*dspHz/mcuHz:0;
  audio_dsp_link_send(&core,e.second,core.cpu.cycles+ahead);
 }
 toDsp.clear();
 if(now>mcuAt&&dspHz){
  uint64_t num=(now-mcuAt)*dspHz+frac;
  uint64_t budget=num/mcuHz;frac=num%mcuHz;mcuAt=now;
  core.card_now=now;
  DspCpuStop s=audio_dsp_run(&core,budget);
  if(s!=DSP_CPU_STOP_BUDGET){dspStopped=true;std::cerr<<"ADSP: stopped: "<<core.cpu.why<<"\n";dsp_cpu_log_jumps(&core.cpu);}
  uint8_t b;while(audio_dsp_link_take(&core,&b)){line.push_back(b);if(!lineAt)lineAt=now+byteTicks;++framesOut;}
 }else mcuAt=now;
}
void AudioDSP::put(uint8_t b,uint64_t now){
 if(!running)return;
 if(real){toDsp.emplace_back(now,b);++framesIn;return;}
 if(syncBytes<2){syncBytes=b==0x55?syncBytes+1:0;return;}
 if(incoming.empty()&&b==0x55)return;
 incoming.push_back(b);
 if(incoming.size()<6)return;
 size_t length=size_t(incoming[4])<<8|incoming[5],whole=6+length+(length&1)+2;
 if(whole>longest){++badFrames;incoming.clear();syncBytes=0;return;}
 if(incoming.size()<whole)return;
 Bytes f=std::move(incoming);incoming.clear();syncBytes=0;frame(f,now);
}
void AudioDSP::advance(uint64_t now,uint16_t& pending){
 if(sentAt&&now>=sentAt){sentAt=0;pending|=transmitEvent;}
 if(real)follow(now);
 else if(readyAt&&now>=readyAt){readyAt=0;send({media,0,device,control,0,3,4,1,uint8_t(0x40|(sequence++&7))},now);}
 while(lineAt&&now>=lineAt){
  if(((fifoWrite+1)&15)==fifoRead){lineAt=now+byteTicks;break;} // receiver full: sender holds
  fifo[fifoWrite]=line.front();line.pop_front();fifoWrite=(fifoWrite+1)&15;pending|=receiveEvent;
  lineAt=line.empty()?0:lineAt+byteTicks;
 }
}
}
