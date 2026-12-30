// Ported from ngage-emu, Copyright 2026 Michael Fitzmayer, MIT licence: see
// THIRD-PARTY-NOTICES.md. Reworked for ITERUM's own IT CELL (cell.hpp).
#include "radio_path.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <iostream>
namespace iterum {
namespace {
constexpr uint64_t airHz=13000000;            // the air's clock, 48 a bit
constexpr uint64_t slotTicks=GSM_SLOT*12u;
constexpr uint64_t startTicks=777777;         // the DSP wakes somewhere in a multiframe
// Amplitude of a sample for 0 dBm at 0 dB gain, from the level the DSP's own
// program makes of it.
constexpr double fullScale=1.16;
constexpr double turn=2.0*3.14159265358979323846/65536.0;
}
// Radio chip register 8 is the synthesiser's divider (seven bits counting to 64
// below it); register 13 bit 15 selects the 1800 MHz receiver.
uint32_t RadioPath::tunedKHz(const RadioFront& f){
 uint32_t n=uint32_t(f.reg[8]>>7)*64u+(f.reg[8]&127u);
 return n*(f.reg[13]&0x8000u?200u:100u);
}
// Register 13 bits 8-11: steps of 6 dB from 6 on; bit 7 takes 30 dB away.
int RadioPath::gain(const RadioFront& f){
 unsigned r=f.reg[13];return 66+6*(int(r>>8&15u)-6)+(r&0x80u?0:30);
}
void RadioPath::start(TestCell& c,uint32_t dspHz){*this=RadioPath();cell=&c;hz=dspHz;}
uint64_t RadioPath::airTime(uint64_t c) const{return startTicks+c/hz*airHz+c%hz*airHz/hz;}
// One burst a timeslot, all the time: slot 0 is the 51-frame multiframe with
// its frequency and synchronisation bursts, dummies where nothing is sent.
void RadioPath::burst(u8* bits,uint64_t s){
 uint64_t frame=s/8;unsigned tn=unsigned(s%8);uint32_t fn=uint32_t(frame%TestCell::hyperframe),t51=fn%51;
 if(tn==0&&t51<50&&t51%10==0){gsm_frequency_burst(bits);return;}
 if(tn==0&&t51<50&&t51%10==1){auto sch=TestCell::synchronization(fn);gsm_sync_burst(bits,sch.data());return;}
 auto& b=down[tn];Bytes block;
 if(cell->airBlock(fn,tn,block)){gsm_block_bursts(b.burst,block.data(),TestCell::colour&7u);b.frame=frame;}
 if(b.frame<=frame&&frame-b.frame<4)std::memcpy(bits,b.burst[frame-b.frame],GSM_BURST);
 else gsm_dummy_burst(bits);
}
void RadioPath::receive(void* self,const RadioFront* front,u64 cycle,s16* iq,int pairs){
 auto& p=*static_cast<RadioPath*>(self);
 if(tunedKHz(*front)!=p.cell->downlinkKHz())return;
 const double amplitude=std::min(32000.0,fullScale*std::pow(10.0,(TestCell::level+gain(*front))/20.0));
 uint64_t t=p.airTime(cycle);
 for(int i=0;i<pairs;i++,t+=24){
  uint64_t s=t/slotTicks;
  if(s!=p.slot){u8 bits[GSM_BURST];p.burst(bits,s);gsm_modulate(p.phase.data(),bits);p.slot=s;}
  double a=p.phase[t%slotTicks/12]*turn;
  iq[2*i]=s16(std::floor(amplitude*std::cos(a)+0.5));
  iq[2*i+1]=s16(std::floor(amplitude*std::sin(a)+0.5));
 }
}
// A burst from the phone is over. The uplink's timeslots run three behind.
void RadioPath::heard(){
 u8 bits[1024/4];u32 first=0,n=gsm_demodulate(bits,&first,sent.data(),sentCount);
 int at=gsm_find_normal(bits,n,TestCell::colour&7u);
 const bool access=at<0;
 if(access){at=gsm_find_access(bits,n)-49;if(at<-8)return;}
 int64_t begin=int64_t(sentAt)+(4*int64_t(at)+int64_t(first))*12+int64_t(slotTicks/2);
 if(begin<int64_t(3*slotTicks))return;
 uint64_t s=uint64_t(begin)/slotTicks-3,frame=s/8;unsigned tn=unsigned(s%8);uint32_t fn=uint32_t(frame%TestCell::hyperframe);
 if(access){
  u8 value=0;if(gsm_access_decode(&value,bits+at+49,TestCell::colour)&&tn==0){++accessesHeard;if(trace)std::cerr<<"RADIO AIR access burst frame "<<fn<<" value "<<unsigned(value)<<"\n";cell->airAccess(fn,value);}
  return;
 }
 int k=cell->airUplinkBurst(fn,tn);
 if(k<0||at+int(GSM_BURST)>int(sizeof bits))return;
 if(!k||frame-upFrame!=uint64_t(k))upCount=0;
 if(k!=upCount)return;
 std::memcpy(up[k],bits+at,GSM_BURST);if(!k)upFrame=frame;
 if(++upCount<4)return;
 u8 block[GSM_BLOCK];if(gsm_block_decode(block,up)){++blocksHeard;if(trace){std::cerr<<"RADIO AIR uplink frame "<<fn<<std::hex;for(auto v:block)std::cerr<<" "<<unsigned(v);std::cerr<<std::dec<<"\n";}cell->airUplink(block);}else ++badBlocks;
}
void RadioPath::transmit(void* self,const RadioFront*,u64 cycle,const u16* iq,int n){
 auto& p=*static_cast<RadioPath*>(self);
 if(!n){if(p.sentCount){p.heard();p.sentCount=0;}return;}
 if(!p.sentCount)p.sentAt=p.airTime(cycle);
 for(int i=0;i<n&&p.sentCount<p.sent.size();i++)p.sent[p.sentCount++]=iq[i];
}
}
