#include "sim.hpp"
#include "network.hpp"
#include <algorithm>
#include <iostream>
#include <iomanip>
#include <cstdlib>
namespace iterum {
void VirtualSIM::traceApdu(uint8_t ins,uint8_t p1,uint8_t p2,const Bytes& reply) const {
 if(!std::getenv("ITERUM_TRACE_SIM"))return;
 uint16_t status=reply.size()>=2?uint16_t((reply[reply.size()-2]<<8)|reply[reply.size()-1]):0;
 std::cerr<<"SIM APDU ins="<<std::hex<<std::setw(2)<<std::setfill('0')<<unsigned(ins)
  <<" p1="<<std::setw(2)<<unsigned(p1)<<" p2="<<std::setw(2)<<unsigned(p2)
  <<" sel="<<std::setw(4)<<selected<<" dir="<<std::setw(4)<<dir
  <<" sw="<<std::setw(4)<<status<<std::dec<<std::setfill(' ')<<"\n";
}
namespace {
constexpr uint16_t mf=0x3f00,gsm=0x7f20,tel=0x7f10;
Bytes sw(uint16_t status){return {uint8_t(status>>8),uint8_t(status)};}
Bytes send(uint8_t ins,const Bytes& src,size_t off,size_t count){
 Bytes b={ins};b.insert(b.end(),src.begin()+off,src.begin()+off+count);b.push_back(0x90);b.push_back(0);return b;
}
}
VirtualSIM::VirtualSIM(){
 auto folder=[&](uint16_t id,uint16_t p,uint8_t type){files.emplace(id,File{p,type,0,0,{}});};
 auto ef=[&](uint16_t id,uint16_t p,unsigned size,uint8_t r=0,uint8_t type=0){files.emplace(id,File{p,4,type,r,Bytes(size,255)});};
 folder(mf,0,1);folder(gsm,mf,2);folder(tel,mf,2);
 ef(0x2fe2,mf,10);ef(0x6f3a,tel,280,28,1);ef(0x6f3c,tel,880,176,1);ef(0x6f40,tel,28,28,1);ef(0x6f42,tel,40,40,1);
 ef(0x6f43,tel,2);ef(0x6f44,tel,140,28,3);ef(0x6f4a,tel,65,13,1);
 ef(0x6f05,gsm,4);ef(0x6f07,gsm,9);ef(0x6f20,gsm,9);ef(0x6f30,gsm,24);ef(0x6f31,gsm,1);ef(0x6f38,gsm,4);
 ef(0x6f46,gsm,17);ef(0x6f74,gsm,16);ef(0x6f78,gsm,2);ef(0x6f7b,gsm,12);ef(0x6f7e,gsm,11);ef(0x6fad,gsm,4);ef(0x6fae,gsm,1);
 files.at(0x2fe2).bytes={0x98,0x10,0x10,0,0,0,0,0,0,0}; // synthetic test ICCID
 auto& imsi=files.at(0x6f07).bytes;const auto& net=NetworkProfile::current();auto d=net.imsi();
 imsi[0]=8;imsi[1]=uint8_t(((d[0]-'0')<<4)|9);
 for(size_t j=1;j<d.size();j++){unsigned index=2+(j-1)/2,nibble=d[j]-'0';if(j%2)imsi[index]=uint8_t(0xf0|nibble);else imsi[index]=uint8_t((imsi[index]&15)|(nibble<<4));}
 auto spn=net.serviceProvider();files.at(0x6f46).bytes.assign(spn.begin(),spn.end());
 auto plmn=net.home.plmn();std::copy(plmn.begin(),plmn.end(),files.at(0x6f30).bytes.begin());
 files.at(0x6f20).bytes[8]=7;files.at(0x6f31).bytes[0]=10;
 // Service table. Service 17, the operator name, only when there is one.
 files.at(0x6f38).bytes={0xcf,0,0xc3,3,uint8_t(net.name.empty()?0:3)};
 files.at(0x6f74).bytes.assign(16,0);files.at(0x6f78).bytes={0,1};
 auto& loci=files.at(0x6f7e).bytes;auto lai=net.cell.lai();std::copy(lai.begin(),lai.end(),loci.begin()+4);loci[10]=1;
 files.at(0x6fad).bytes={0,0,0,uint8_t(net.home.mnc.size())};files.at(0x6fae).bytes[0]=2;
 for(unsigned j=0;j<5;j++)files.at(0x6f3c).bytes[j*176]=0;
}
Bytes VirtualSIM::reset(){command.clear();data.clear();response.clear();waiting=record=0;dir=mf;selected=0;return {0x3b,0x02,0x14,0x50};}
Bytes VirtualSIM::directoryResponse(uint16_t id)const{
 Bytes r(22);r[2]=0x10;r[4]=uint8_t(id>>8);r[5]=uint8_t(id);r[6]=files.at(id).type;r[12]=9;r[13]=0xb0;r[16]=4;
 for(const auto& pair:files)if(pair.second.parent==id)++r[pair.second.type==2?14:15];
 r[18]=r[20]=0x83;r[19]=r[21]=0x8a;return r;
}
Bytes VirtualSIM::fileResponse(uint16_t id)const{
 const auto& f=files.at(id);Bytes r(15);r[2]=uint8_t(f.bytes.size()>>8);r[3]=uint8_t(f.bytes.size());r[4]=uint8_t(id>>8);r[5]=uint8_t(id);r[6]=4;
 r[8]=1;r[9]=0x11;r[10]=0x44;r[11]=1;r[12]=2;r[13]=f.structure;r[14]=f.recordSize;return r;
}
Bytes VirtualSIM::hostData(){
 uint8_t ins=command[1],p1=command[2],p2=command[3];unsigned len=data.size();
 switch(ins){
 case 0xa4:{
  if(len!=2)return sw(0x6702);
  uint16_t id=uint16_t((data[0]<<8)|data[1]);auto f=files.find(id);
  if(f==files.end()){if(std::getenv("ITERUM_TRACE_SIM"))std::cerr<<"SIM: SELECT missing file "<<std::hex<<id<<" under dir "<<dir<<std::dec<<"\n";return sw(0x9404);}
  if(f->second.type==4){if(f->second.parent!=dir){if(std::getenv("ITERUM_TRACE_SIM"))std::cerr<<"SIM: SELECT "<<std::hex<<id<<" wrong parent (dir "<<dir<<")"<<std::dec<<"\n";return sw(0x9404);}selected=id;record=0;response=fileResponse(id);}
  else{dir=id;selected=0;record=0;response=directoryResponse(id);}
  return sw(uint16_t(0x9f00|response.size()));
 }
 case 0xd6:case 0xdc:{
  if(!selected)return sw(0x9400);
  // A virtual test card allows guest writes to ordinary data files,
  // never to its immutable test identity or network branding.
  if(selected==0x6f07||selected==0x2fe2||selected==0x6f46||selected==0x6fad)return sw(0x9804);
  auto& f=files.at(selected);unsigned offset=0;
  if(ins==0xd6){if(f.structure)return sw(0x9408);offset=(p1<<8)|p2;}
  else {
   if(!f.recordSize)return sw(0x9408);
   if(len!=f.recordSize)return sw(0x6700|f.recordSize);
   unsigned rec=p2==4?(p1?p1:record):p2==2?record+1:p2==3?(record?record-1:f.bytes.size()/f.recordSize):0;
   if(!rec||rec>f.bytes.size()/f.recordSize)return sw(0x9402);
   offset=(rec-1)*f.recordSize;record=rec;
  }
  if(offset+len>f.bytes.size())return sw(0x9402);
  std::copy(data.begin(),data.end(),f.bytes.begin()+offset);return sw(0x9000);
 }
 case 0x10: return sw(0x9000); // terminal profile, no toolkit applications
 case 0x20: return sw(0x9808); // CHV1 disabled
 default:++unsupported;return sw(0x6d00);
 }
}
Bytes VirtualSIM::cardData(){
 uint8_t ins=command[1],p1=command[2],p2=command[3];unsigned len=command[4]?command[4]:256;
 if(ins==0xc0){if(response.empty())return sw(0x6f00);if(len>response.size())return sw(uint16_t(0x6700|response.size()));return send(ins,response,0,len);}
 if(ins==0xf2){auto r=directoryResponse(dir);return send(ins,r,0,std::min<size_t>(len,r.size()));}
 if(ins!=0xb0&&ins!=0xb2){++unsupported;return sw(0x6d00);}
 if(!selected)return sw(0x9400);
 const auto& f=files.at(selected);unsigned offset=0;
 if(ins==0xb0){if(f.structure)return sw(0x9408);offset=(p1<<8)|p2;}
 else{
  if(!f.recordSize)return sw(0x9408);
  if(len!=f.recordSize)return sw(uint16_t(0x6700|f.recordSize));
  unsigned rec=p2==4?(p1?p1:record):p2==2?record+1:p2==3?(record?record-1:f.bytes.size()/f.recordSize):0;
  if(!rec||rec>f.bytes.size()/f.recordSize)return sw(0x9402);
  offset=(rec-1)*f.recordSize;record=rec;
 }
 if(offset+len>f.bytes.size())return sw(0x9402);
 return send(ins,f.bytes,offset,len);
}
Bytes VirtualSIM::exchange(uint8_t b){
 if(waiting){
  data.push_back(b);
  if(--waiting)return {};
  uint8_t ti=command[1],tp1=command[2],tp2=command[3];auto reply=hostData();traceApdu(ti,tp1,tp2,reply);command.clear();data.clear();return reply;
 }
 command.push_back(b);if(command.size()<5)return {};
 ++transactions;
 uint8_t ins=command[1];bool incoming=ins==0xa4||ins==0xd6||ins==0xdc||ins==0x10||ins==0x20||ins==0x88||ins==0x14;
 if(command[0]!=0xa0){command.clear();return sw(0x6e00);}
 if(incoming&&command[4]){waiting=command[4];data.clear();return {ins};}
 auto reply=incoming?hostData():cardData();traceApdu(ins,command[2],command[3],reply);command.clear();data.clear();return reply;
}
void SIMUART::updateIRQ(uint16_t& pending)const{if(status)pending|=irq;else pending&=uint16_t(~irq);}
void SIMUART::schedule(uint64_t now){if(powered&&!nextAt&&(!tx.empty()||!out.empty()))nextAt=now+charTicks;}
void SIMUART::checkRX(uint16_t& pending){if(want&&got>=want){got-=want;want=16;status|=rxReady;updateIRQ(pending);}}
void SIMUART::power(uint32_t value,uint64_t now,uint16_t& pending){
 if((value&0xc0)!=0x40)return;
 bool on=(value&0x43)==0x43;
 if(on==powered)return;
 powered=on;tx.clear();rx.clear();out.clear();got=0;status=0;nextAt=0;updateIRQ(pending);
 if(on){++powerUps;auto atr=card.reset();out.insert(out.end(),atr.begin(),atr.end());schedule(now);std::cerr<<"SIM: virtual card powered, "<<NetworkProfile::current().label()<<"\n";}
}
void SIMUART::advance(uint64_t now,uint16_t& pending){
 while(nextAt&&nextAt<=now){
  auto at=nextAt;nextAt=0;
  if(!tx.empty()){
   auto b=tx.front();tx.pop_front();++txBytes;auto reply=card.exchange(b);
   if(out.size()+reply.size()<=512)out.insert(out.end(),reply.begin(),reply.end());else ++overflows;
   if(tx.size()==1)status|=txMore;
   else if(tx.empty())status|=txMore|txDone;
   updateIRQ(pending);
  }else if(!out.empty()){
   auto b=out.front();out.pop_front();
   if(rx.size()<512){rx.push_back(b);++got;++rxBytes;checkRX(pending);}else ++overflows;
  }
  schedule(at);
 }
}
uint16_t SIMUART::read(unsigned reg,uint64_t now,uint16_t& pending){
 advance(now,pending);
 if(reg==0)return status;
 if(reg==6||reg==14||reg==16)return 0;
 if(reg==12){if(rx.empty())return 0;auto b=rx.front();rx.pop_front();return b;}
 return regs.at(reg/2);
}
void SIMUART::write(unsigned reg,uint16_t v,uint64_t now,uint16_t& pending){
 advance(now,pending);regs.at(reg/2)=v;
 if(reg==0){status&=uint16_t(~v);updateIRQ(pending);}
 else if(reg==8){want=unsigned(v)+1;got=rx.size();checkRX(pending);}
 else if(reg==12&&powered){if(tx.size()<512){tx.push_back(uint8_t(v));schedule(now);}else ++overflows;}
}
}
