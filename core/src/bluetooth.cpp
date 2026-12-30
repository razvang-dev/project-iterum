#include "bluetooth.hpp"
#include <iostream>
#include <algorithm>
extern "C" {
#include "companion/btcpu.h"
#include "companion/btmod.h"
}
namespace iterum {
struct Bluetooth::Firmware {
 NgBtCpu cpu{};NgBtModule module{};bool irq=false;bool jit=false;
 Firmware(){module.hz=104000000;module.irq=[](void* p){static_cast<Firmware*>(p)->irq=true;};module.irq_ctx=this;}
 ~Firmware(){if(jit)arm_set_engine(&cpu.cpu,ARM_ENGINE_INTERPRETER);}
 void raise(uint16_t& pending){if(irq){pending|=Bluetooth::irq;irq=false;}}
};
Bluetooth::Bluetooth()=default;
Bluetooth::~Bluetooth()=default;
bool Bluetooth::enableFirmware(const Bytes& image,bool jit){
 if(image.empty()||image.size()>NG_BTCPU_FLASH_SIZE-NG_BTCPU_APP_BASE)return false;
 auto f=std::make_unique<Firmware>();if(!ng_btcpu_init(&f->cpu,image.data(),uint32_t(image.size())))return false;
 ng_btcpu_format_eeprom(&f->cpu);const u8 address[6]={0x02,0x49,0x54,0x45,0x52,0x01};
 ng_btcpu_set_address(&f->cpu,address);std::copy(address,address+6,f->module.addr);
 if(jit){if(!arm_set_engine(&f->cpu.cpu,ARM_ENGINE_JIT))return false;f->jit=true;}
 ng_bt_attach_firmware(&f->module,&f->cpu);fw=std::move(f);return true;
}
void Bluetooth::reset(){
 if(fw){ng_bt_reset(&fw->module);ng_btcpu_reset(&fw->cpu);fw->irq=false;}
 scan=0;deviceClass={0x04,0x02,0x50};control=status=grant=reason=0;resetAt=wakeAt=inquiryAt=0;input.clear();output.clear();queued.clear();position=0;lengthRead=false;
}
uint64_t Bluetooth::nextEvent() const {return fw?ng_bt_next_event(&fw->module):std::min({resetAt?resetAt:~0ull,wakeAt?wakeAt:~0ull,inquiryAt?inquiryAt:~0ull});}

void Bluetooth::next(uint16_t& pending){
 if(position<output.size())return;
 output.clear();position=0;lengthRead=false;status&=uint16_t(~message);
 if(queued.empty())return;
 output=std::move(queued.front());queued.pop_front();status|=message;pending|=irq;
}
void Bluetooth::enqueue(Bytes data,uint16_t& pending){
 if(data.empty()||data.size()>2048){++dropped;return;}
 if(position<output.size()&&!lengthRead&&position==0&&output.size()+data.size()<=2048){
  output.insert(output.end(),data.begin(),data.end());status|=message;pending|=irq;return;
 }
 if(queued.size()>=16){++dropped;return;}
 queued.push_back(std::move(data));next(pending);
}
void Bluetooth::submit(size_t length,uint64_t tick,uint16_t& pending){
 if(length<5||length>input.size()||input[0]!=1||input[1]!=0||length!=size_t(5+input[4])){++dropped;return;}
 uint16_t op=uint16_t(input[2]|(input[3]<<8));++commands;
 std::cerr<<"LPRF HCI "<<std::hex<<op<<std::dec<<"\n";
 Bytes result;uint8_t code=0;
 switch(op){ // the answers of the module's own firmware, V 4.06, which both phones have
 case 0x1001:result={1,0,0,1,1,0,0x48,2};break;
 case 0x1003:result={0xbf,0x28,0x21,0,0,0,0,0};break;
 case 0x1005:result={0,2,0,4,0,0,0};break;
 case 0x1009:result={1,0,0,0,0,0x02};break; // locally administered test address
 case 0x0c13:name.assign(input.begin()+5,input.begin()+std::ptrdiff_t(length));name.resize(248);break;
 case 0x0c14:result=name;break;
 case 0x0401: // Inquiry: accepted at once, over after its length in units of 1.28 s
  if(length!=10||!input[8]||input[8]>0x30)code=0x12;else if(inquiryAt)code=0x0c;else inquiryAt=tick+input[8]*133120000ull;
  enqueue({4,0,0x0f,4,code,1,input[2],input[3]},pending);return;
 case 0x0402:if(inquiryAt)inquiryAt=0;else code=0x0c;break; // Inquiry Cancel
 case 0x0c03:scan=0;deviceClass={0x04,0x02,0x50};break; // Reset
 case 0x0c1a:if(length<6)code=0x12;else scan=input[5];break;
 case 0x0c24:if(length<8)code=0x12;else std::copy_n(input.begin()+5,3,deviceClass.begin());break;
 // What its firmware tells of its settings, asked from it. Linux wants to know some.
 case 0x0c23:result.assign(deviceClass.begin(),deviceClass.end());break;
 case 0x0c19:result={scan};break;
 case 0x0c0d:result={0x10,0,0,0};break; // link keys: room for 16, none kept
 case 0x0c12:result={0,0};break;
 case 0x0c15:result={0xa0,0x1f};break;
 case 0x0c17:result={0,0x20};break;
 case 0x0c1b:case 0x0c1d:result={0,8,0x12,0};break;
 case 0x0c1f:case 0x0c21:case 0x0c2e:result={0};break;
 case 0x0c25:result={0x60,0};break;
 case 0x0c38:result={1};break;
 case 0x0c39:result={1,0x33,0x8b,0x9e};break; // the general inquiry code
 case 0x0c05:case 0x0c26:
 case 0x0c16:case 0x0c18:case 0x0c31:case 0x0c33:case 0x0c45:case 0x0c47:case 0x080d:case 0x0c1c:case 0x0c3a:break;
 case 0xfc03:if(length<7)code=0x12;break;
 default:++unsupported;code=1;break;
 }
 if(code)std::cerr<<"LPRF HCI not known: "<<std::hex<<op<<std::dec<<"\n";
 Bytes reply={4,0,0x0e,uint8_t(4+result.size()),1,input[2],input[3],code};
 reply.insert(reply.end(),result.begin(),result.end());
 // Explicit startup test approximation, not a radio self-test.
 if(op==0xfc03&&code==0){
  ++tests;unsigned count=unsigned(std::min<size_t>(length-7,56));
  Bytes test={4,0,0xff,uint8_t(4+count),0,0,input[6],0};
  test.insert(test.end(),input.begin()+7,input.begin()+7+count);
  reply.insert(reply.end(),test.begin(),test.end());
  std::cerr<<"HYPOTHESIS: virtual Bluetooth startup test "<<unsigned(input[6])<<"\n";
 }
 enqueue(std::move(reply),pending);
}
void Bluetooth::advance(uint64_t tick,uint16_t& pending){
 if(fw){ng_bt_advance(&fw->module,tick);fw->raise(pending);return;}
 if(resetAt&&tick>=resetAt){resetAt=0;reason=8;status|=resetDone;pending|=irq;}
 if(wakeAt&&tick>=wakeAt){wakeAt=0;grant=520;status|=header;pending|=irq;}
 if(inquiryAt&&tick>=inquiryAt){inquiryAt=0;enqueue({4,0,0x01,1,0},pending);} // Inquiry Complete
}
uint16_t Bluetooth::read(unsigned reg,uint64_t tick,uint16_t& pending){
 if(fw){auto v=ng_bt_read(&fw->module,reg,tick);fw->raise(pending);return v;}
 advance(tick,pending);uint16_t result=0;
 switch(reg){
 case 0:
  if(position<output.size())result=uint16_t(output[position++])<<8;
  if(position<output.size())result|=output[position++];
  next(pending);return result;
 case 1:lengthRead=true;return uint16_t(output.size());
 case 6:return uint16_t(status|(control&1&&!resetAt?0x0c:0)); // bits 2 and 3: awake
 case 8:status&=uint16_t(~header);return grant;
 case 9:status&=uint16_t(~resetDone);return reason;
 default:return 0;
 }
}
void Bluetooth::write(unsigned reg,uint16_t value,uint64_t tick,uint16_t& pending){
 if(fw){ng_bt_write(&fw->module,reg,value,tick);fw->raise(pending);return;}
 advance(tick,pending);
 switch(reg){
 case 0:if(input.size()<2048){input.push_back(uint8_t(value>>8));input.push_back(uint8_t(value));}else ++dropped;break;
 case 6:
  if(!(value&1)){status=grant=reason=0;resetAt=wakeAt=inquiryAt=0;input.clear();output.clear();queued.clear();position=0;lengthRead=false;pending&=uint16_t(~irq);}
  else if(!(control&1))resetAt=tick+208000;
  control=value;break;
 case 8:
  if((value&0xc000)==0x8000)input.clear(); // it allowed 520 bytes at once and does not answer again
  else if((value&0xc000)==0xc000){grant=0x4000|(value&0x3fff);status|=header;pending|=irq;submit(value&0x3fff,tick,pending);input.clear();}
  break;
 case 10:if(value&0x8000){status&=uint16_t(~resetDone);wakeAt=tick+104000;}break;
 default:break;
 }
}
}
