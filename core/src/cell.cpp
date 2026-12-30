#include "cell.hpp"
#include "network.hpp"
#include <algorithm>
#include <iostream>
namespace iterum {
namespace {
constexpr size_t air=23;
Bytes padded(Bytes b){b.resize(air,0x2b);return b;}
void area(Bytes& b){auto l=NetworkProfile::current().cell.lai();b.insert(b.end(),l.begin(),l.end());}
// System information (3GPP 44.018 9.1.31 to 9.1.36) for a lone cell, ARFCN 0.
Bytes broadcast(unsigned turn){
 Bytes b;
 switch(turn){
 case 0:b={0x55,6,0x19,0x84};b.resize(23,0);b[22]=0x2b;return b;            // SI1: cell channels
 case 1:b={0x59,6,0x1a};b.resize(23,0);b[19]=0xff;return b;                  // SI2: no neighbours
 case 3:case 7:b={0x31,6,0x1c};area(b);b.insert(b.end(),{0,0,0,0,0});return padded(b); // SI4
 default:b={0x49,6,0x1b,0,1};area(b);b.insert(b.end(),{0x48,2,0,0,0,0,0,0,0});return padded(b); // SI3
 }
}
void number(Bytes& b,uint32_t n){b.insert(b.end(),{uint8_t(n>>16),uint8_t(n>>8),uint8_t(n)});}
}
void TestCell::queue(uint8_t address,uint8_t control,const Bytes& information){
 if(downlink.size()>=8||information.size()>air-3){++dropped;return;}
 Bytes f={address,control,uint8_t(information.size()<<2|1)};
 f.insert(f.end(),information.begin(),information.end());downlink.push_back(padded(std::move(f)));
}
void TestCell::inform(const Bytes& m){queue(3,uint8_t(receiveState<<5|sendState<<1),m);sendState=(sendState+1)&7;}
void TestCell::layer3(const uint8_t* m,size_t n){
 if(n<2||(m[0]&15)!=5||(m[1]&0x3f)!=8||registered)return;
 Bytes accept={5,2};area(accept);registered=true;++registrations;inform(accept);
 std::cerr<<"CELL: "<<NetworkProfile::current().cell.digits()<<" accepts the location update\n";
}
void TestCell::acknowledged(uint8_t upTo){if(registered&&!releasing&&upTo==sendState){releasing=true;inform({6,0x0d,0});}}
// LAPDm, the network's side, SAPI 0 only (3GPP 44.006).
void TestCell::uplink(const uint8_t* f){
 if(f[0]&0x1c)return;
 uint8_t c=f[1];size_t n=std::min<size_t>(f[2]>>2,air-3);
 if((c&0xef)==0x2f){ // SABM: the acknowledgement repeats its contents
  sendState=receiveState=0;queue(1,uint8_t(0x63|(c&16)),Bytes(f+3,f+3+n));layer3(f+3,n);
 }else if(!(c&1)){
  acknowledged(c>>5);
  if(((c>>1)&7)!=receiveState)return;
  receiveState=(receiveState+1)&7;auto before=downlink.size();layer3(f+3,n);
  if(downlink.size()==before)queue(1,uint8_t(receiveState<<5|1));
 }else if((c&3)==1)acknowledged(c>>5);
 else if((c&0xef)==0x43)queue(1,uint8_t(0x63|(c&16)));
}
void TestCell::block(uint8_t kind,uint32_t n,const Bytes& contents,const Send& send){
 Bytes p={kind,colour,0};number(p,n);p.insert(p.end(),{uint8_t(carrier>>8),uint8_t(carrier),0,0});p.insert(p.end(),contents.begin(),contents.end());
 ++sent;if(!send(0x80,p))++dropped;
}
void TestCell::frameEnds(uint32_t n,const Send& send){
 unsigned slot=n%51;
 if(burst){ // the access burst went out: tell the phone which one
  Bytes p={reference};number(p,n);burst=false;burstFrame=n;assign=true;++sent;send(0x84,p);
 }
 if(scanDone&&frame>=scanDone){
  // Band scan result. ENOS (0x515E3D8C, NEM-4 v4.03) reads 40 entries from byte
  // 2: carrier, a byte it ignores, signed dBm; it stops below -104.
  Bytes p(162);for(size_t i=0;i<40;i++)p[2+4*i+3]=0x80;
  if(scanBands&band()){p[2]=uint8_t(carrier>>8);p[3]=uint8_t(carrier);p[5]=uint8_t(level);}
  scanDone=0;++sent;send(0x8b,p);
 }
 if(searching&&slot%10==1&&slot<50){ // synchronization burst
  auto sch=synchronization(n);
  Bytes p={0x40,0,uint8_t(wanted!=carrier?1:0)};number(p,n);
  p.insert(p.end(),{uint8_t(wanted>>8),uint8_t(wanted),0,0,sch[0],sch[1],sch[2],sch[3]});
  searching=false;++sent;send(0x80,p);
 }
 if(!camped)return;
 if(dedicated){
  if(slot==3){
   Bytes f=padded({1,3,1});if(!downlink.empty()){f=downlink.front();downlink.pop_front();}
   block(0x80,n-3,f,send);
  }else if(slot==12){++sent;send(0x86,{0x80});}
  return;
 }
 if(slot==5){block(0x50,n-3,broadcast(n/51%8),send);return;}
 if(slot==20){Bytes p(8);p[2]=p[3]=uint8_t(level);++sent;send(0xa0,p);return;}
 if(slot<9||(slot%10!=9&&slot%10!=5))return;
 if(!assign){block(0x60,n-3,padded({0x15,6,0x21,0,1,0xf0}),send);return;} // nobody is paged
 block(0x60,n-3,assignment(),send);
}
// SDCCH/8 subchannel 0 on timeslot 1, answering the last access burst.
Bytes TestCell::assignment(){
 assign=false;
 return padded({0x2d,6,0x3f,0,0x41,uint8_t((colour&7)<<5|carrier>>8),uint8_t(carrier),reference,
  uint8_t(burstFrame/1326%32<<3|burstFrame%51>>3),uint8_t((burstFrame%51&7)<<5|burstFrame%26),0,0});
}
// What a synchronization burst says: colour code, T1, T2 and T3'.
std::array<uint8_t,4> TestCell::synchronization(uint32_t n){
 uint32_t t1=n/1326,t2=n%26,t3=n%51/10;
 return {uint8_t(colour<<2|((t1>>9)&3)),uint8_t(t1>>1),uint8_t((t1&1)<<7|t2<<2|t3>>1),uint8_t(t3&1)};
}
bool TestCell::airBlock(uint32_t n,unsigned timeslot,Bytes& b){
 unsigned t=n%51;
 if(timeslot==0){
  if(t==2){b=broadcast(n/51%8);return true;}
  if(t<6||t>=50||(t%10!=2&&t%10!=6))return false;
  b=assign?assignment():padded({0x15,6,0x21,0,1,0xf0});return true;
 }
 if(timeslot!=1)return false;
 if(t==0){ // SDCCH/8 subchannel 0
  if(downlink.empty())b=padded({1,3,1});else{b=downlink.front();downlink.pop_front();}
  return true;
 }
 if(n%102!=32)return false;
 // Its slow associated channel (3GPP 44.018 9.1.37, 9.1.40): the ordered power
 // level and timing advance, then system information 5 or 6 in turn.
 b={5,0,3,3};
 if(n/102&1){b.insert(b.end(),{11<<2|1,6,0x1e,0,1});area(b);b.insert(b.end(),{0x2f,0xff});}
 else{b.insert(b.end(),{18<<2|1,6,0x1d});b.resize(b.size()+16);}
 b=padded(std::move(b));return true;
}
void TestCell::airAccess(uint32_t n,uint8_t value){
 reference=value;burstFrame=n;assign=true;downlink.clear();registered=releasing=false;
}
void TestCell::run(uint64_t now,const Send& send){
 if(!powered||now<origin)return;
 if(!active()){frame=std::max(frame,(now-origin)/frameTicks);return;}
 while(due()<=now){frameEnds(uint32_t(frame%hyperframe),send);++frame;}
}
void TestCell::command(uint8_t id,const uint8_t* p,size_t n,uint64_t now,const Send& send){
 if(!powered)return;
 run(now,send);
 switch(id){
 case 0x56: // synchronize to a carrier
  if(!announced){announced=true;++sent;send(0x86,{0x80});}
  if(n>=4){wanted=uint16_t(p[2]<<8|p[3]);searching=true;camped=false;}
  break;
 case 0x02: // serving cell set-up, confirmed by its toggle bit
  if(n<13)break;
  if(p[8]==0x80&&!dedicated){downlink.clear();registered=releasing=false;}
  camped=true;dedicated=p[8]==0x80;++sent;send(0x89,{uint8_t(p[12]>>6&1)});break;
 // Scan bands: bits 0 to 3 are 900, 1800, 1900 and 850 MHz. RH-47 uses 0x55,
 // with a second byte (6) of unknown meaning, and accepts the same answer.
 case 0x55:case 0x57:
  if(n){scanBands=p[0];scanDone=frame+scanFrames;camped=dedicated=searching=false;}break;
 case 0x1b:if(n>=4+air&&dedicated&&p[1]==0x80)uplink(p+4);break;
 // 1F carries the timing advance and transmit power levels: no use here.
 case 0x0c:if(n>=3){reference=p[2];burst=true;}break; // access burst: ENOS drew its value itself
 default:break;
 }
}
}
