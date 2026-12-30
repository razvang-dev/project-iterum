#include "mdi.hpp"
#include <iostream>
#include <iomanip>
namespace iterum {
uint16_t MDI::get(unsigned offset)const{return uint16_t(memory.at(offset)|(unsigned(memory.at(offset+1))<<8));}
void MDI::put(unsigned offset,uint16_t value){memory.at(offset)=uint8_t(value);memory.at(offset+1)=uint8_t(value>>8);}
void MDI::release(uint64_t tick){running=true;helloPending=true;helloAt=tick+520000;dirty=true;cell.powerOn(tick);if(packetCell){packet.gprs.ip_ctx=this;packet.gprs.ip=[](void* ctx,const u8* p,u32 n){auto* m=static_cast<MDI*>(ctx);if(n<=1500&&m->packetOutput.size()<32)m->packetOutput.emplace_back(p,p+n);else ++m->packetDropped;};ng_cell_start(&packet,tick,104000000);}}
bool MDI::enqueue(const Bytes& frame,uint16_t& pending){
 if(frame.size()<6)return false;
 unsigned length=(unsigned(frame[4])<<8)|frame[5];
 if(frame.size()!=6+length)return false;
 unsigned w=get(rxWrite),r=get(rxRead),count=(frame.size()+1)/2;
 if(w>=words||r>=words||count>(r+words-w-1)%words)return false;
 for(unsigned i=0;i<count;i++){
  unsigned j=i*2;put(rx+2*w,uint16_t((frame[j]<<8)|(j+1<frame.size()?frame[j+1]:0)));w=(w+1)%words;
 }
 put(rxWrite,w);pending|=0x400;++sent;return true;
}
void MDI::advance(uint64_t tick,uint16_t enabled,uint16_t& pending){
 if(!running)return;
 if(helloPending&&tick>=helloAt&&(enabled&0x400)){
  if(enqueue({0,0,0x7c,0xd0,0,2,4,0},pending)){helloPending=false;std::cerr<<"MDI: functional DSP peer registered\n";}
 }
 // Radio messages: resource F0, addressed to ENOS layer 1.
 auto radio=[&](uint8_t id,const Bytes& p){
  size_t n=4+p.size();if(traceRadio){std::cerr<<tick<<" RADIO DSP->MCU: "<<std::hex<<unsigned(id);for(size_t i=0;i<p.size()&&i<16;i++)std::cerr<<" "<<unsigned(p[i]);std::cerr<<std::dec<<"\n";}
  Bytes f={0x12,0,0x7c,0xf0,uint8_t(n>>8),uint8_t(n),3,1,0,id};f.insert(f.end(),p.begin(),p.end());return enqueue(f,pending);
 };
 struct Context {MDI* self;uint16_t* pending;};Context ctx{this,&pending};
 auto packetSend=[](void* c,u8 obj,u8 id,const u8* p,u32 count){
  auto* x=static_cast<Context*>(c);if(count>NG_CELL_SEND_MAX)return;unsigned n=count+4;
  Bytes f={0x12,0,0x7c,0xf0,uint8_t(n>>8),uint8_t(n),obj,1,0,id};
  if(count)f.insert(f.end(),p,p+count);
  x->self->enqueue(f,*x->pending);
 };
 if(enabled&0x400){if(packetCell)ng_cell_run(&packet,tick,104000000,packetSend,&ctx);else if(cell.powered&&(!cell.active()||tick>=cell.due()))cell.run(tick,radio);}
 // Carry the audio timeline forward and keep the DevSound stream fed.
 auto send=[&](const Bytes& f){enqueue(f,pending);};
 sound.run(tick);
 sound.serviceStream(tick,send);
 if(!dirty)return;
 unsigned w=get(txWrite),r=get(txRead);
 if(w>=words||r>=words){dirty=false;return;}
 while(r!=w){
  unsigned avail=(w+words-r)%words;
  if(avail<3)break;
  unsigned len=get(tx+2*((r+2)%words)),count=3+(len+1)/2;
  if(count>avail||count>=words)break;
  Bytes msg;msg.reserve(count*2);
  for(unsigned i=0;i<count;i++){uint16_t v=get(tx+2*((r+i)%words));msg.push_back(uint8_t(v>>8));msg.push_back(uint8_t(v));}
  msg.resize(6+len);
  if(msg[3]!=0xf0||traceRadio){ // radio traffic is constant once camped
   if(msg[3]==0xf0)std::cerr<<tick<<" ";
  std::cerr<<"MDI MCU->DSP:";
  for(auto v:msg)std::cerr<<" "<<std::hex<<std::setw(2)<<std::setfill('0')<<unsigned(v);
  std::cerr<<std::dec<<"\n";
  }
  bool handled=false;
  // Link supervision transaction, not a blanket success response.
  if(len==4&&msg[3]==0xda&&msg[7]==0){
   Bytes reply=msg;std::swap(reply[1],reply[2]);reply[7]=1;
   if(!enqueue(reply,pending))break;
   handled=true;
  }
  if(len>=4&&msg[3]==0xf0){if(packetCell)ng_cell_command(&packet,tick,104000000,msg[9],msg.data()+10,len-4,packetSend,&ctx);else cell.command(msg[9],msg.data()+10,len-4,tick,radio);handled=true;}
  if(packetCell&&len>=4&&msg[3]==0xfd){ng_cell_data(&packet,tick,104000000,msg[9],msg.data()+10,len-4,packetSend,&ctx);handled=true;}
  // Key/alert tone (resource 0xF3, message 0x29): sub-block 0 sets the tone,
  // sub-block 1 its volume.
  if(msg.size()>=18&&msg[3]==0xf3&&msg[7]==0x29&&msg[8]==0&&msg[9]==0){
   uint32_t f1=uint32_t(msg[14]<<8|msg[15]),f2=uint32_t(msg[16]<<8|msg[17]);
   sound.setTone(tick,msg[11]&1,uint16_t(msg[12]<<8|msg[13]),f1,f2);handled=true;
  }
  if(msg.size()>=14&&msg[3]==0xf3&&msg[7]==0x29&&msg[8]==0&&msg[9]==1){sound.setVolume(msg[12],msg[13]);handled=true;}
  // DevSound PCM stream (resource 0xE8): open/start/data/stop/close.
  if(msg[3]==0xe8){sound.devSound(tick,msg,readSample,send);handled=true;}
  if(!handled)++unhandled;
  r=(r+count)%words;put(txRead,r);++received;pending|=0x200;
 }
 dirty=false;
}
}
