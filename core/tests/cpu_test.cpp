#include <pthread.h>
#include "../src/integrity.hpp"
#include "../src/cpu.hpp"
#include "../src/network.hpp"
#include "../src/imei.hpp"
#include "../src/audio_mix.hpp"
#include <iostream>
#include <stdexcept>
#include <filesystem>
#include <fstream>
#include <chrono>
using namespace iterum;
unsigned checks=0;
void require(bool ok,const char* s){++checks;if(!ok)throw std::runtime_error(s);}
void put(Image& im,unsigned a,uint32_t w){for(unsigned j=0;j<4;j++)im.banks[0][a+j]=uint8_t(w>>(8*j));}
static int tests(){
 try{
  Image im(board("nem4"));Bus bus(im);CPU c(bus);
  // MOV, ADDS, conditional execution, SUBS, shifts, PC and BL.
  put(im,0,0xe3a000ff);put(im,4,0xe2901001);put(im,8,0x03a02009);put(im,12,0xe2511c01);
  put(im,16,0xe1a03081);put(im,20,0xe3a0440a);put(im,24,0xe5840000);put(im,28,0xe5945000);
  put(im,32,0xeb000001);put(im,44,0xe1a0600f);
  c.step();require(c.r[0]==255,"MOV");c.step();require(c.r[1]==256,"ADDS");
  c.step();require(c.r[2]==0,"failed condition");c.step();require(c.r[1]==0&&(c.cpsr&(1u<<30)),"SUBS zero");
  c.step();require(c.r[3]==0,"LSL");c.step();require(c.r[4]==0x0a000000,"rotated immediate");
  c.step();c.step();require(c.r[5]==255,"STR/LDR");c.step();require(c.r[15]==44&&c.r[14]==36,"BL");
  c.step();require(c.r[6]==52,"PC pipeline");
  put(im,48,0xe3a00001); put(im,52,0xe1b07020);c.step();c.step();require(c.r[7]==0&&!(c.cpsr&(1u<<29)),"LSR #32");
  put(im,56,0xee100f10);c.step();require(c.r[0]==0x54029152,"CP15 ID");
  put(im,60,0xee100f30);c.step();require(c.r[0]==0x05109149,"CP15 cache ID");
  put(im,64,0xe12fff10);c.r[0]=0x101;c.step();require(c.r[15]==0x100&&(c.cpsr&32),"BX Thumb state");
  put(im,0x100,0x30032107); // MOV r1,#7; ADD r0,#3
  c.r[0]=4;c.step();require(c.r[1]==7,"Thumb MOV immediate");c.step();require(c.r[0]==7,"Thumb ADD immediate");
  put(im,0x104,0x0000de00);bool stopped=false;try{c.step();}catch(const Stop&){stopped=true;}require(stopped,"undefined Thumb stops");
  c.setStatus(0xd3);c.r[8]=0x11;c.r[13]=0xaaa;c.r[14]=0xbbb;c.setStatus(0xd1);require(c.r[8]==0&&c.r[13]==0,"FIQ bank distinct");
  c.r[8]=0x22;c.r[13]=0xccc;c.setStatus(0xd3);require(c.r[8]==0x11&&c.r[13]==0xaaa&&c.r[14]==0xbbb,"SVC register restoration");c.setStatus(0xd1);require(c.r[8]==0x22&&c.r[13]==0xccc,"FIQ restore");
  c.setStatus(0x30);c.exception(0x13,8,0x123);require(c.spsr()==0x30&&c.r[14]==0x123&&c.r[15]==8&&(c.cpsr&31)==0x13&&!(c.cpsr&32),"exception entry");
  // Section and small-page translation, with domain checks.
  c.ttbr=0x0a004000;c.dacr=3;c.cpControl=1;
  bus.write(0x0a004000+0x100*4,4,0x0a000c02);
  require(c.translate(0x10001234,false)==0x0a001234,"section translation");
  bus.write(0x0a004000+0x200*4,4,0x0a008001);bus.write(0x0a008000+0x01*4,4,0x0a003ff2);
  require(c.translate(0x20001123,true)==0x0a003123,"coarse small page");
  c.dacr=0;stopped=false;try{c.translate(0x20001123,true);}catch(const Stop&){stopped=true;}require(stopped&&c.far==0x20001123&&((c.fsr&15)==11),"domain fault");
  c.dacr=1;c.setStatus(0x10);bus.write(0x0a004000+0x100*4,4,0x0a000402);stopped=false;try{c.translate(0x10000000,false);}catch(const Stop&){stopped=true;}require(stopped&&(c.fsr&15)==13,"user permission fault");c.cpControl=0;c.setStatus(0xd3);
  bus.bringup=true;bus.write(0xaaa,2,0xaa);bus.write(0x554,2,0x55);bus.write(0xaaa,2,0x90);require(bus.read(0,2)==1&&bus.read(2,2)==0x257e,"AMD autoselect");bus.write(0,2,0xf0);require(bus.read(0,4)==0xe3a000ff,"NOR read-array restored");bus.bringup=false;
  c.r[15]=0x200;c.r[0]=0xffffffff;c.r[3]=2;put(im,0x200,0xe0802093);c.step();require(c.r[0]==1&&c.r[2]==0xfffffffe,"UMULL");
  bus.bringup=true;bus.tick=100;bus.write(0x0c120a04,4,2);bus.write(0x0c120a18,4,4);bus.write(0x0c120a10,4,4);
  bus.tick=116;require(bus.read(0x0c120a10,4)==0&&bus.read(0x0c120a08,4)==0,"timer reaches zero before reload");
  bus.tick=120;require(bus.read(0x0c120a10,4)==4&&bus.read(0x0c120a08,4)==1,"timer reload underflow");bus.write(0x0c120108,4,1);require(bus.read(0x0c120114,4)==1&&bus.read(0x0c120114,4)==1,"reading the interrupt acknowledges nothing");bus.write(0x0c120a08,4,0);require(bus.read(0x0c120114,4)==0&&bus.read(0x0c120a08,4)==0,"the timer flag ends its interrupt");bus.bringup=false;
  bus.bringup=true;
  // Correct second-level enable/disable polarity and acknowledgment.
  bus.write(0x0c150012,2,0x8004);
  require(bus.read(0x0c150012,2)==0x8004&&bus.read(0x0c150010,2)==0x7ffb,"group masks");
  bus.groupPending[2]=0x8004;bus.write(0x0c150100,2,0x8000);
  require(bus.read(0x0c150100,2)==0x7004,"group W1C pending");
  bus.write(0x0c150010,2,4);
  require(bus.read(0x0c150012,2)==0x8000,"group disable");
  auto cbWrite=[&](unsigned addr,unsigned frame,uint32_t val){bus.write(0x0c150420,2,frame);bus.write(0x0c150422,2,(addr&255)|((addr&256)<<1));bus.write(0x0c150424,2,val>>16);bus.write(0x0c150426,2,val);};
  auto cbRead=[&](unsigned addr,unsigned frame){bus.write(0x0c150420,2,frame);bus.write(0x0c150422,2,0x100|(addr&255)|((addr&256)<<1));return bus.read(0x0c150426,2)|(bus.read(0x0c150424,2)<<16);};
  cbWrite(0x26,7,0x1234);require(cbRead(0x26,7)==0x34,"CBUS frame width");
  cbWrite(0x139,15,13<<11);require(cbRead(0x3a,15)==480,"CBUS extended ADC select");
  cbWrite(0x39,15,25<<11);require(cbRead(0x3a,15)==650,"CBUS VBAT");
  cbWrite(0x39,15,20<<11);require(cbRead(0x3a,15)==0,"nonconversion selector");
  require(cbRead(0x80,15)==0x442&&cbRead(0x8f,15)==1437,"Zocus samples");
  bus.write(0x0c15021a,2,6);require(bus.read(0x0c15021a,2)==6,"documented configuration latch");
  // Sleep clock frame event, GPIO direction and ARMv4 exception return.
  bus.tick=104000000;require(bus.read(0x0c150116,2)==204,"32768 Hz frame divider");
  bus.write(0x0c120c14,4,0x00800000);bus.write(0x0c120c0c,4,0x20);
  require(bus.read(0x0c120c04,4)==0x00800020,"GPIO input/output mux");
  bus.write(0x0c120c10,4,0x20);require(bus.read(0x0c120c04,4)==0x00800000,"GPIO clear");
  // Without an SPSR the ARM920T uses the CPSR: MOVS PC,LR returns, MRS reads the
  // CPSR, MSR writes nothing and LDM/STM with ^ are ordinary.
  for(uint32_t mode:{0x10u,0x1fu}){
   CPU u(bus);u.setStatus(0x800000c0u|mode);const uint32_t was=u.cpsr;const uint32_t ram=0x0a000200;
   auto one=[&](uint32_t op){bus.write(ram,4,op);u.r[15]=ram;u.step();};
   u.r[14]=0x0a000404;one(0xe1b0f00e);require(u.r[15]==0x0a000404&&u.cpsr==was,"MOVS PC,LR without an SPSR");
   one(0xe14f0000);require(u.r[0]==was,"MRS SPSR without an SPSR");
   u.r[0]=0;one(0xe16ff000);require(u.cpsr==was,"MSR SPSR without an SPSR");
   u.r[1]=0x0a000300;u.r[13]=0x1234;one(0xe8c12000);require(bus.read(0x0a000300,4)==0x1234,"STM ^ without an SPSR");
   bus.write(0x0a000300,4,0x5678);one(0xe8d12000);require(u.r[13]==0x5678,"LDM ^ without an SPSR");
  }
  CPU ret(bus);ret.setStatus(0xd2);ret.spsr()=0x30;ret.r[13]=0x0a001000;
  put(im,0x300,0xe8fd900f);ret.r[15]=0x300;
  for(unsigned i=0;i<6;i++)bus.write(ret.r[13]+4*i,4,i==5?0x401:i+10);
  ret.step();require(ret.r[15]==0x400&&ret.cpsr==0x30&&ret.r[0]==10&&ret.r[12]==14,"LDM exception return");
  require(ret.stackLink[2][0]==0x0a001018,"LDM IRQ bank writeback");
  CPU atom(bus);put(im,0x320,0xe1001092);atom.r[15]=0x320;atom.r[0]=0x0a001100;atom.r[2]=0xaabbccdd;
  bus.write(atom.r[0],4,0x12345678);atom.step();require(atom.r[1]==0x12345678&&bus.read(atom.r[0],4)==0xaabbccdd,"SWP atomic exchange");
  bus.bringup=false;
  stopped=false;try{bus.write(0x08000000,4,0x7037f800);}catch(const Stop&){stopped=true;}require(stopped,"strict MMIO stop");
  bus.controller=true;bus.write(0x08000000,4,0x7037f800);require(bus.read(0x08000000,4)==0x70371040,"memory controller status");bus.write(0x08000004,4,0xbaaa0d40);require(bus.read(0x08000000,4)==0x70371840&&bus.read(0x0800000c,4)==0xbabf6dff,"SDRAM ready while its command runs");
  require(board("rh29").flash.size()==2&&!board("rh29").adsp,"QD profile");
  require(board("nem4").flash.size()==3&&board("nem4").adsp,"classic profile");
  // Mask ROM substitute is explicitly constrained to an erased factory
  // record under bringup mode. The genuine firmware image stays untouched.
  Image maskImage(board("nem4"));Bus mb(maskImage);CPU mc(mb);mb.bringup=true;
  mc.cpControl=1;mc.ttbr=0x0a004000;mc.dacr=3;mc.cpsr=0xf3;
  mb.write(0x0a004000+0x580*4,4,0x0c000c02);
  mc.r[15]=0x58000cf4;mc.r[0]=0x58004400;mc.r[1]=40;mc.r[3]=32;mc.r[14]=0x50000001;
  for(unsigned j=0;j<40;j++)mb.write(0x0c004400+j,1,255);
  mc.step();require(mc.r[15]==0x50000000&&mc.r[0]==1&&mc.maskRomCalls==1,"constrained mask ROM return");
  unsigned checksum=0;for(unsigned j=0;j<38;j++)checksum+=mb.read(0x0c004400+j,1);
  require(mb.read(0x0c004426,1)==(checksum>>8)&&mb.read(0x0c004427,1)==(checksum&255),"factory record checksum");
  mc.r[15]=0x58000cf4;mc.r[0]=0x58004400;stopped=false;try{mc.step();}catch(const Stop&){stopped=true;}
  require(stopped,"unknown encrypted record is not bypassed");
  mc.r[15]=0x58000cfe;mc.step();require(mc.maskRomCalls==2&&mc.r[0]==1,"explicit provisional mask ROM leaf");
  mc.r[15]=0x58000d00;stopped=false;try{mc.step();}catch(const Stop&){stopped=true;}
  require(stopped,"unqualified ROM entry stops");
  mb.write(0x7f0000,2,0x60);mb.write(0x7f0000,2,0xd0);
  require(mb.read(0x7f0000,2)==0x80,"NOR lock/status handshake");
  mb.write(0,2,0xf0);
  auto unlock=[&](){mb.write(0xaaa,2,0xaa);mb.write(0x554,2,0x55);};
  unlock();mb.write(0xaaa,2,0xa0);mb.write(0x7f0010,2,0x1234);mb.tick+=Bus::programTicks;
  require(mb.read(0x7f0010,2)==0x1234&&maskImage.banks[0][0x7f0010]==255,"NOR program overlay");
  unlock();mb.write(0xaaa,2,0xa0);mb.write(0x7f0010,2,0x00ff);mb.tick+=Bus::programTicks;
  require(mb.read(0x7f0010,2)==0x0034,"NOR only clears bits");
  unlock();mb.write(0xaaa,2,0xa0);mb.write(0x7f4010,2,0x1000);mb.tick+=Bus::programTicks;
  unlock();mb.write(0xaaa,2,0x80);unlock();mb.write(0x7f0010,2,0x30);
  auto busy1=mb.read(0x7f0010,2),busy2=mb.read(0x7f0010,2);
  require(!(busy1&0x80)&&((busy1^busy2)&0x44)==0x44,"NOR erase DQ6/DQ2 toggles");
  mb.tick+=100;mb.write(0x7f0010,2,0xb0);
  mb.tick+=Bus::eraseTicks;
  auto suspended1=mb.read(0x7f0010,2),suspended2=mb.read(0x7f0010,2);
  require((suspended1&0x80)&&((suspended1^suspended2)&0x44)==4&&mb.read(0x7f4010,2)==0x1000,"NOR suspended polling and array access");
  mb.write(0x7f0010,2,0x30);mb.tick+=Bus::eraseTicks;
  require(mb.read(0x7f0010,2)==0xffff&&mb.read(0x7f4010,2)==0x1000,"NOR top boot sector");
  // NEM-4 native panel window: x=0..1, y=0..0.
  LCDPanel classic(false);
  classic.transfer(0x09200000,0x15);classic.transfer(0x09240000,0x00300002);
  classic.transfer(0x09200000,0x75);classic.transfer(0x09240000,0x00100000);
  classic.transfer(0x09200000,0x5c);classic.transfer(0x89240000,0x00f0000f);
  require(classic.pixels[0]==0x00f&&classic.pixels[1]==0x0f0&&classic.pixelsWritten==2,"NEM-4 RGB444 window and pixel order");
  LCDPanel qd(true);
  // Scan directions as the driver sets them, columns 0 to 1, page 0.
  qd.transfer(0x09280000,0x36);qd.transfer(0x09240000,0xd4);qd.transfer(0x09280000,0x3a);qd.transfer(0x09240000,3);
  qd.transfer(0x09280000,0x2a);qd.transfer(0x09240003,0);qd.transfer(0x09240003,1);
  qd.transfer(0x09280000,0x2b);qd.transfer(0x09240003,0);qd.transfer(0x09240003,0);
  qd.transfer(0x09280000,0x2c);qd.transfer(0x89240000,0x00f0000f);
  require(qd.pixels[0]==0x00f&&qd.pixels[1]==0x0f0&&qd.x1==1&&qd.y1==0,"QD window and pixel order");
  auto before=classic.pixels;
  DisplaySettings ds;ds.mode="nearest";ds.zoom=2;
  auto sharp=present(classic.pixels,ds);
  require(sharp.width==352&&sharp.height==416&&sharp.argb[0]==0xff0000ff&&sharp.argb[2]==0xff00ff00,"nearest RGB444 conversion");
  ds.mode="lcd";ds.grid=0;ds.tone=0;require(present(classic.pixels,ds).argb==sharp.argb,"zero-strength LCD identity");
  ds.grid=60;ds.tone=40;require(present(classic.pixels,ds).argb!=sharp.argb,"LCD effect applied");
  ds.mode="smooth";auto smooth=present(classic.pixels,ds);require(smooth.argb.size()==sharp.argb.size(),"smooth output dimensions");
  ds.mode="smooth-lcd";require(present(classic.pixels,ds).argb!=smooth.argb,"combined LCD effect");
  require(classic.pixels==before,"all presentation modes preserve native framebuffer");
  ds.zoom=0;stopped=false;try{present(classic.pixels,ds);}catch(const std::invalid_argument&){stopped=true;}require(stopped,"invalid display settings rejected");
  require(NetworkProfile().label()=="ITERUM 001 01","virtual network branding");
  require(NetworkCode().plmn()==std::array<uint8_t,3>{0,0xf1,0x10},"two-digit MNC PLMN encoding");
  auto spn=NetworkProfile().serviceProvider();
  require(spn[0]==0&&std::string(spn.begin()+1,spn.begin()+7)=="ITERUM"&&spn[7]==0xff,"SIM service provider record");
  MDI md;uint16_t pending=0;md.release(100);
  md.advance(520099,0x400,pending);require(md.sent==0,"MDI hello delay");
  md.advance(520100,0,pending);require(md.sent==0,"MDI hello awaits interrupt enable");
  md.advance(520100,0x400,pending);require(md.sent==1&&md.get(MDI::rxWrite)==4&&(pending&0x400),"MDI registration frame");
  require(md.get(MDI::rx+2)==0x7cd0&&md.get(MDI::rx+6)==0x0400,"MDI registration bytes");
  md.put(MDI::rxRead,4);pending=0;
  // Place link check across the end of the TX ring, then publish the index.
  md.put(MDI::txRead,248);md.put(MDI::tx+496,0x127c);md.put(MDI::tx+498,0x00da);
  md.put(MDI::tx+0,4);md.put(MDI::tx+2,0);md.put(MDI::tx+4,0);
  md.put(MDI::txWrite,3);md.dirty=true;md.advance(520200,0x400,pending);
  require(md.get(MDI::txRead)==3&&md.received==1&&md.sent==2&&(pending&0x600)==0x600,"MDI wrapped request and link reply");
  require(md.get(MDI::rx+8)==0x1200&&md.get(MDI::rx+10)==0x7cda&&md.get(MDI::rx+14)==1,"MDI reply addresses and id");
  md.put(MDI::rxWrite,3);md.put(MDI::rxRead,4);
  require(!md.enqueue({0,0,0x7c,0xd0,0,2,4,0},pending),"MDI no overwrite when full");
  // Fresh provisioning is confined to blank, private NOR overlay.
  Image fresh(board("nem4"));Bus fb(fresh);fb.bringup=true;
  require(fb.provisionFresh(),"NEM-4 fresh PMM provisioning");
  require(fb.read(0x007f002c,2)==105&&fresh.banks[0][0x7f002c]==255,"volatile format request, original untouched");
  require(!fb.provisionFresh(),"do not overwrite existing overlay");
  Image used(board("nem4"));used.banks[1][0x400000]=0;Bus ub(used);ub.bringup=true;
  require(!ub.provisionFresh()&&ub.flashOverlay[0].empty(),"nonempty C never provisioned");
  Image qfresh(board("rh29"));Bus qb(qfresh);qb.bringup=true;
  require(qb.provisionFresh()&&qb.read(0x00ff002c,2)==105,"QD fresh catalogue format request");
  require(qb.read(0x00ff2002,2)==0xfffe&&qb.read(0x00ffc002,2)==0xfff8&&qb.read(0x00ffc012,2)==2,"QD eight-region catalogue layout");
  require(qfresh.banks[0][0xff002c]==255&&qb.cDriveErased(),"QD factory data is overlay only, C drive blank");
  // Host startup synchronization programs the two native calendar payloads
  // only, re-anchors the UEM day counter, and preserves factory format state.
  for(const auto* model:{"nem4","rh29"}){
   Image img(board(model));Bus c(img);c.bringup=true;
   require(c.provisionFresh(),"startup sync fixture native catalogue");
   const size_t base=img.banks[0].size()-0x10000;
   c.rtcBase=12*86400+99;c.companions[0x22]=37;c.companions[0x23]=11;
   c.syncStartupClockAt(2026,12,27,8,4,5);
   auto& data=c.flashOverlay[0];
   const auto known=[](const uint8_t* p){return uint64_t(little(p,4))|(uint64_t(little(p+4,4))<<32);};
   require(known(data.data()+base+0x3a)==0x00e3414c0f664740ull&&known(data.data()+base+0x4e)==0x00e3414c0f664740ull,"native captured TTime for host calendar");
   require(c.rtcSeconds()==8*3600+4*60+5&&c.companions[0x24]==0xc0,"startup sync clears stale day counter and sets clock");
   require(c.companions[0x22]==37&&c.companions[0x23]==11,"startup sync preserves alarm registers");
   require(c.cDriveErased()&&img.banks[0][base+0x2e]==255&&data[base+0x2c]==105,"startup sync retains blank C and format request, not source ROM");
   const auto prior=data;
   c.syncStartupClockAt(2024,2,29,23,59,59);
   bool same=true;
   for(size_t i=0;i<data.size();i++)if(!(i>=base+0x3a&&i<base+0x42)&&!(i>=base+0x4e&&i<base+0x56)&&data[i]!=prior[i])same=false;
   require(same,"only active calendar payloads changed on next sync");
   c.tick=Bus::rtcRate;
   require(c.rtcSeconds()==86400,"RTC rolls into new day after synchronized midnight");
   const auto before=c.rtcSeconds();bool refused=false;
   try{c.syncStartupClockAt(2025,2,29,0,0,0);}catch(const Stop&){refused=true;}
   require(refused&&c.rtcSeconds()==before,"invalid calendar rejected without changing RTC");
   data[base+0x38]=0;refused=false;
   try{c.syncStartupClockAt(2026,12,27,8,4,5);}catch(const Stop&){refused=true;}
   require(refused&&c.rtcSeconds()==before,"malformed native catalogue rejected without changing RTC");
  }
  // Private flash persistence: changes never affect immutable service ROM.
  {
   auto path=(std::filesystem::temp_directory_path()/("iterum_test_"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".iflash")).string();
   fb.flashOverlay[1]=fresh.banks[1];fb.flashOverlay[1][0x400000]=0x12;
   fb.saveFlashState(path);Bus restored(fresh);restored.bringup=true;
   require(restored.loadFlashState(path)&&restored.read(0x02400000,1)==0x12&&restored.read(0x007f002c,2)==105,"flash state roundtrip");
   require(!restored.provisionFresh()&&fresh.banks[1][0x400000]==255,"persistent state never reprovisioned or written to ROM");
   stopped=false;try{qb.loadFlashState(path);}catch(const Stop&){stopped=true;}require(stopped,"cross-board flash state rejected");
   fresh.banks[0][0x100]^=1;stopped=false;try{restored.loadFlashState(path);}catch(const Stop&){stopped=true;}require(stopped,"wrong source firmware rejected");fresh.banks[0][0x100]^=1;
   {std::fstream bad(path,std::ios::in|std::ios::out|std::ios::binary);bad.seekp(-1,std::ios::end);bad.put(0x7e);}
   stopped=false;try{restored.loadFlashState(path);}catch(const Stop&){stopped=true;}require(stopped,"corrupt flash data rejected");
   std::filesystem::remove(path);
  }
  // Bluetooth reset, header and HCI framing over the companion bus.
  {
   Bluetooth bt;uint16_t irq=0;
   bt.write(6,1,100,irq);bt.advance(208099,irq);require(bt.read(6,208099,irq)==0,"Bluetooth reset delay");
   bt.advance(208100,irq);require((irq&16)&&bt.read(6,208100,irq)==0x8c&&bt.read(9,208100,irq)==8,"Bluetooth reset reason and IRQ");
   bt.write(10,0x8000,208100,irq);bt.advance(312100,irq);require((bt.read(6,312100,irq)&64)&&bt.read(8,312100,irq)==520,"Bluetooth wake grant");
   bt.write(8,0x8005,312100,irq);require(!(bt.read(6,312100,irq)&64),"Bluetooth message needs no second permission");
   bt.write(0,0x0100,312100,irq);bt.write(0,0x0510,312100,irq);bt.write(0,0,312100,irq);bt.write(8,0xc005,312100,irq);
   require(bt.read(8,312100,irq)==0x4005&&bt.read(1,312100,irq)==15&&bt.commands==1,"Bluetooth HCI read buffer size reply");
   require(bt.read(0,312100,irq)==0x0400&&bt.read(0,312100,irq)==0x0e0b&&bt.read(0,312100,irq)==0x0105&&bt.read(0,312100,irq)==0x1000,"Bluetooth HCI command complete framing");
   for(int j=0;j<4;j++)bt.read(0,312100,irq);
   require(!(bt.read(6,312100,irq)&0x10),"Bluetooth RX message consumed");
   fb.write(0x0c150420,2,15);fb.write(0x0c150422,2,0xa6);fb.write(0x0c150426,2,1);fb.tick+=208000;
   fb.write(0x0c150422,2,0x1a6);require(fb.read(0x0c150426,2)==0x8c&&(fb.groupPending[3]&16),"Bluetooth mapped CBUS device");
  }
  // T=0 selects GSM directory and IT CELL EF_SPN through procedure bytes.
  {
   VirtualSIM card;require(card.reset()==Bytes({0x3b,2,0x14,0x50}),"SIM ATR");
   auto apdu=[&](std::initializer_list<uint8_t> bytes){Bytes all;for(auto b:bytes){auto v=card.exchange(b);all.insert(all.end(),v.begin(),v.end());}return all;};
   require(apdu({0xa0,0xa4,0,0,2,0x7f,0x20})==Bytes({0xa4,0x9f,22}),"SIM select GSM DF");
   require(apdu({0xa0,0xa4,0,0,2,0x6f,0x46})==Bytes({0xa4,0x9f,15}),"SIM select SPN EF");
   auto sp=apdu({0xa0,0xb0,0,0,17});require(sp.size()==20&&sp[0]==0xb0&&std::string(sp.begin()+2,sp.begin()+8)=="ITERUM"&&sp[18]==0x90,"SIM SPN delivered by APDU");
   require(apdu({0xa0,0xa4,0,0,2,0x6f,0x07})==Bytes({0xa4,0x9f,15}),"SIM select IMSI EF");
   auto im=apdu({0xa0,0xb0,0,0,9});require(im==Bytes({0xb0,8,9,0x10,0x10,0x10,0x32,0x54,0x76,0x98,0x90,0}),"SIM encoded IMSI 001 01 test profile");
   require(apdu({0xa0,0xb0,0,9,1})==Bytes({0x94,2}),"SIM invalid offset rejected");
   SIMUART uart;uint16_t pending=0;uart.write(8,3,100,pending);uart.power(0x43,100,pending);
   uart.advance(100+3*SIMUART::charTicks,pending);require(!(uart.status&16),"SIM receive count not reached");
   uart.advance(100+4*SIMUART::charTicks,pending);require((pending&4)&&uart.read(0,100+4*SIMUART::charTicks,pending)==16,"SIM timed ATR IRQ");
   require(uart.read(12,100+4*SIMUART::charTicks,pending)==0x3b,"SIM UART data");
   uart.write(0,16,100+4*SIMUART::charTicks,pending);require(!(pending&4),"SIM UART IRQ clear");
  }
  // Empty MMC socket returns timeout, never a fabricated response.
  fb.tick+=100;auto mmcStart=fb.tick;fb.write(0x0c12061c,4,1);fb.write(0x0c120604,4,9);
  require(fb.read(0x0c120618,4)==8,"MMC command busy");
  fb.tick=mmcStart+2000;require(fb.read(0x0c120618,4)==0x40&&fb.read(0x0c120620,4)==0,"MMC empty socket timeout");
  // DMA transfers native pixel words into panel's data port.
  fb.write(0x0a000000,4,0x0abc0123);fb.write(0x0c121200,4,0x89240000);
  fb.write(0x0c120354,4,0x0a000000);require(fb.read(0x0c120354,4)==0,"a channel not enabled ignores its registers");fb.write(0x0c120344,4,1);require(fb.timerPending()&128,"an idle channel holds its interrupt line up");
  fb.write(0x0c120354,4,0x0a000000);fb.write(0x0c120358,4,4);
  fb.write(0x0c120360,4,0x10121208);fb.write(0x0c120364,4,0);
  fb.write(0x0c12036c,4,0);fb.write(0x0c120348,4,2);
  require(fb.panel.pixelsWritten==0&&fb.read(0x0c120348,4)==2&&!(fb.timerPending()&128),"DMA pending before scheduled completion");
  fb.tick+=33;fb.syncDMA();
  require(fb.panel.pixels[0]==0x123&&fb.panel.pixels[1]==0xabc&&fb.dmaCompleted==1&&(fb.timerPending()&128),"DMA packed pixels completion and IRQ");
  // QD post-format configuration registers preserve byte lanes.
  qb.write(0x0c121038,4,0x12345678);qb.write(0x0c12103a,2,0x9abc);
  require(qb.read(0x0c121038,4)==0x9abc5678&&qb.read(0x0c121038,2)==0x5678,"QD configuration block halfword storage");
  // Optional translation cache models valid mappings until CP15 invalidation.
  {
   CPU tc(bus);tc.cacheTranslations=true;tc.cpControl=1;tc.ttbr=0x0a004000;tc.dacr=3;
   bus.write(0x0a004400,4,0x0a000c02);
   require(tc.translateCached(0x10000000,false,true)==0x0a000000,"ITLB fill");
   bus.write(0x0a004400,4,0x0a100c02);
   require(tc.translateCached(0x10000000,false,true)==0x0a000000&&tc.tlbHits==1,"ITLB retains old mapping until invalidation");
   require(tc.translateCached(0x10000000,false,false)==0x0a100000,"separate DTLB");
   tc.invalidateTLB(5,true,0x10002000);require(tc.translateCached(0x10000000,false,true)==0x0a100000,"section MVA invalidation includes all subpages");
   tc.dacr=0;stopped=false;try{tc.translateCached(0x10000000,false,true);}catch(const MMUFault&){stopped=true;}require(stopped,"TLB rechecks domain permissions");
  }
  // Translation faults in guest execution enter architectural abort mode.
  Image faultImage(board("nem4"));Bus faultBus(faultImage);faultBus.bringup=true;CPU fc(faultBus);
  fc.cpControl=1;fc.ttbr=0x0a004000;fc.dacr=3;fc.r[15]=0x10000000;fc.fsr=0x123;fc.far=0x456;
  fc.step();require(fc.r[15]==0x0c&&fc.r[14]==0x10000004&&fc.ifsr==5&&fc.fsr==0x123&&fc.far==0x456,"prefetch abort architecture");
  fc.setStatus(0xd3);fc.r[15]=0x10000000;fc.r[0]=0x20000000;
  faultBus.write(0x0a004400,4,0x0a000c02);
  faultBus.write(0x0a000000,4,0xe5901000);
  fc.step();require(fc.r[15]==0x10&&fc.r[14]==0x10000008&&fc.far==0x20000000&&fc.fsr==5&&fc.abortEntries==2,"data abort architecture");
  // M9: QD frame memory read back. One dummy byte, then RGB565 high/low.
  {
   Image im9(board("rh29"));Bus b(im9);b.bringup=true;
   b.panel.directions=0xd4;b.panel.pixels[0]=0xf5a;b.panel.pixels[1]=0x00f;
   b.write(0x0c121200,4,0x09280000);b.write(0x0c121208,4,0x2e);
   uint32_t v[5];for(auto& x:v)x=b.read(0x0c121208,4);
   auto four=[](uint32_t hi,uint32_t lo){uint32_t w=hi<<8|lo;return (w>>12&15)<<8|(w>>7&15)<<4|(w>>1&15);};
   require(v[0]==0&&four(v[1],v[2])==0xf5a&&four(v[3],v[4])==0x00f&&b.panel.pixelsRead==2,"QD LCD memory read back");
   b.write(0x0c121208,4,0x55);bool strict=false;try{b.read(0x0c121208,4);}catch(const Stop&){strict=true;}require(strict,"unknown QD panel read still stops");
  }
  // Boot sectors: eight 8 KiB on RH-29, four 16 KiB on NEM-4.
  for(bool quick:{true,false}){
   Image im9(board(quick?"rh29":"nem4"));Bus b(im9);b.bringup=true;uint32_t base=0x02000000;
   auto cmd=[&](uint32_t off,uint32_t v){b.write(base+off,2,v);};
   auto open=[&](uint32_t off,bool yes){cmd(off,0x60);cmd(off,0x60);cmd((off&~255u)|(yes?0x84:0),0x60);cmd(off,0xf0);};
   if(quick){ // every sector of the QD's flash is protected until it is opened
    cmd(0xaaa,0xaa);cmd(0x554,0x55);cmd(0xaaa,0xa0);cmd(0x7f0000,0x1234);b.tick+=200;
    require(b.read(base+0x7f0000,2)==0xffff&&b.lockedOperations==1,"protected sector keeps its contents");
    open(0x7f0000,true);open(0x7f4000,true);open(0x7f8000,true);
    open(0x7f8000,false);require(b.sectorLocked(1,0x7f9000)&&b.sectorLocked(1,0x7f2000)&&!b.sectorLocked(1,0x7f1000)&&b.sectorLocked(0,0),"sectors opened and closed one by one");
    open(0x7f2000,true);open(0x7f8000,true);
   }
   for(uint32_t o:{0x7f0000u,0x7f2000u,0x7f4000u,0x7f8000u}){cmd(0xaaa,0xaa);cmd(0x554,0x55);cmd(0xaaa,0xa0);cmd(o,0x1234);b.tick+=Bus::programTicks;}
   cmd(0xaaa,0xaa);cmd(0x554,0x55);cmd(0xaaa,0x80);cmd(0xaaa,0xaa);cmd(0x554,0x55);cmd(0x7f0000,0x30);
   b.tick+=b.eraseTime(quick?0x2000:0x4000)+1;
   require(b.read(base+0x7f0000,2)==0xffff&&b.read(base+0x7f2000,2)==(quick?0x1234u:0xffffu),"boot sector erase extent");
   require(b.read(base+0x7f4000,2)==0x1234&&b.read(base+0x7f8000,2)==0x1234,"neighbouring boot sectors survive");
  }
  // Keypad: idle lines, interrupt on an enabled row, one key per scan line.
  {
   Image q(board("rh29"));Bus b(q);b.bringup=true;
   b.write(0x0c150400,2,0);b.write(0x0c150402,2,0x1f);b.write(0x0c150410,2,0x3f);
   require(b.read(0x0c15040c,2)==0xff&&!(b.groupPending[2]&4),"keypad rows idle high");
   b.setKeys(keyBit(Key::LeftSoft));
   require(b.read(0x0c15040c,2)==0xfb&&(b.groupPending[2]&4),"QD left softkey on E2 with interrupt");
   b.write(0x0c150402,2,0x1e01);b.write(0x0c150402,2,0x0100);
   require(b.read(0x0c15040c,2)==0xff,"row released when its column is not driven");
   Image n(board("nem4"));Bus c9(n);c9.bringup=true;
   c9.write(0x0c150402,2,0x1f);c9.setKeys(keyBit(Key::Up)|keyBit(Key::LeftSoft));
   require(c9.read(0x0c15020a,2)==(0x3c56u&~2u)&&(c9.groupPending[3]&0x20)&&c9.read(0x0c15040c,2)==0xfe,"NEM-4 rocker and matrix");
   c9.write(0x0c120c14,4,0);c9.write(0x0c120c10,4,0x00080000);c9.write(0x0c150402,2,0x1f00);c9.setKeys(keyBit(Key::N0));
   require(c9.read(0x0c15040c,2)==0xf7,"GPIO 19 is a keypad column");
   Keypad k(true);k.parse("100:menu,50:5:10");require(k.script.size()==4&&k.script[0].at==50&&k.script[1].at==60&&k.next()==50,"key script order");
   bool bad=false;try{k.parse("1:nokey");}catch(const std::exception&){bad=true;}require(bad,"unknown key refused");
  }
  // UEM: start key released, interrupt latch write-one-to-clear, supply.
  {
   Image q(board("rh29"));Bus b(q);b.bringup=true;
   auto wr=[&](unsigned addr,unsigned bits,uint32_t v){b.write(0x0c150420,2,bits-1);b.write(0x0c150422,2,addr);b.write(0x0c150424,2,0);b.write(0x0c150426,2,v);};
   auto rd=[&](unsigned addr){b.write(0x0c150420,2,15);b.write(0x0c150422,2,0x100|addr);return b.read(0x0c150426,2);};
   require(rd(0x3f)&2,"power key held at start");
   b.tick=Bus::powerHoldTicks;b.boardEvents();
   require(!(rd(0x3f)&2)&&rd(0x35)==0x200,"start key release latched");
   b.irqEnable[0]=1u<<25;b.groupEnable[2]=0x8000;require(b.timerPending()&(1u<<25),"UEM interrupt line");
   wr(0x35,16,0x200);require(rd(0x35)==0&&!(b.timerPending()&(1u<<25)),"UEM interrupt cleared by writing one");
   wr(0x32,8,0x20);require(b.watchdogEnd==b.tick+32*Bus::watchdogUnit,"watchdog restart");
   bool off=false;try{wr(0x32,8,0);}catch(const PowerOff&){off=true;}require(off,"guest switch off");
   b.tick=b.watchdogEnd;off=false;try{b.boardEvents();}catch(const PowerOff&){off=true;}require(off,"watchdog expiry");
  }
  // The QD's own values and clocks, read on a real one.
  {
   Image q(board("rh29")),n(board("nem4"));Bus b(q),c(n);b.bringup=c.bringup=true;
   require(b.read(0x0c14b000,2)==0x1081&&c.read(0x0c14b000,2)==0x82,"chip revision");
   require(b.read(0x0c14f000,2)==0x0a00&&b.read(0x0c120c00,4)==0xf0&&b.read(0x0c120c0c,4)==0x1000f&&b.read(0x0c15020a,2)==0x3450&&b.read(0x0c15020c,2)==0x021e,"QD pins and idle levels");
   require(b.power.sense.zocus_ref==1359&&b.power.sense.adc[6]==451&&b.power.model.capacity_mah==1070&&c.power.sense.adc[6]==480&&c.power.model.capacity_mah==1020,"each phone's own readings and battery");
   // A tick of Symbian: both firmwares program 1/64 second for their bus.
   for(Bus* p:{&b,&c}){
    const bool qd=p==&b;p->write(0x0c120018,4,0x000f8000);p->write(0x0c120014,4,qd?0x10000:0x18000);
    require(p->peripheralDivider()==(qd?3u:4u),"bus divider follows the clock register");
    p->write(0x0c120a18,4,qd?541666-1:406250-1);p->write(0x0c120a10,4,qd?541666-1:406250-1);p->write(0x0c120a04,4,2);
    p->tick+=104000000/64-3;require(!(p->timerPending()&1),"system tick not early");p->tick+=4;require(p->timerPending()&1,"system tick at 64 Hz");
   }
   require(b.dmaStep(0x40)==0&&b.dmaStep(0x20)==uint32_t(-32)&&b.dmaStep(4)==4&&c.dmaStep(0x40)==0x40,"DMA steps");
   // The chip's watchdog: from the first write on, in 0.2 s, and a restart.
   require(b.chipWatchdogEnd==~0ull,"no chip watchdog before the first write");
   b.write(0x0c150006,2,0x28);b.tick+=8*104000000ull-1;b.boardEvents();require(!b.chipWatchdogFired,"chip watchdog fed");
   b.tick+=2;b.boardEvents();require(b.chipWatchdogFired,"chip watchdog runs out after 8 s");
   b.restart(2);require(!b.chipWatchdogFired&&b.read(0x0c150000,2)==2&&b.read(0x0c14f000,2)==0x0a00,"restart with its cause");
   // The panel: identity, status, scan directions and window.
   LCDPanel d(true);auto cmd=[&](unsigned v){d.transfer(0x09280000,v);};auto data=[&](unsigned count,uint32_t v){d.transfer(0x09240000|(count-1),v);};
   cmd(4);d.readData();require(d.readData()==0x29,"panel identity");
   cmd(0x11);cmd(0x29);cmd(0x36);data(1,0xd4);cmd(0x3a);data(1,3);cmd(9);d.readData();
   uint32_t s=0;for(int i=0;i<4;i++)s=s<<8|d.readData();require(s==(0x80030400u|0xd4u<<23|3u<<20),"panel status");
   cmd(0x2a);data(4,0x000400u);data(4,5);cmd(0x2b);data(4,0);data(4,0);cmd(0x2c); // columns 4 to 5
   d.transfer(0x89240000,0x0abc0123);require(d.pixels[4]==0x123&&d.pixels[5]==0xabc,"picture the right way up");
   cmd(0x36);data(1,0);cmd(0x2c);d.transfer(0x89240000,0x0def0456);require(d.pixels[ScreenWidth*ScreenHeight-5]==0x456,"panel mounted upside down");
  }
  // Audio DSP link: ready frame, acknowledgement and answer, 16-byte FIFO.
  {
   AudioDSP d;d.fitted=true;uint16_t pend=0;uint64_t t=1;d.power(true,t);
   auto drain=[&](){Bytes out;while(d.next()!=~0ull){t=d.next();d.advance(t,pend);while(d.fifoRead!=d.fifoWrite)out.push_back(uint8_t(d.take()>>8));}return out;};
   require(drain()==Bytes({0x20,0,0x10,0xd0,0,3,4,1,0x40,0,0x74,0xd2})&&(pend&0x20),"audio DSP ready frame");
   for(uint8_t c:{0x55,0x55,0x20,0x78,0x00,0x82,0x00,0x0a,0x00,0x00,0x03,0x4b,0x00,0x03,0x00,0x00,0x01,0x42,0x22,0xfa})d.put(c,t);
   auto out=drain();
   require(out.size()==28&&out[3]==0x7f&&out[7]==2&&out[13]==0x82&&out[19]==0xab,"audio DSP acknowledge and answer");
   for(uint8_t c:{0x55,0x55,0x20,0x78,0x00,0x82,0x00,0x02,0x01,0x40,0,0})d.put(c,t);
   require(d.badFrames==1&&drain().empty(),"audio DSP check bytes");
   AudioDSP none;none.power(true,1);require(!none.running,"QD has no audio DSP");
  }
  // Mask-ROM record pair: whole blocks only, and only the guest's own key size.
  {
   Image q(board("rh29"));Bus b(q);b.bringup=true;CPU c9(b);c9.cpControl=1;c9.ttbr=0x0a004000;c9.dacr=3;
   b.write(0x0a004000+0x580*4,4,0x0c000c02);
   auto call=[&](uint32_t entry,uint32_t bytes,uint32_t key){c9.cpsr=0xf3;c9.r[15]=entry;c9.r[0]=0x58004100;c9.r[1]=bytes;c9.r[3]=key;c9.r[14]=0x58004001;c9.step();};
   call(0x58000cf6,8,0x10);require(c9.r[0]==1&&c9.r[15]==0x58004000,"mask-ROM seal returns");
   call(0x58000cf4,0x28,0x10);require(c9.r[0]==1&&b.internal[0x4100]==0,"mask-ROM open leaves the guest record");
   bool strict=false;try{call(0x58000cf6,7,0x10);}catch(const Stop&){strict=true;}require(strict,"partial cipher block refused");
  }
  // Remembered host pages follow NOR command state, and the interrupt cache
  // wakes at the exact tick of a scheduled timer.
  {
   Image q(board("nem4"));q.banks[0][0x100]=0x07;q.banks[0][0x101]=0x20;Bus b(q);b.bringup=true;CPU c9(b);
   c9.cacheTranslations=true;c9.cpControl=1;c9.ttbr=0x0a004000;c9.dacr=3;
   b.write(0x0a004000,4,0x00000c02);b.write(0x0a004000+0x0a0*4,4,0x0a000c02);b.write(0x0a004000+0x0c1*4,4,0x0c100c02);
   b.write(0x0a000000,4,0xe5901000);b.write(0x0a000004,4,0xe5901000);b.write(0x0a000008,4,0xe5901000);
   c9.r[15]=0x0a000000;c9.r[0]=0x100;c9.step();c9.step();auto plain=c9.r[1];
   b.write(0,2,0x70);c9.step();require((plain&0xffff)==0x2007&&c9.r[1]==0x00800080,"NOR status is never hidden by a remembered page");
  }
  {
   Image q(board("nem4"));Bus b(q);b.bringup=true;b.tick=0;
   b.write(0x0c120a18,4,99);b.write(0x0c120a10,4,99);b.write(0x0c120a04,4,2);b.write(0x0c120108,4,1);
   require((b.pendingNow()&63)==0&&b.irqNext==400,"next interrupt event");
   b.tick=399;require((b.pendingNow()&63)==0,"no early timer");b.tick=400;require((b.pendingNow()&63)==1,"timer on its tick");
  }
  // Battery-backed clock domain.
  {
   Image q(board("rh29"));Bus b(q);b.tick=3*104000000ull;b.rtcBase=100;b.companions[0x24]=0xc0;
   auto path=(std::filesystem::temp_directory_path()/("iterum_clock_"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()))).string();
   b.rtcFraction=52000000;
   b.saveClockStateAt(path,100000);Bus w(q);
   require(w.loadClockStateAt(path,100000)&&w.rtcBase==103&&w.rtcFraction==52000000&&w.companions[0x24]==0xc0,"clock state round trip with fractional second");
   Bus after(q);require(after.loadClockStateAt(path,104750)&&after.rtcBase==108&&after.rtcFraction==26000000&&after.companions[0x24]==0xc0,"backup battery advances in closed emulator");
   after.tick=200000000;auto before=after.rtcSeconds();
   after.restart(4);require(after.rtcSeconds()==before&&after.companions[0x24]==0xc0,"RTC domain retained through reset");
   Bus rollback(q);require(rollback.loadClockStateAt(path,99000)&&rollback.rtcBase==103,"host clock rollback never rewinds RTC");
   Bus replay(q);require(replay.loadClockStateAt(path,105000,false)&&replay.rtcBase==103&&replay.rtcFraction==52000000,"deterministic RTC mode skips offline elapsed");
   std::ofstream(path)<<"ITUEM1 500 1 2 192\n";Bus legacy(q);
   require(legacy.loadClockStateAt(path,900000000)&&legacy.rtcBase==500&&legacy.rtcFraction==0&&legacy.companions[0x24]==0xc0,"legacy RTC safe migration");
   // A 25-hour interval must carry through the UEM day counter, not merely
   // change the time-of-day display. Main battery model is independent.
   b.rtcBase=86398;b.tick=0;b.rtcFraction=0;b.saveClockStateAt(path,1000);
   Bus day(q);day.power.configure("charge 0",0);
   require(day.loadClockStateAt(path,90001000)&&day.rtcSeconds()==176398,"RTC advances across midnight even with main battery empty");
   day.bringup=true;
   auto readRtc=[&](unsigned reg){day.write(0x0c150420,2,7);day.write(0x0c150422,2,0x100|reg);return day.read(0x0c150426,2);};
   require(readRtc(0x21)==2&&readRtc(0x33)==0&&readRtc(0x32)==59&&readRtc(0x31)==58,"guest sees advanced day/hour/minute/second counter");
   require(readRtc(0x24)==0xc0,"guest reads retained RTC valid marker");
   auto writeRtc=[&](unsigned reg,uint16_t value,unsigned bits=16){
    day.write(0x0c150420,2,bits-1);day.write(0x0c150422,2,reg);
    day.write(0x0c150424,2,0);day.write(0x0c150426,2,value);
   };
   writeRtc(0x36,0xfffe);
   require(day.rtcEvent==Bus::rtcRate,"RTC second event follows the hardware counter phase");
   day.tick=Bus::rtcRate-1;day.advanceRTC();require(!(day.companions[0x35]&1),"no early UEM RTC IRQ");
   day.tick=Bus::rtcRate;day.advanceRTC();day.uemLine();
   require((day.companions[0x35]&1)&&(day.groupPending[2]&0x8000),"RTC second boundary raises UEM IRQ");
   writeRtc(0x35,1);day.uemLine();require(!(day.companions[0x35]&1)&&!(day.groupPending[2]&0x8000),"RTC IRQ status is write-one-to-clear");
   writeRtc(0x36,0xfffd);day.tick=2*Bus::rtcRate;day.advanceRTC();
   require((day.companions[0x35]&3)==2,"minute IRQ and second IRQ masking");
   writeRtc(0x35,2);
   writeRtc(0x21,0,4);
   require(readRtc(0x21)==0&&readRtc(0x33)==1&&readRtc(0x32)==0,"guest day counter reset preserves time of day");
   writeRtc(0x36,0xffff);
   require(day.rtcEvent==~0ull,"masked RTC interrupts do not schedule events");
   writeRtc(0x22,24,8);writeRtc(0x23,0x8a,8);
   require(readRtc(0x33)==10&&readRtc(0x32)==24&&readRtc(0x31)==0,"guest hour/minute load strobe sets battery-backed RTC");
   day.tick+=3*Bus::rtcRate;
   require(readRtc(0x31)==3,"loaded hardware clock runs forward");
   writeRtc(0x23,0x05,8);require(readRtc(0x33)==10,"ordinary alarm hour write does not change current time");


   std::ofstream(path)<<"junk";bool bad=false;try{w.loadClockState(path);}catch(const Stop&){bad=true;}require(bad,"bad clock state refused");std::filesystem::remove(path);
  }
  // Memory card through the controller registers and its DMA channel.
  for(bool readOnly:{true,false}){
   Image q(board(readOnly?"rh29":"nem4"));Bus b(q);b.bringup=true;
   Bytes disk(8u<<20);for(size_t i=0;i<disk.size();i++)disk[i]=uint8_t(i*7+i/512);
   b.card.insert(disk,readOnly);
   auto run=[&](){for(unsigned i=0;i<64&&std::min<uint64_t>(b.card.next(),b.nextDma?b.nextDma:~0ull)!=~0ull;i++){b.tick=std::max(b.tick+1,std::min<uint64_t>(b.card.next(),b.nextDma?b.nextDma:~0ull));b.syncMMC();b.syncDMA();}};
   auto cmd=[&](unsigned index,uint32_t arg,unsigned kind){b.write(0x0c12061c,4,index);b.write(0x0c120620,4,arg);b.write(0x0c120604,4,kind<<2|1);run();return b.read(0x0c120618,4);};
   auto word=[&](){return b.read(0x0c120620,4);};
   cmd(0,0,0);
   if(readOnly){require(cmd(1,0x80008000,2)&0x40,"QD slot silent without its regulator");b.write(0x0c150202,2,0x1000);cmd(0,0,0);}
   require(cmd(1,0x80008000,2)&0x100&&word()==0x80ff8000,"card operating conditions");
   cmd(2,0,3);uint8_t seen[16];for(unsigned i=0;i<4;i++){auto w=word();for(unsigned j=0;j<4;j++)seen[4*i+j]=uint8_t(w>>(24-8*j));}
   require(std::equal(seen,seen+16,b.card.cid.begin())&&seen[15]==uint8_t(MemoryCard::crc7(seen,15)<<1|1),"CID reaches the host in order");
   cmd(3,0x10000,1);word();cmd(7,0x10000,1);word();
   auto dma=[&](bool in,uint32_t mem){b.write(0x0c120304,4,1);b.write(0x0c120314,4,in?0x10120624:mem);b.write(0x0c120318,4,in?0:4);b.write(0x0c120320,4,in?mem:0x10120624);b.write(0x0c120324,4,in?4:0);b.write(0x0c12032c,4,511);b.write(0x0c120308,4,2);};
   b.write(0x0c120608,4,512);dma(true,0x0a001000);b.tick+=100000;b.syncDMA();
   require(b.dmaCompleted==0,"card DMA waits for its command");
   cmd(18,3*512,8);dma(true,0x0a001200);cmd(12,0,10);
   require(std::equal(disk.begin()+3*512,disk.begin()+5*512,b.ram.begin()+0x1000)&&b.dmaCompleted==2&&(b.timerPending()&64),"multiple block read by DMA");
   require(!(b.card.status&(MemoryCard::DataBusy|MemoryCard::CommandBusy)),"card returns to idle after stop");
   dma(false,0x0a001000);auto st=cmd(24,9*512,5);auto answer=word();
   if(readOnly)require((st&0x100)&&(answer&0x04000000)&&!b.card.changed&&b.card.contents==disk,"write protection");
   else require(b.card.changed&&std::equal(disk.begin()+3*512,disk.begin()+4*512,b.card.contents.begin()+9*512),"single block write by DMA");
   b.write(0x0c120308,4,0);
   cmd(17,uint32_t(disk.size()),8);require(word()&0x80000000,"read past the end refused");
   std::string own="1b534d30303030301012345678006a";uint8_t raw[15];for(unsigned i=0;i<15;i++)raw[i]=uint8_t(std::stoul(own.substr(2*i,2),nullptr,16));
   b.card.identify(own+hex32(uint8_t(MemoryCard::crc7(raw,15)<<1|1)).substr(8));
   require(std::equal(raw,raw+15,b.card.cid.begin()),"owner supplied CID");
   bool bad=false;try{b.card.identify(own+"00");}catch(const std::exception&){bad=true;}require(bad,"damaged CID refused");
  }
  {MemoryCard m;bool bad=false;try{m.insert(Bytes(1000),false);}catch(const std::exception&){bad=true;}require(bad,"impossible card size refused");}
  // QD hot-swap: an ejected card answers nothing; a reinserted one answers again.
  {
   Image q(board("rh29"));Bus b(q);b.bringup=true;b.write(0x0c150202,2,0x1000); // GENIO 12: slot powered
   Bytes disk(4u<<20);b.card.insert(disk,true);
   auto send=[&](unsigned idx,uint32_t arg,unsigned kind){b.write(0x0c12061c,4,idx);b.write(0x0c120620,4,arg);b.write(0x0c120604,4,kind<<2|1);for(unsigned i=0;i<8;i++){b.tick=std::max(b.tick+1,b.card.next());b.card.advance(b.tick);}return b.read(0x0c120618,4);};
   require(send(1,0x80008000,2)&0x100,"QD card answers when inserted");
   require(b.removeCard()&&!b.card.present(),"QD card can be removed at run time");
   require(send(1,0x80008000,2)&0x40,"removed card times out, as an empty slot");
   require(b.insertCard()&&b.card.present()&&(send(1,0x80008000,2)&0x100),"reinserted card answers again");
   require(b.removeCard(),"QD can be removed for host editing");
   MemoryCard updated; Bytes newDisk(4u<<20);newDisk[0]=0x5a;updated.insert(std::move(newDisk),true);
   auto oldClock=b.card.commandTicks;auto oldPowered=b.card.powered;auto oldCommands=b.card.commands;
   auto updatedCid=updated.cid;
   b.card.replaceMedia(std::move(updated));
   require(!b.card.inserted&&b.card.powered==oldPowered&&b.card.commandTicks==oldClock&&b.card.commands==oldCommands,"media replacement keeps slot and controller state");
   require(b.card.contents.front()==0x5a&&b.card.cid==updatedCid&&b.card.writeProtected,"media reload uses new contents and identity");
   require(b.insertCard()&&b.card.present()&&(send(1,0x80008000,2)&0x100),"reloaded card answers on physical reinsertion");
   Image c(board("nem4"));Bus n(c);n.bringup=true;n.card.insert(Bytes(4u<<20),true);
   require(!n.removeCard()&&n.card.present(),"NEM-4 cannot hot-swap; slot is under the battery");
  }
  // Selectable network, and the simulated cell as ENOS sees it.
  {
   NetworkProfile p;p.roam("226-10");
   require(p.roaming()&&p.cell.plmn()==std::array<uint8_t,3>{0x22,0xf6,0x01}&&p.imsi()=="001010123456789"&&p.label()=="ITERUM 001 01, roaming on 226 10","roaming on a visited network");
   p.roam("310 410");require(p.cell.plmn()==std::array<uint8_t,3>{0x13,0x00,0x14},"three digit network code");
   p=NetworkProfile();require(!p.roaming()&&p.label()=="ITERUM 001 01"&&p.imsi()=="001010123456789","home network by default");
   bool bad=false;try{p.roam("22x01");}catch(const std::exception&){bad=true;}require(bad,"bad network code refused");
   TestCell c;std::vector<std::pair<uint8_t,Bytes>> got;auto send=[&](uint8_t id,const Bytes& b){got.push_back({id,b});return true;};
   auto find=[&](uint8_t id,int kind)->const Bytes*{for(auto& g:got)if(g.first==id&&(kind<0||g.second[0]==kind))return &g.second;return nullptr;};
   uint64_t t=1000;c.powerOn(t);auto pass=[&](unsigned frames){got.clear();t+=frames*TestCell::frameTicks;c.run(t,send);};
   Bytes sync(4),serve(13),access(4),draw={0x00,0,5},up(27);
   sync[3]=7;c.command(0x56,sync.data(),4,t,send);pass(60);require(find(0x80,0x40)&&((*find(0x80,0x40))[2]&1),"no cell on another carrier");
   sync[3]=0;c.command(0x56,sync.data(),4,t,send);pass(60);require(find(0x80,0x40)&&!((*find(0x80,0x40))[2]&1),"cell found");
   serve[8]=0x60;serve[12]=0x40;got.clear();c.command(0x02,serve.data(),13,t,send);require(find(0x89,-1)&&(*find(0x89,-1))[0]==1,"serving cell confirmed");
   pass(51*8);bool lai=false;for(auto& g:got)if(g.first==0x80&&g.second[0]==0x50&&g.second[12]==0x1b)lai=g.second[15]==0&&g.second[16]==0xf1&&g.second[17]==0x10;require(lai&&find(0xa0,-1),"cell broadcasts its identity and level");
   c.command(0x1f,draw.data(),3,t,send);c.command(0x0c,access.data(),4,t,send);pass(60);
   const Bytes* ref=find(0x84,-1);bool answered=false;for(auto& g:got)if(g.first==0x80&&g.second[0]==0x60&&g.second[12]==0x3f)answered=ref&&g.second[17]==(*ref)[0];require(answered,"assignment answers the access burst");
   serve[8]=0x80;c.command(0x02,serve.data(),13,t,send);
   up[1]=0x80;up[4]=1;up[5]=0x3f;up[6]=2<<2|1;up[7]=5;up[8]=8;c.command(0x1b,up.data(),27,t,send);pass(110);
   bool ua=false,accept=false;for(auto& g:got)if(g.first==0x80&&g.second[0]==0x80){ua|=g.second[11]==0x73;accept|=g.second[13]==5&&g.second[14]==2;}require(ua&&accept&&c.registrations==1,"location update accepted");
  }
  // ---- audio: synthesizer + DevSound/tone decode ----
  {
   auto mag=[](int16_t x){return x<0?-int(x):int(x);};
   int16_t buf[8192];
   // A 1000 Hz tone (4000 quarter-Hz) at full scale: non-silent, ~1000 Hz.
   PhoneAudio a;a.run(0);a.setTone(0,true,0x7fff,4000,0);
   a.run(PhoneAudio::mcuHz/10); // 0.1 s
   int got=a.take(buf,8192);
   require(got>4000&&got<5200,"tone: ~4800 samples for 0.1 s");
   long long energy=0;int zc=0;for(int i=0;i<got;i++){energy+=mag(buf[i]);if(i&&((buf[i-1]<0)!=(buf[i]<0)))zc++;}
   require(got&&energy/got>5000,"tone: audible");
   require(zc>150&&zc<260,"tone: frequency near 1000 Hz"); // ~200 crossings/0.1 s
   // on=0 is exact silence.
   PhoneAudio q;q.run(0);q.setTone(0,false,0,0,0);q.run(PhoneAudio::mcuHz/100);
   int g2=q.take(buf,8192);bool silent=true;for(int i=0;i<g2;i++)if(buf[i])silent=false;
   require(g2>0&&silent,"silence is exactly zero");
   // DevSound open/start/data streams the guest samples and acknowledges.
   PhoneAudio d;d.run(0);
   std::vector<Bytes> replies;auto send=[&](const Bytes& f){replies.push_back(f);};
   auto readConst=[](uint32_t)->uint16_t{return 4000;};
   d.devSound(0,{0x12,0,0x7c,0xe8,0,12,1,2,0,0x20,0,0,0,0,0,0,0,0x40},readConst,send); // OPEN, buffer 0x40
   d.setVolume(9,1);                                                                    // full volume (fine set, top level)
   d.devSound(0,{0x12,0,0x7c,0xe8,0,8,1,2,0,0x23,0,0,0,64},readConst,send);            // START, 64 samples
   require(d.streamRunning,"devsound: running after start");
   require(!replies.empty(),"devsound: start acknowledged");
   d.devSound(0,{0x12,0,0x7c,0xe8,0,8,1,2,0,0x27,0,0,0,64},readConst,send);            // DATA
   d.run(PhoneAudio::mcuHz/100);
   int g3=d.take(buf,8192);bool heard=false;for(int i=0;i<g3;i++)if(buf[i])heard=true;
   require(g3>0&&heard,"devsound: guest samples stream out");
  }
  // ---- SIM/home identity and the firmware's test-SIM gate ----
  {
   auto& net=NetworkProfile::current();
   net.identity("001 02");
   require(net.isTestAccepted(),"001-02 is within the test-SIM gate");
   require(net.imsi().substr(0,5)=="00102","IMSI follows the set identity");
   net.identity("001 09");require(net.isTestAccepted(),"001-09 within the gate");
   net.identity("001 10");require(!net.isTestAccepted(),"001-10 outside the gate (MNC>=10)");
   net.identity("226 10");require(!net.isTestAccepted(),"226-10 outside the gate (MCC!=001)");
   net.identity("001 01");require(net.isTestAccepted(),"default test identity restored");
  }
  // ---- ARM920T per-instruction cycle timing ----
  {
   Image ti(board("nem4"));Bus tb(ti);CPU tc(tb);tc.cycleTiming=true;
   // Isolate instruction cost from memory-system stalls (tested separately).
   tc.memLineFill=tc.memUncached=tc.memDevice=0;
   const uint32_t data=0x0a002000;for(unsigned j=0;j<4;j++)tb.write(data+4*j,4,0x1000+j);
   auto cost=[&](uint32_t pc)->unsigned{uint64_t b=tc.retired;tc.r[15]=pc;tc.step();return unsigned(tc.retired-b);};
   put(ti,0x400,0xe3a00001);require(cost(0x400)==1,"timing: data-processing op costs 1 cycle");
   put(ti,0x404,0xea000020);require(cost(0x404)==3,"timing: taken branch costs 3 cycles (pipeline refill)");
   put(ti,0x408,0xeb000020);require(cost(0x408)==3,"timing: BL costs 3 cycles");
   tc.cpsr&=~(1u<<30);put(ti,0x40c,0x0a000020);require(cost(0x40c)==1,"timing: untaken branch costs 1 cycle");
   tc.r[0]=data;put(ti,0x410,0xe5901000);require(cost(0x410)==1,"timing: LDR costs 1 cycle");
   put(ti,0x414,0xe5801000);require(cost(0x414)==1,"timing: STR costs 1 cycle");
   tc.r[0]=data;put(ti,0x418,0xe890001e);require(cost(0x418)==4,"timing: LDM of 4 registers costs 4 cycles");
   tc.r[0]=data;put(ti,0x41c,0xe880001e);require(cost(0x41c)==4,"timing: STM of 4 registers costs 4 cycles");
   tc.r[1]=7;tc.r[2]=5;put(ti,0x420,0xe0030291);require(cost(0x420)==2,"timing: MUL by small operand costs 2 cycles");
   tc.r[2]=0x12345678;require(cost(0x420)==5,"timing: MUL by full 32-bit operand costs 5 cycles");
   tc.r[0]=data;put(ti,0x424,0xe1001092);require(cost(0x424)==2,"timing: SWP (read+write) costs 2 cycles");
   // A load into PC is a transfer plus a pipeline refill.
   tb.write(data,4,0x480);tc.r[0]=data;put(ti,0x428,0xe590f000);require(cost(0x428)==3,"timing: LDR into PC costs 3 cycles");
   // With the flat model the same stream advances one cycle per instruction.
   CPU fc(tb);fc.cycleTiming=false;fc.r[0]=data;
   auto flat=[&](uint32_t pc)->unsigned{uint64_t b=fc.retired;fc.r[15]=pc;fc.step();return unsigned(fc.retired-b);};
   require(flat(0x404)==1&&flat(0x418)==1,"timing: flat model keeps 1 cycle per instruction");
  }
  // ---- ARM920T cache model (hit/miss/eviction) ----
  {
   CPU::CacheModel cm;cm.reset();
   const uint32_t A=0x00010000;
   require(cm.access(A)==false,"cache: cold line misses");
   require(cm.access(A)==true,"cache: resident line hits");
   require(cm.access(A+4)==true,"cache: same 32-byte line hits");
   require(cm.access(A+32)==false,"cache: next line misses");
   cm.reset();
   // Lines 256 bytes apart share a set (index = (addr>>5)&7); fill all 64 ways.
   for(unsigned k=0;k<64;k++)require(cm.access(k*256)==false,"cache: filling a cold way misses");
   require(cm.access(0)==true,"cache: first way still resident after 64 fills");
   require(cm.access(64*256)==false,"cache: 65th line into a full set misses");
   require(cm.access(0)==false,"cache: round-robin evicted the oldest way");
   cm.reset();cm.access(A);cm.invalidateLine(A);
   require(cm.access(A)==false,"cache: invalidated line misses again");
  }
  // ---- memory-system wait states (MMU off => uncacheable) ----
  {
   Image mi(board("nem4"));Bus mb(mi);CPU mc(mb);mc.cycleTiming=true;
   mc.memLineFill=16;mc.memUncached=8;mc.memDevice=3;
   require(mb.deviceAt(0x0a003000)==false,"mem: SDRAM is not a peripheral");
   require(mb.deviceAt(0x08000000)==true,"mem: an MMIO address is a peripheral");
   const uint32_t md=0x0a003000;mc.r[0]=md;
   auto one=[&](uint32_t pc)->unsigned{mc.lastFetchBlk=0xffffffffu;uint64_t b=mc.retired;mc.r[15]=pc;mc.step();return unsigned(mc.retired-b);};
   // one() clears the fetch-stream history, so each fetch below is a fresh block.
   put(mi,0x500,0xe5901000);mc.r[0]=md;require(one(0x500)==1+8+8,"mem: MMU-off LDR to memory pays the uncached memory latency twice");
   put(mi,0x540,0xe5801000);mc.r[0]=md;require(one(0x540)==1+8+8,"mem: MMU-off STR to memory pays fetch and write");
   put(mi,0x580,0xe1a01002);require(one(0x580)==1+8,"mem: MMU-off data op pays only the uncached fetch");
   // Sequential fetch inside one 32-byte block streams: only the first word pays.
   put(mi,0x5a0,0xe1a01002);put(mi,0x5a4,0xe1a01002);
   mc.lastFetchBlk=0xffffffffu;uint64_t b0=mc.retired;mc.r[15]=0x5a0;mc.step();require(unsigned(mc.retired-b0)==1+8,"mem: first fetch of a block pays the latency");
   b0=mc.retired;mc.r[15]=0x5a4;mc.step();require(unsigned(mc.retired-b0)==1,"mem: sequential fetch in the same block streams free");
   // ---- TLB-miss page-table walk cost ----
   CPU wc(mb);wc.cacheTranslations=true;wc.cycleTiming=true;wc.cpControl=1;wc.ttbr=0x0a004000;wc.dacr=3;wc.memWalk=4;
   mb.write(0x0a004800,4,0x0a200c02);                       // section descriptor for VA 0x20000000
   wc.stepMemCycles=0;wc.translateCached(0x20000000,false,true);require(wc.stepMemCycles==4,"mem: TLB miss on a section walk reads one descriptor");
   wc.stepMemCycles=0;wc.translateCached(0x20000000,false,true);require(wc.stepMemCycles==0,"mem: TLB hit does no page walk");
   mb.write(0x0a004c00,4,0x0a005001);mb.write(0x0a005000,4,0x0a300002); // coarse L1 + small-page L2 for VA 0x30000000
   wc.stepMemCycles=0;wc.translateCached(0x30000000,false,false);require(wc.stepMemCycles==8,"mem: TLB miss on a two-level walk reads two descriptors");
  }
  // ---- M9.11: exact CPU/board clock separation and live OC switching ----
  const unsigned beforeOC=checks;
  {
   Image oi(board("nem4"));Bus ob(oi);
   // Every supported multiplier: whole ticks and exact sub-tick carry across
   // x1 and back, including non-power-of-two divisors and x64.
   for(uint32_t k=1;k<=CPU::maxOverclock;++k){
    CPU oc(ob);oc.setOverclock(k);oc.retired=10ull*k+k-1;
    require(oc.boardTime()==10,"OC: per-factor board tick conversion");
    oc.setOverclock(1);require(oc.boardTime()==10,"OC: live x1 preserves board time");
    oc.retired+=7;require(oc.boardTime()==17,"OC: x1 advances at nominal rate");
    oc.setOverclock(k);++oc.retired;
    require(oc.boardTime()==18,"OC: exact fractional phase after switching");
   }
   CPU oc(ob);oc.setOverclock(3);oc.retired=1;oc.setOverclock(6);oc.retired+=4;
   require(oc.boardTime()==1,"OC: 1/3 plus 4/6 is exactly one board tick");
   oc.setOverclock(7);oc.retired+=3;oc.setOverclock(42);oc.retired+=24;
   require(oc.boardTime()==2,"OC: exact mixed-factor phase");
   oc.setOverclock(3);oc.retired+=104000000ull*3;const auto prior=oc.boardTime();
   oc.setOverclock(1);require(oc.boardTime()==prior,"OC: live change does not rewind RTC");
   oc.retired+=104000000;require(oc.boardTime()==prior+104000000,"OC: returning to stock retains elapsed time");
   for(auto invalid:{0u,65u,0xffffffffu}){
    bool bad=false;try{oc.setOverclock(invalid);}catch(const std::invalid_argument&){bad=true;}
    require(bad&&oc.overclock()==1,"OC: invalid multiplier rejected without state change");
   }
  }
  // A real flat ARM loop exercises the scheduler at stock and x3. The device
  // state must be equal when the two CPUs reach the same board tick.
  for(uint32_t factor:{1u,3u,6u}){
   Image oi(board("nem4"));Bus ob(oi);CPU oc(ob);
   put(oi,0,0xeafffffe);oc.cycleTiming=false;ob.bringup=true;oc.setOverclock(factor);
   ob.keypad.press(Key::Select,10,5);
   ob.watchdogEnd=10000000;
   ob.timers[0].mode=2;ob.timers[0].counter=4;ob.timers[0].reload=4;
   ob.card.write(7,1,0);ob.card.write(1,9,0);
   ob.bluetooth.resetAt=33;
   ob.sim.power(0x43,0,ob.groupPending[0]);
   ob.audio.fitted=true;ob.audio.power(true,0);
   ob.mdi.release(0);
   ob.write(0x0a000000,4,0x0abc0123);ob.write(0x0c121200,4,0x89240000);
   ob.write(0x0c120344,4,1); // the channel takes nothing until it is enabled
   ob.write(0x0c120354,4,0x0a000000);ob.write(0x0c120358,4,4);
   ob.write(0x0c120360,4,0x10121208);ob.write(0x0c120364,4,0);
   ob.write(0x0c12036c,4,0);ob.write(0x0c120348,4,2);
   ob.rescheduleBoard();
   auto reach=[&](uint64_t boardTick){
    uint64_t target=boardTick*factor;
    require(oc.retired<=target,"OC: forward-only test schedule");
    oc.run(target-oc.retired+1);
    require(ob.tick==boardTick,"OC: CPU step uses the board clock");
   };
   reach(10);require(ob.keypad.held&keyBit(Key::Select),"OC: key edge at same board tick");
   reach(15);require(!(ob.keypad.held&keyBit(Key::Select)),"OC: key duration unchanged");
      reach(19);require(!(ob.timerPending()&1),"OC: hardware timer not early");
   reach(20);require(ob.timerPending()&1,"OC: timer IRQ at nominal deadline");
   reach(32);require(ob.bluetooth.resetAt==33,"OC: Bluetooth not early");require(ob.dmaCompleted==0,"OC: DMA not early");
   reach(33);require(ob.bluetooth.resetAt==0,"OC: Bluetooth completion at nominal deadline");
   require(ob.dmaCompleted==1&&ob.panel.pixels[0]==0x123&&ob.panel.pixels[1]==0xabc,"OC: DMA at measured deadline");
   reach(1319);require(ob.card.status&MemoryCard::CommandBusy,"OC: MMC command still busy");
   reach(1320);require(ob.card.status&MemoryCard::TimedOut,"OC: MMC command timeout at nominal deadline");
   reach(SIMUART::charTicks-1);require(ob.sim.rxBytes==0,"OC: SIM UART not early");
   reach(SIMUART::charTicks);require(ob.sim.rxBytes==1,"OC: SIM UART byte deadline unchanged");
   require(ob.mdi.sound.synth.at==SIMUART::charTicks&&ob.mdi.sound.synth.out.n==SIMUART::charTicks*48000/104000000,"OC: PCM samples follow board time exactly");
   // Jump forward monotonically for long intervals rather than run millions of
   // loop iterations just to reach the same already-tested scheduler.
   oc.retired=AudioDSP::bootTicks*factor;oc.step();
   require(ob.audio.readyAt==0&&ob.audio.framesOut>0,"OC: audio DSP starts on nominal board clock");
   require(ob.mdi.sound.synth.at<=ob.tick,"OC: PCM synthesizer uses board time");
   require(ob.mdi.sound.synth.out.n<1000,"OC: PCM output not multiplied by CPU OC");
   oc.retired=104000000ull*factor;ob.watchdogEnd=104000010;ob.rescheduleBoard();oc.step();
   ob.syncFrame();require(ob.frameNumber==204 && ob.frameCounter==31,"OC: 32768 Hz frame counter retains stock rate");
   auto path=(std::filesystem::temp_directory_path()/("iterum_oc_clock_"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()))).string();
   ob.rtcBase=100;ob.saveClockState(path);std::ifstream f(path);std::string tag;uint64_t seconds=0;f>>tag>>seconds;f.close();std::filesystem::remove(path);
   require(tag=="ITUEM2"&&seconds==101,"OC: saved RTC advances one second per nominal board second");
   auto old=oc.boardTime();oc.setOverclock(1);require(oc.boardTime()==old,"OC: live return to stock retains time");
   auto until=ob.watchdogEnd-oc.boardTime();oc.run(until);
   bool expired=false;try{oc.step();}catch(const PowerOff&){expired=true;}
   require(expired,"OC: watchdog deadline survives live clock change");
  }
  {
   Image oi(board("nem4"));Bus expanded(oi,32);
   require(expanded.ram.size()==32u*1048576u,"OC: 32 MiB SDRAM mapping");
   expanded.write(0x0bfffffc,4,0x12345678);
   require(expanded.read(0x0bfffffc,4)==0x12345678,"OC: final expanded RAM word accessible");
   require(!expanded.hostPage(0x0c000000,true)&&expanded.deviceAt(0x0c000000),"OC: RAM cannot hide ASIC aperture");
   expanded.bringup=true;expanded.write(0x0c004000,4,0xabcdefab);
   require(expanded.read(0x0c004000,4)==0xabcdefab&&expanded.internal[0]==0xab,"OC: NEM-4 on-chip SRAM independent of expanded SDRAM");
   for(auto invalid:{0u,15u,33u,256u}){
    bool bad=false;try{Bus rejected(oi,invalid);}catch(const std::invalid_argument&){bad=true;}
    require(bad,"OC: unsafe SDRAM capacity refused");
   }
  }
  std::cout<<checks-beforeOC<<" OC and expanded SDRAM checks passed\n";
  // M9.12 IMEI check-digit normalization and security ABI.
  const auto beforeImei=checks;
  require(normalizeImei("49015420323751")=="490154203237518","IMEI known Luhn example");
  require(normalizeImei("490154203237518")=="490154203237518","IMEI valid 15 digits retained");
  require(normalizeImei("490154203237519")=="490154203237518","incorrect supplied last digit corrected");
  require(normalizeImei("49-015420-323751-9")=="490154203237518","common display separators accepted");
  require(normalizeImei("00000000000000")=="000000000000000","leading zeros retained");
  require(normalizeImei("99999999999999")=="999999999999994","all-nine check digit");
  require(imeiSecurityRecord("35152100000000")==std::array<uint8_t,8>{0x3a,0x15,0x25,0x01,0x00,0x00,0x00,0xf0},"default security record ABI unchanged");
  require(imeiSecurityRecord("49015420323751")==imeiSecurityRecord("490154203237519"),"checksum not stored in raw device identity");
  require(imeiSecurityRecord("49015420323751")==std::array<uint8_t,8>{0x4a,0x09,0x51,0x24,0x30,0x32,0x57,0xf1},"custom security record nibble encoding");
  for(const char* invalid:{"","123","1234567890123","1234567890123456","4901542032375A","49015420323751/8","+490154203237518"}){
   bool bad=false;try{normalizeImei(invalid);}catch(const std::invalid_argument&){bad=true;}
   require(bad,"malformed IMEI rejected");
  }
  // Verify normalized full values independently by summing right-to-left.
  for(unsigned k=0;k<100;++k){
   auto base="35152100"+std::to_string(100000+k);auto full=normalizeImei(base);
   unsigned sum=0;bool dbl=false;
   for(auto i=full.rbegin();i!=full.rend();++i){
    unsigned d=unsigned(*i-'0');if(dbl){d*=2;d=d/10+d%10;}sum+=d;dbl=!dbl;
   }
   require(full.size()==15&&full.substr(0,14)==base&&sum%10==0,"generated IMEI Luhn verification");
  }
  std::cout<<checks-beforeImei<<" IMEI checksum and encoding checks passed\n";
  { // Timers and memory DMA as measured on a phone.
   Image q(board("nem4"));Bus b(q);b.bringup=true;
   b.write(0x0c120a48,4,1);require(b.read(0x0c120a48,4)==1,"mode 0: writing 1 sets the flag");
   b.write(0x0c120a48,4,0);require(b.read(0x0c120a48,4)==1,"mode 0: writing 0 does nothing");
   b.write(0x0c120a44,4,1);require(b.read(0x0c120a48,4)==0,"starting mode 1 clears it");
   b.write(0x0c120a48,4,1);require(b.read(0x0c120a48,4)==0,"mode 1 ignores it");
   for(unsigned i=0;i<8;i++)b.write(0x0a002000+4*i,4,0x1000+i);
   auto copy=[&](unsigned width,uint32_t step,uint32_t to,uint32_t units){b.write(0x0c120384,4,1);b.write(0x0c120394,4,0x0a002000);b.write(0x0c1203a0,4,to);b.write(0x0c120398,4,step);b.write(0x0c1203a4,4,step);b.write(0x0c12039c,4,width);b.write(0x0c1203a8,4,width);b.write(0x0c1203ac,4,units-1);b.write(0x0c120388,4,1);};
   copy(32,4,0x0a003000,8);b.tick+=700;b.syncDMA();require(b.read(0x0a003000,4)==0,"memory copy takes its time");
   b.tick+=900;b.syncDMA();bool same=true;for(unsigned i=0;i<8;i++)same&=b.read(0x0a003000+4*i,4)==0x1000+i;
   require(same&&b.read(0x0c120394,4)==0x0a002020&&b.read(0x0c1203a0,4)==0x0a003020&&b.read(0x0c1203ac,4)==0xfffff&&b.read(0x0c120388,4)==0,"memory copy and its registers");
   // A word program keeps its bank busy; the others stay readable.
   auto program=[&](uint32_t a,uint16_t v){b.write(0x02000aaa,2,0xaa);b.write(0x02000554,2,0x55);b.write(0x02000aaa,2,0xa0);b.write(a,2,v);};
   auto before=b.read(0x02000000,2);program(0x02400100,0x1234);
   auto s1=b.read(0x02400000,2),s2=b.read(0x02400000,2);require((s1^s2)==0x40&&(s1&0x80)==0x80,"programming status");
   require(b.read(0x02000000,2)==before,"another bank stays readable");
   b.tick+=Bus::programTicks;require(b.read(0x02400100,2)==(0x1234&0xffff)||b.read(0x02400100,2)==0,"programmed word");
   require(b.read(0x02400100,2)==b.read(0x02400100,2),"no toggling once done");
  }
  { // Aborts leave registers alone; alignment and undefined instructions.
   Image q(board("nem4"));Bus b(q);b.bringup=true;CPU p(b);
   p.ttbr=0x0a004000;p.dacr=1;b.write(0x0a004000,4,0x0a000c02);b.write(0x0a004000+4,4,0);b.write(0x0a004000+0x0a0*4,4,0x0a000c02);p.cpControl=1;
   auto at=[&](uint32_t a,uint32_t w){b.write(0x0a000000+a,4,w);};
   at(0x100,0xe8b0000f); // LDMIA r0!,{r0-r3} across the end of the mapping
   p.setStatus(0xd3);p.r[15]=0x100;p.r[0]=0x000ffff8;p.r[1]=11;p.r[2]=22;p.r[3]=33;p.step();
   require(p.r[15]==0x10&&p.r[14]==0x108&&(p.cpsr&31)==0x17&&p.r[0]==0x000ffff8&&p.r[1]==11&&p.r[2]==22,"LDM abort restores the base and the rest");
   p.setStatus(0xf3);p.r[15]=0x200;p.r[13]=0x00100000+8;p.r[0]=1;at(0x200,0xb407);p.step(); // PUSH {r0-r2} from an unmapped page
   p.setStatus((p.spsr()&~0x20u));require(p.r[13]==0x00100008,"PUSH abort keeps SP");
   at(0x300,0xe5901000);at(0x800,0x44332211);p.setStatus(0xd3);
   p.cpControl=1;p.r[15]=0x300;p.r[0]=0x801;p.step();require(p.r[1]==0x11443322,"unaligned LDR rotates with checking off");
   p.cpControl=3;p.r[15]=0x300;p.r[0]=0x801;p.r[1]=5;p.step();require((p.cpsr&31)==0x17&&p.r[1]==5&&p.far==0x801&&(p.fsr&15)==1,"unaligned LDR aborts with checking on");
   at(0x400,0xe16f1f10); // CLZ, not in ARMv4T
   p.setStatus(0x10);p.r[15]=0x400;p.step();require(p.r[15]==4&&(p.cpsr&31)==0x1b&&p.r[14]==0x404&&p.undefinedEntries==1,"undefined instruction in user code");
   // LDRT is checked as user code: AP 1 lets only privileged code in.
   b.write(0x0a004000+0x0b0*4,4,0x0a000402);p.setStatus(0xd3);p.cpControl=3;at(0x500,0xe4b01000);at(0x504,0xe5901000);
   p.r[15]=0x504;p.r[0]=0x0b000800;p.step();require(p.r[1]==0x44332211,"privileged load allowed");
   p.r[15]=0x500;p.r[0]=0x0b000800;p.step();require((p.cpsr&31)==0x17&&(p.fsr&15)==13,"LDRT checked as user");
  }
  { // Costs, by the method of the phone's own measurements: the difference
    // between two loop bodies, against ngage-emu docs/HARDWARE.md.
   auto time=[&](std::vector<uint32_t> body,unsigned copies,bool thumbCode=false,uint32_t r1=0x0a010000){
    Image q(board("nem4"));Bus b(q);b.bringup=true;CPU p(b);p.cacheTranslations=true;p.measured=true;
    p.ttbr=0x0a004000;p.dacr=1;
    b.write(0x0a004000+0x0a0*4,4,0x0a000c0e);b.write(0x0a004000+0x0a1*4,4,0x0a100c02);b.write(0x0a004000+0x0c0*4,4,0x0c000c02);b.write(0x0a004000+0x0c1*4,4,0x0c100c02);
    uint32_t a=0x0a020000;const uint32_t start=a;
    for(unsigned k=0;k<copies;k++)for(auto w:body){b.write(a,thumbCode?2:4,w);a+=thumbCode?2:4;}
    if(thumbCode){b.write(a,2,0x3f01);a+=2;int off=(int(start)-int(a)-4)/2;b.write(a,2,0xe000|(uint32_t(off)&2047));}
    else{b.write(a,4,0xe2577001);a+=4;b.write(a,4,0x1a000000|((uint32_t(int(start)-int(a)-8)>>2)&0xffffff));}
    p.cpControl=0x1005;p.setStatus(thumbCode?0xf3:0xd3);p.r[15]=start;p.r[1]=r1;p.r[2]=0x7f;p.r[5]=0x0a018000;p.r[7]=1000000;p.r[13]=0x0a01c000;
    auto passes=[&](unsigned n){for(unsigned k=0;k<n;k++){do p.step();while(p.r[15]!=start);}};
    passes(200);uint64_t from=p.retired;passes(200);return double(p.retired-from)/200;
   };
   const uint32_t nop=0xe1a00000,tnop=0x46c0;
   const double base=time({nop},32),tbase=time({tnop},32,true);
   require(base==36,"a loop of 32 NOPs takes 36 cycles");
   auto cost=[&](std::vector<uint32_t> v,uint32_t r1=0x0a010000){return (time(v,32,false,r1)-4)/32;};
   auto near=[&](double got,double want,double by,const char* what){if(!(got>=want-by&&got<=want+by)){std::cerr<<what<<": "<<got<<" want "<<want<<"\n";}require(got>=want-by&&got<=want+by,what);};
   near(cost({0xe0833211}),2,0,"register-specified shift");
   near(cost({0xe5913000}),1,0.01,"LDR hit");
   near(cost({0xe5913000,0xe2833001}),3,0.01,"LDR and its use");
   near(cost({0xe5d13000,0xe2833001}),4,0.01,"LDRB and its use");
   near(cost({0xe5d13000,nop,0xe2833001}),4,0.01,"LDRB, a NOP, its use");
   near(cost({0xe8910078}),4,0.01,"LDM of four");
   near(cost({0xe8910008}),2,0.01,"LDM of one");
   near(cost({0xe1013092}),2,0.01,"SWP");
   near(cost({0xe0030292}),3,0.01,"MUL, one step");
   near(cost({0xe0040191}),6,0.01,"MUL, four steps");
   near(cost({0xe0843191}),7,0.01,"UMULL, four steps");
   near(cost({0xe10f3000}),1,0,"MRS");near(cost({0xe128f002}),1,0,"MSR flags");
   near(cost({0xe5813000,0xe5914000}),3,0.01,"a load right after a store");
   near(cost({0xe5913000},0x0a100000),14,0.3,"uncached SDRAM word");
   near(cost({0xe1d130b0},0x0a100000),13,0.3,"uncached SDRAM halfword");
   near(cost({0xe5913000},0x0c004000),36,0.3,"on-chip RAM load");
   near(cost({0xe5813000},0x0c004000),32,0.4,"on-chip RAM store");
   near(cost({0xe5913000},0x0c120a00),32,0.3,"timer load");
   near(cost({0xe5913000},0x0c148000),52,0.3,"DPLL load");
   near(cost({0xe5913000,0xe2811010},0x0a010000)-1,21.2,1.0,"D-cache fill from SDRAM");
   near((time({0x680b},32,true)-tbase)/32+1,1,0.01,"Thumb LDR hit");
   near((time({0x5e8b,0x3301},16,true)-tbase)/16+2,4,0.01,"Thumb LDRSH and its use");
   near((time({0xb402,0xbc02},8,true)-tbase)/8+4,5,1.01,"Thumb PUSH and POP of one");
  }
  { // TLB replacement: one on from the last flush, free-running after entry 63.
   MemoryTiming::TLB e;e.flush();bool order=true;for(unsigned i=0;i<64;i++)order&=e.take(i<<20,1u<<20,1000+i)==i;
   require(order&&e.find(5<<20|77)==5&&e.find(64u<<20)==-1,"TLB fills in order");
   require(e.take(100u<<20,1u<<20,1063+84)==20,"TLB victim then follows the clock");
   e.flush();require(e.find(5<<20)==-1&&e.take(0,4096,9)==0&&e.find(4096)==-1,"TLB flush");
  }
  { // Two sources that deliver unevenly mix without a gap or a stray zero.
   AudioMixer m(2);uint64_t now=0;std::vector<int16_t> one(400,1000),two(400,500);
   for(unsigned k=0;k<200;k++){
    now+=520000; // 5 ms: 240 samples
    m.add(0,one.data(),240);int n=int(k%2?239:241);m.add(1,two.data(),n);m.run(now);
   }
   require(m.pcm.size()==48000&&m.made==48000,"mixer follows guest time");
   size_t first=0;while(first<m.pcm.size()&&m.pcm[first]!=1500)first++;
   bool steady=first<1500;for(size_t k=first;k<m.pcm.size();k++)steady&=m.pcm[k]==1500;
   require(steady,"mixer has no gaps between uneven sources");
   for(unsigned k=0;k<4;k++){now+=520000;m.add(0,one.data(),240);m.run(now);}
   require(m.pcm.back()==1000,"a source that ends goes silent");
  }
  { // A source that begins in the middle of a long run keeps its lead too.
   AudioMixer m(2);uint64_t now=0;std::vector<int16_t> v(8000,700);bool clean=true;
   for(unsigned k=0;k<20;k++){now+=16000000;int n=k?(k%2?7383:7386):3000;m.add(1,v.data(),n);m.run(now);}
   size_t first=0;while(first<m.pcm.size()&&!m.pcm[first])first++;
   for(size_t k=first;k<m.pcm.size();k++)clean&=m.pcm[k]==700;
   require(first>3000&&first<8000&&clean,"mixer keeps its lead whenever a source starts");
  }
  { // IT CELL on the air, as the cellular DSP's own program meets it.
   TestCell c;c.powerOn(0);Bytes b;
   require(c.airBlock(2,0,b)&&b.size()==23&&b[2]==0x19,"broadcast block on timeslot 0");
   require(!c.airBlock(3,0,b)&&!c.airBlock(2,2,b),"nothing between the blocks");
   c.airAccess(1000,0x0b);unsigned assigned=0;
   for(uint32_t f=1003;f<1105;f++)if(c.airBlock(f,0,b)&&b[2]==0x3f){assigned++;require(b[7]==0x0b&&b[8]==uint8_t(1000/1326%32<<3|1000%51>>3)&&b[9]==uint8_t((1000%51&7)<<5|1000%26),"assignment carries the request reference");}
   require(assigned==1,"one assignment for one access burst");
   require(c.airUplinkBurst(1020+15,1)==0&&c.airUplinkBurst(1020+18,1)==3&&c.airUplinkBurst(1020+19,1)==-1&&c.airUplinkBurst(1020+15,0)==-1,"uplink signalling bursts");
   uint8_t sabm[23]={1,0x3f,0x0d,5,0x24,0x31};c.airUplink(sabm);unsigned acks=0,slow=0;
   for(uint32_t f=1224;f<1224+204;f++)if(c.airBlock(f,1,b)){if(f%102==32){slow++;require(b.size()==23&&b[5]==6&&(b[6]==0x1d||b[6]==0x1e),"slow channel system information");}else acks+=b[1]==0x73;}
   require(acks==1&&slow==2,"link set up over the air");
   RadioFront front{};front.reg[8]=uint16_t(9350/64<<7|9350%64);front.reg[13]=0x4600;
   require(RadioPath::tunedKHz(front)==935000&&RadioPath::gain(front)==96,"radio chip registers");
  }
  { // The slot as the audio DSP's MMC controller reaches it.
   MemoryCard m;Bytes image(8u<<20);image[1024]=0x5a;m.insert(image,true);uint8_t r[17],data[4]{};
   require(m.otherHostCommand(0,0,r,0)==0&&m.otherHostCommand(1,0x300000,r,0)==6&&r[0]==0x3f&&r[5]==0xff,"DSP card start-up");
   require(m.otherHostCommand(2,0,r,0)==17&&r[0]==0x3f&&std::equal(m.cid.begin(),m.cid.end(),r+1),"DSP reads the CID");
   require(m.otherHostCommand(3,0x20000,r,0)==6&&m.otherHostCommand(7,0x20000,r,0)==6&&m.otherHostCommand(17,1024,r,0)==6&&r[5]==uint8_t(MemoryCard::crc7(r,5)<<1|1),"DSP selects and reads");
   require(m.otherHostRead(data,4)==4&&data[0]==0x5a&&!(m.status&MemoryCard::DataBusy),"DSP block data leaves the MCU controller idle");
   require(m.otherHostCommand(24,0,r,0)==0,"DSP writes are refused");
  }
  { // The module's settings as its own firmware, V 4.06, tells them.
   Bluetooth bt;uint16_t irq=0;uint64_t t=100;bt.write(6,1,t,irq);t+=300000;bt.write(10,0x8000,t,irq);t+=200000;bt.advance(t,irq);bt.read(8,t,irq);
   auto ask=[&](Bytes c){Bytes d={1,0,c[0],c[1],uint8_t(c.size()-2)};d.insert(d.end(),c.begin()+2,c.end());const auto n=unsigned(d.size());if(n&1)d.push_back(0);
    bt.write(8,uint16_t(0x8000|n),t,irq);for(size_t k=0;k<d.size();k+=2)bt.write(0,uint16_t(d[k]<<8|d[k+1]),t,irq);
    bt.write(8,uint16_t(0xc000|n),t,irq);bt.read(8,t,irq);const unsigned m=bt.read(1,t,irq);Bytes r;while(r.size()<m){auto v=bt.read(0,t,irq);r.push_back(uint8_t(v>>8));r.push_back(uint8_t(v));}r.resize(m);return r;};
   const std::pair<Bytes,Bytes> known[]={
    {{0x23,0x0c},{4,0,0x0e,7,1,0x23,0x0c,0,4,2,0x50}},{{0x24,0x0c,4,2,0},{4,0,0x0e,4,1,0x24,0x0c,0}},{{0x23,0x0c},{4,0,0x0e,7,1,0x23,0x0c,0,4,2,0}},
    {{0x38,0x0c},{4,0,0x0e,5,1,0x38,0x0c,0,1}},{{0x39,0x0c},{4,0,0x0e,8,1,0x39,0x0c,0,1,0x33,0x8b,0x9e}},{{0x15,0x0c},{4,0,0x0e,6,1,0x15,0x0c,0,0xa0,0x1f}},
    {{0x19,0x0c},{4,0,0x0e,5,1,0x19,0x0c,0,0}},{{0x1a,0x0c,3},{4,0,0x0e,4,1,0x1a,0x0c,0}},{{0x19,0x0c},{4,0,0x0e,5,1,0x19,0x0c,0,3}},
    {{0x1b,0x0c},{4,0,0x0e,8,1,0x1b,0x0c,0,0,8,0x12,0}},{{0x25,0x0c},{4,0,0x0e,6,1,0x25,0x0c,0,0x60,0}},{{0x0d,0x0c,0,0,0,0,0,0,1},{4,0,0x0e,8,1,0x0d,0x0c,0,0x10,0,0,0}},
    {{0x03,0x0c},{4,0,0x0e,4,1,0x03,0x0c,0}},{{0x23,0x0c},{4,0,0x0e,7,1,0x23,0x0c,0,4,2,0x50}}};
   for(const auto& [question,answer]:known)require(ask(question)==answer,"Bluetooth module's setting");
  }
  // Wait for interrupt, as Linux idles: with its interrupts masked and not,
  // with the waiting counted and run, on to the same time and state.
  for(const bool masked:{true,false}){
   uint64_t when[2]{},steps[2]{};uint32_t pcs[2]{};
   for(const bool skip:{false,true}){
    Image image(board("rh29"));Bus b(image);CPU a(b);b.bringup=true;a.measured=true;a.skipIdle=true;
    put(image,0,0xe3a00000);put(image,4,0xee070f90);put(image,8,0xe2844001);put(image,12,0xeafffffe); // MOV r0,#0; WFI; ADD r4,#1; B .
    put(image,0x18,0xe2855001);put(image,0x1c,0xeafffffe); // the interrupt: ADD r5,#1; B .
    a.cpsr=masked?0xd3:0x53;a.r[15]=0;
    a.step();a.step();require(a.waiting&&a.r[15]==8,"WFI sleeps before the next instruction");
    for(int i=0;i<50;i++){a.step();}
    require(a.waiting&&a.r[4]==0&&a.r[15]==8,"nothing runs without an interrupt");
    if(!skip)for(int i=0;i<2000;i++)a.step();else a.run(a.boardTime()<2000?2000:1);
    require(a.waiting,"still asleep");
    b.irqCache=1;b.irqNext=~0ull;b.irqGate[0]=1;
    a.step();require(!a.waiting,"an interrupt wakes it");
    if(masked)require(a.r[4]==1&&a.r[5]==0,"masked: on with the next instruction");
    else require(a.r[5]==1&&a.r[4]==0&&a.r[14]==12,"unmasked: taken, and it returns behind the WFI");
    when[skip]=a.boardTime();steps[skip]=a.instructions;pcs[skip]=a.r[15];
   }
   require(pcs[0]==pcs[1]&&when[0]&&steps[1],"both ways end alike");
  }
  { // The counted wait is as long as the one that is run.
   uint64_t t[2],n[2];
   for(const bool skip:{false,true}){
    Image image(board("rh29"));Bus b(image);CPU a(b);b.bringup=true;a.measured=true;a.skipIdle=skip;
    put(image,0,0xee070f90);put(image,4,0xeafffffe);a.cpsr=0xd3;a.r[15]=0;a.run(1000000);require(a.waiting,"asleep to the end");t[skip]=a.boardTime();n[skip]=a.instructions;
    require(!skip||a.idleSkipped>900000,"and skipped");
   }
   require(t[0]==t[1]&&n[0]==n[1],"counted and run waits agree");
  }
  { Image image(board("rh29"));Bus b(image);CPU a(b);b.bringup=true;put(image,0,0xee0f0f11);put(image,4,0xee1f1f11);a.cpsr=0xd3;a.r[0]=2;a.step();a.step();require(a.r[1]==2,"TI configuration register");}
  { // Actual guest instructions, not just timing tags. DMA/host writes bypass L1.
   Image image(board("nem4"));Bus b(image);CPU a(b);b.bringup=true;
   const uint32_t v=0x10000000,p=0x0a000000,d=v+0x1000,q=p+0x1000;
   a.measured=a.cacheData=a.cacheTranslations=true;
   a.ttbr=p+0x4000;a.dacr=3;a.cpControl=0x1005;
   b.write(a.ttbr+0x100*4,4,p|0xc0e);
   b.write(p,4,0xe3a02001); // MOV r2,#1
   b.write(p+4,4,0xe5913000); // LDR r3,[r1]
   b.write(p+8,4,0xe5814000); // STR r4,[r1]
   b.write(p+12,4,0xee070f3a); // MCR p15,0,r0,c7,c10,1 (clean by MVA)
   b.write(q,4,0x12345678);a.r[1]=d;a.r[0]=d;a.r[4]=0xaabbccdd;a.r[15]=v;
   a.step();require(a.r[2]==1,"functional I-cache first fetch");
   b.write(p,4,0xe3a02002);a.r[15]=v;a.step();require(a.r[2]==1,"I-cache retains old instruction after external write");
   a.maintainContents(5,1,v);a.r[15]=v;a.step();require(a.r[2]==2,"I-cache invalidate observes replacement");
   a.step();require(a.r[3]==0x12345678,"functional D-cache first load");
   a.step();require(b.read(q,4)==0x12345678,"write back not visible before clean");
   require(a.readContents(d,q,4,3,false)==0xaabbccdd,"dirty cached value visible to CPU");
   a.step();require(b.read(q,4)==0xaabbccdd,"guest CP15 clean writes back");
   b.write(q,4,0x55667788);
   require(a.readContents(d,q,4,3,false)==0xaabbccdd,"external DMA write leaves D-cache stale");
   a.maintainContents(6,1,d);
   require(a.readContents(d,q,4,3,false)==0x55667788,"D-cache invalidate exposes DMA data");
   require(!a.writeContents(d+32,q+32,4,3,0x55),"write miss is no-allocate");
   require(!a.dataContents.find(d+32),"write miss does not fill");
  }
  { // Optional divider changes fast timers without changing the RTC domain.
   Image image(board("nem4"));Bus b(image);b.bringup=true;b.guestClockDivider=true;
   require(b.timerDivisor(0)==4,"stock guest divider");
   b.timers[0].mode=1;b.timers[0].counter=100;b.tick=40;
   b.write(0x0c120018,4,0x000f8000);
   b.write(0x0c120014,4,7u<<15);
   require(b.timers[0].counter==90&&b.timerDivisor(0)==8,"guest divider settles old rate");
   b.tick=80;b.syncTimer(0);require(b.timers[0].counter==85,"timer follows new divider");
   require(b.timerDivisor(5)==3174,"slow timer independent of peripheral divider");
  }
  { // Guest-visible optional UEM timing and physical model.
   PowerSensors p;p.configure("charge 50 load 100 speed 100 charger off",0);
   uint32_t flags=0;double before=p.model.charge;p.advance(104000000,0,0,flags);
   require(p.model.charge<before,"battery discharges under load");
   p.select(104000000);require(p.adc(25,104000001)==p.sense.adc[NG_ADC_VBAT]&&p.sense.adc[NG_ADC_VBAT]!=650,"battery level read at once over an immediate bus");p.timed=true;
   p.select(104000000);require(p.adc(3,104000001)==0,"ADC busy until conversion");
   require((p.adc(3,104003328)&0x2000)!=0,"ADC ready after conversion");
   p.configure("charger on",104003328);p.advance(104003328,8,0,flags);
   require(p.sense.charger&&p.sense.charge_switch==256,"charger and guest charge switch");
   require(flags&0x10,"charger transition interrupt");
   {PowerSensors u;uint32_t f=0;u.configure("charge 50 charger on",5);u.advance(5,0,0,f);f=0;u.configure("off",9);
    require(u.next()==9,"unplugging by switching off is due");u.advance(9,0,0,f);require((f&0x10)&&u.next()==~0ull,"charger leaves with the simulation");}
   {Image im(board("rh29"));Bus u(im);u.bringup=true;auto put=[&](unsigned r,uint16_t v){u.write(0x0c150420,2,15);u.write(0x0c150422,2,r);u.write(0x0c150426,2,v);};
    u.companions[0x25]=1;u.uemLine();require(u.groupPending[2]&0x8000,"UEM 0x05 raises the line");
    put(0x25,1);u.uemLine();require(!u.companions[0x25]&&!(u.groupPending[2]&0x8000),"UEM 0x05 is cleared by writing one");
    u.companions[0x35]=0x20;put(0x36,0xffff);u.uemLine();require(!(u.groupPending[2]&0x8000),"UEM 0x16 masks a charging pulse");
    put(0x36,0xffdf);u.uemLine();require(u.groupPending[2]&0x8000,"an unmasked pulse is delivered");
    u.write(0x0c150100,2,0x8000);require(u.read(0x0c150100,2)&0x8000,"UEM line stays up while a request is open");
    put(0x35,0x20);u.write(0x0c150100,2,0x8000);require(!(u.read(0x0c150100,2)&0x8000),"UEM line falls with the last request");}
   {Image im(board("nem4"));Bus u(im);u.bringup=true;auto put=[&](unsigned r,uint16_t v){u.write(0x0c150420,2,15);u.write(0x0c150422,2,r+(r&256));u.write(0x0c150426,2,v);};
    u.power.sense.zocus_ref=1437;u.power.sense.zocus_sample=795;
    put(0x8d,3);put(0x85,0);require(u.power.current.due==~0ull,"current sensor stops");put(0x85,4);
    u.tick=4*CurrentSensor::stepTicks-1;u.boardEvents();require(!(u.companions[0x81]&0x40),"current measured for its length");
    u.tick++;u.boardEvents();require((u.companions[0x81]&0x40)&&u.companions[0x8e]==0x7fff+4*(2*795-1437)&&u.companions[0x8d]==0x0303,"current sensor result");
    require(!u.pendingInterrupt(0x10),"interrupt 46 disabled");u.write(0x0c120148,4,1u<<14);require(u.pendingInterrupt(0x10)&&!u.pendingInterrupt(0x90),"interrupt 46 taken");
    require(u.read(0x0c120154,4)==15&&u.read(0x0c120150,4)==1u<<14&&!(u.read(0x0c120110,4)>>31),"interrupt 46 in the second bank");
    put(0x82,0x40);require(!u.pendingInterrupt(0x10),"current sensor masked");put(0x82,0);put(0x81,0x40);require(!u.pendingInterrupt(0x10),"current sensor cleared by writing one");}
   p.select(200000000,false);p.select(200004000,true);
   require(p.adc(25,200008000)==(0x2000|13),"VBAT gate follows previous conversion");
   Image image(board("nem4"));Bus b(image);b.bringup=true;b.cbusTimed=true;b.power.timed=true;
   b.write(0x0c150420,2,14);b.write(0x0c150422,2,0x13a);
   require(!(b.read(0x0c150422,2)&0x400),"CBUS completion is delayed");
   b.tick=b.cbusReadyAt;require(b.read(0x0c150422,2)&0x400,"CBUS completion at deadline");
  }
  { // What the phone's Bluetooth application asks the module.
   Bluetooth b;uint16_t irq=0;auto send=[&](Bytes c,uint64_t t){if(c.size()&1)c.push_back(0);for(size_t k=0;k<c.size();k+=2)b.write(0,uint16_t(c[k]<<8|c[k+1]),t,irq);b.write(8,uint16_t(0xc000|(5+c[4])),t,irq);};
   auto take=[&](uint64_t t){Bytes r;auto n=b.read(1,t,irq);while(r.size()<n){auto w=b.read(0,t,irq);r.push_back(uint8_t(w>>8));r.push_back(uint8_t(w));}r.resize(n);return r;};
   Bytes name={1,0,0x13,0x0c,3,'I','T',0};send(name,1);take(1);send({1,0,0x14,0x0c,0},2);auto r=take(2);
   require(r.size()==256&&r[7]==0&&r[8]=='I'&&r[9]=='T'&&!r[10],"Bluetooth name kept by the module");
   send({1,0,1,4,5,0x33,0x8b,0x9e,2,0},10);r=take(10);require(r==Bytes({4,0,0x0f,4,0,1,1,4}),"inquiry accepted");
   require(b.nextEvent()==10+2*133120000ull&&!b.read(1,20,irq),"inquiry takes its time");
   b.advance(10+2*133120000ull,irq);r=take(10+2*133120000ull);require(r==Bytes({4,0,1,1,0})&&b.nextEvent()==~0ull,"inquiry complete, nobody there");
  }
  { // Serial port events at the hardware register interface.
   Image image(board("nem4"));Bus b(image);b.bringup=true;b.fbus.enabled=true;
   b.write(0x0c15004c,2,0x10);b.write(0x0c150508,2,14);
   require(b.fbus.wake&&b.fbus.div==14,"FBUS wake and baud configured");
   require(b.fbus.feed(Bytes{0x55,0x1e},0,b.groupPending[1]),"FBUS injection");
   require((b.groupPending[1]&4)!=0,"FBUS wake interrupt");
   b.rescheduleBoard();b.tick=b.fbus.rxAt;b.boardEvents();
   require(b.read(0x0c150502,2)==0x5500&&(b.groupPending[1]&1),"FBUS first RX byte and IRQ");
   b.write(0x0c150500,2,0x1e55);
   require(b.fbus.outgoing.size()==2&&!(b.read(0x0c150504,2)&0x100),"FBUS transmit busy");
   b.tick=b.fbus.txAt;b.boardEvents();
   require((b.read(0x0c150504,2)&0x100)&&(b.groupPending[1]&2),"FBUS transmit completes");
   require(b.read(0x0c150502,2)==0x1e00,"FBUS second byte");
  }
  { Bluetooth bt;Bytes synthetic={0xfe,0xff,0xff,0xea};
   require(!bt.enableFirmware(Bytes{},false),"missing BT image rejected");
   require(bt.enableFirmware(synthetic,false)&&bt.firmwareEnabled(),"BT original firmware mode initializes a synthetic image");
   uint16_t pending=0;bt.write(6,1,0,pending);
   require(bt.nextEvent()<~0ull,"BT firmware scheduled after release");
   bt.advance(5200,pending);require(bt.nextEvent()>5200,"BT processor advances over synthetic program");
   bt.reset();require(bt.firmwareEnabled(),"BT reset keeps firmware selection");
  }
  { // CMD15: no response until power-cycle, with the identity unchanged.
   MemoryCard m; m.insert(Bytes(8u<<20),true);uint8_t r[17];auto original=m.cid;
   m.otherHostCommand(1,0,r,0);m.otherHostCommand(2,0,r,0);m.otherHostCommand(3,0x20000,r,0);
   require(m.otherHostCommand(15,0x20000,r,0)==0,"CMD15 enters inactive state");
   require(m.otherHostCommand(1,0,r,0)==0,"inactive MMC ignores initialisation");
   m.supply(false);m.supply(true);
   require(m.otherHostCommand(1,0,r,0)==6&&m.cid==original,"power cycle restores MMC without changing CID");
  }
  for(const char* model:{"nem4","rh29"}){ // Neither board manufactures a filesystem during erase.
   Image image(board(model));Bus b(image);b.bringup=true;
   const size_t size=8u<<20;Bytes disk(size,0x4a);b.card.insert(disk,false);
   if(b.image.model.hotSwap)b.write(0x0c150202,2,0x1000);
   const auto cid=b.card.cid;const uint64_t group=b.card.eraseGroupBytes();
   require(group==512u*1024,"erase geometry from existing CSD");
   auto start=[&](unsigned cmd,uint32_t arg,unsigned kind){
    b.write(0x0c12061c,4,cmd);b.write(0x0c120620,4,arg);b.write(0x0c120604,4,(kind<<2)|1);
    b.tick+=b.card.commandTicks;b.syncMMC();return b.card.status;
   };
   auto r1=[&](){return b.read(0x0c120620,4);};
   auto drain=[&](){for(unsigned i=0;i<64;i++){
    auto next=std::min<uint64_t>(b.card.next(),b.nextDma?b.nextDma:~0ull);
    if(next==~0ull)break;
    b.tick=std::max(b.tick+1,next);b.syncMMC();b.syncDMA();
   }};
   auto select=[&](){
    start(0,0,0);start(1,0,2);r1();start(2,0,3);drain();for(int i=0;i<4;i++)r1();
    start(3,0x10000,1);r1();start(7,0x10000,1);r1();
   };
   select();
   start(38,0,4);require(r1()&0x10000000,"erase without range rejected");
   start(35,1,1);require(r1()&0x40000000,"unaligned erase address refused");
   start(35,uint32_t(size),1);require(r1()&0x80000000,"out of bounds erase refused");
   start(35,uint32_t(group),1);r1();start(36,0,1);require(r1()&0x10000000,"reversed erase range refused");
   start(35,512,1);require((r1()&0xf8000000)==0,"erase start in group accepted");
   start(36,uint32_t(group-512),1);require((r1()&0xf8000000)==0,"erase end in group accepted");
   start(38,0,4);require((b.card.status&MemoryCard::DataBusy)&&b.card.eraseCommands==1,"R1b busy after erase starts");
   require(b.card.contents==disk,"erase not committed prematurely");
   start(13,0x10000,1);auto status=r1();
   require((status&0x1e00)==(7u<<9)&&!(status&0x100),"CMD13 reports programming and not ready");
   drain();require(!(b.card.status&MemoryCard::DataBusy),"erase releases busy line at deadline");
   require(b.card.blocksErased==group/512&&b.card.changed,"erase updates block count and changed flag");
   require(std::all_of(b.card.contents.begin(),b.card.contents.begin()+group,[](uint8_t x){return x==0xff;}),"selected group erased");
   require(std::equal(b.card.contents.begin()+group,b.card.contents.end(),disk.begin()+group),"outside selected group untouched");
   require(b.card.cid==cid,"erase does not change CID");
   start(13,0x10000,1);status=r1();require((status&0x1e00)==(4u<<9)&&(status&0x100),"CMD13 ready after erase");
   // Simulate raw formatting writes through the MCU controller and DMA.
   // This synthetic test fixture is not filesystem data from Nokia firmware.
   auto writeSector=[&](unsigned sector,const Bytes& block){
    std::copy(block.begin(),block.end(),b.ram.begin()+0x1000);
    b.write(0x0c120608,4,512);
    b.write(0x0c120304,4,1);b.write(0x0c120314,4,0x0a001000);
    b.write(0x0c120318,4,4);b.write(0x0c120320,4,0x10120624);
    b.write(0x0c120324,4,0);b.write(0x0c12032c,4,511);
    b.write(0x0c120308,4,2);
    start(24,sector*512,5);require((r1()&0xf8000000)==0,"format block accepted");
    drain();require(std::equal(block.begin(),block.end(),b.card.contents.begin()+sector*512),"guest DMA format block stored verbatim");
    b.write(0x0c120308,4,0);
   };
   auto le16=[](Bytes& v,unsigned off,unsigned n){v[off]=uint8_t(n);v[off+1]=uint8_t(n>>8);};
   auto le32=[&](Bytes& v,unsigned off,uint32_t n){le16(v,off,n&65535);le16(v,off+2,n>>16);};
   constexpr unsigned partition=32,fatSectors=64,rootStart=partition+1+fatSectors*2,dataStart=rootStart+32;
   Bytes mbr(512),boot(512),fat(512),root(512),folder(512),file(512);
   mbr[450]=4;le32(mbr,454,partition);le32(mbr,458,unsigned(size/512)-partition);mbr[510]=0x55;mbr[511]=0xaa;
   boot[0]=0xeb;boot[1]=0x3c;boot[2]=0x90;le16(boot,11,512);boot[13]=1;le16(boot,14,1);boot[16]=2;
   le16(boot,17,512);le16(boot,19,unsigned(size/512)-partition);boot[21]=0xf8;le16(boot,22,fatSectors);le32(boot,28,partition);
   boot[510]=0x55;boot[511]=0xaa;
   le16(fat,0,0xfff8);le16(fat,2,0xffff);le16(fat,4,0xffff);le16(fat,6,0xffff);
   const char name[]="TESTDIR    ";std::copy(name,name+11,root.begin());root[11]=16;le16(root,26,2);
   const char fn[]="PROBE   TXT";std::copy(fn,fn+11,folder.begin());folder[11]=32;le16(folder,26,3);le32(folder,28,4);
   file[0]='T';file[1]='E';file[2]='S';file[3]='T';
   writeSector(0,mbr);writeSector(partition,boot);writeSector(partition+1,fat);
   writeSector(partition+1+fatSectors,fat);writeSector(rootStart,root);
   writeSector(dataStart,folder);writeSector(dataStart+1,file);
   require(b.card.cid==cid,"format-like sector writes preserve card identity");
   require(b.card.blocksWritten==7,"format-like DMA writes counted");
   require(b.card.contents[(dataStart+2)*512]==0xff,"never creates unrequested structures");
   // Interrupt a second erase through simulated removal/reset.
   auto saved=b.card.contents;start(35,0,1);r1();start(36,0,1);r1();start(38,0,4);r1();
   require(b.card.status&MemoryCard::DataBusy,"second erase in progress");
   b.card.controllerReset();drain();require(b.card.contents==saved,"reset cancels pending erase in atomic model");
   // Read-only image remains unchanged and cannot erase through either host.
   b.card.insert(disk,true);select();
   start(35,0,1);require(r1()&0x04000000,"read-only card rejects erase start");
   start(38,0,4);require(r1()&0x04000000,"read-only card rejects erase execution");
   drain();require(b.card.contents==disk&&!b.card.changed,"read-only contents preserved");
   uint8_t response[17];require(!b.card.otherHostCommand(38,0,response,b.tick),"DSP cannot erase card");
  }
  { // Frame counter: rewriting a pixel begins a frame, separate parts do not
   LCDPanel p(true);auto rows=[&](unsigned from,unsigned count){p.y0=from;p.y1=ScreenHeight-1;p.transfer(0x928u<<16,0x2c);for(unsigned k=0;k<count*ScreenWidth/2;k++)p.transfer(0x80000000u,0x0abc0abc);};
   require(p.frames==0,"no frame before anything is drawn");rows(0,208);require(p.frames==1,"one full picture");
   rows(0,100);require(p.frames==2,"next picture");rows(100,108);require(p.frames==2,"its other part");rows(50,10);require(p.frames==3,"partial redraw");
  }
  { // RH-47: the QD for the Americas
   auto us=board("rh47");require(us.flash.size()==2&&us.hotSwap&&us.americas&&!board("rh29").americas,"RH-47 profile");
   Image i(us),e(board("rh29"));Bus b(i),c(e);
   require(b.deviceIdentity==imeiSecurityRecord("01033900000000")&&c.deviceIdentity!=b.deviceIdentity,"RH-47 has the type code its firmware asks for");
   for(auto* bus:{&b,&c}){
    TestCell& cell=bus->mdi.cell;std::vector<std::pair<uint8_t,Bytes>> got;
    TestCell::Send send=[&](uint8_t id,const Bytes& p){got.push_back({id,p});return true;};
    const bool american=bus==&b;const uint16_t carrier=american?128:0;
    cell.powerOn(0);const uint8_t scan[]={uint8_t(american?0x0c:0x03),6,0,0};
    cell.command(american?0x55:0x57,scan,4,0,send);cell.run(TestCell::frameTicks*230,send);
    require(got.size()==1&&got[0].first==0x8b&&got[0].second[2]*256+got[0].second[3]==carrier&&int8_t(got[0].second[5])==TestCell::level,"scan reports the cell in its own band");
    got.clear();const uint8_t tune[]={0,0,0,uint8_t(carrier)},wrong[]={0,0,0,uint8_t(carrier^64)};
    cell.command(0x56,tune,4,TestCell::frameTicks*231,send);cell.run(TestCell::frameTicks*250,send);
    require(got.back().first==0x80&&!(got.back().second[2]&1),"synchronizes on its carrier");
    cell.command(0x56,wrong,4,TestCell::frameTicks*251,send);cell.run(TestCell::frameTicks*270,send);
    require(got.back().second[2]&1,"and on no other");
   }
  }
  { // Firmware import: digests, tolerance and what is reported about a file
   auto hex=[](const auto& d){std::string o;for(auto b:d){o+="0123456789abcdef"[b>>4];o+="0123456789abcdef"[b&15];}return o;};
   const std::string text="abc",longer(1000,'a');auto p=[](const std::string& t){return reinterpret_cast<const uint8_t*>(t.data());};
   require(hex(md5(p(text),3))=="900150983cd24fb0d6963f7d28e17f72","MD5 vector");
   require(hex(md5(p(longer),1000))=="cabe45dcc9ae5b66ba86600cca6b8ba8","MD5 multi-block vector");
   require(hex(sha256(p(text),3))=="ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad","SHA-256 vector");
   require(hex(sha256(p(longer),1000))=="41edece42d63e8d9bf515a9ba6932e1c20cbc9f5a5d134645adb5db1b9737ea3","SHA-256 multi-block vector");
   // A minimal self-consistent QD image: header words, a main range in chip 0
   // and a language range in chip 1, both listed in the table at 0x8F00.
   Bytes low(0x10000,0xff),main(0x1000,0x5a),lang(0x100,0x33);
   auto le=[](Bytes& b,size_t at,uint32_t v){for(int j=0;j<4;j++)b[at+j]=uint8_t(v>>(8*j));};
   le(low,0x174,0xa000);le(low,0x178,0x2ad000);le(low,0x17c,0x11c4);
   le(low,0x8f00,0x51230000);le(low,0x8f04,0x512300ff);le(low,0x8f18,0x50b00000);le(low,0x8f1c,0x50b00fff);
   {const auto l=md5(lang.data(),lang.size()),m=md5(main.data(),main.size());std::copy(l.begin(),l.end(),low.begin()+0x8f08);std::copy(m.begin(),m.end(),low.begin()+0x8f20);}
   auto write=[&](const std::string& path,std::vector<std::pair<uint32_t,Bytes>> parts,size_t flip=0){
    Bytes f={0xa2,0,0,0,4,0,0,0,0};
    for(auto& [address,data]:parts){
     const size_t n=data.size();Bytes h={0x14,uint8_t(address>>24),uint8_t(address>>16),uint8_t(address>>8),uint8_t(address),0,uint8_t(n>>16),uint8_t(n>>8),uint8_t(n),0};
     unsigned t=0;for(auto b:data)t+=b;h[5]=uint8_t(-t);t=0;for(int j=1;j<9;j++)t+=h[j];h[9]=uint8_t(255-(t&255));
     f.insert(f.end(),h.begin(),h.end());f.insert(f.end(),data.begin(),data.end());
    }
    if(flip)f[f.size()-flip]^=1;
    std::ofstream(path,std::ios::binary).write(reinterpret_cast<const char*>(f.data()),std::streamsize(f.size()));
   };
   const std::string a="build/test_custom.mcu",b="build/test_custom.ppm";
   write(a,{{0,low},{0xb00000,main}});write(b,{{0x02330000,lang}});
   auto f=loadFirmware("rh29",a,b);
   require(f.bootable&&f.integrity.main.valid&&f.integrity.language.valid,"consistent image passes the ROM check");
   require(f.origin==Origin::Custom,"a valid MD5 table alone is not called genuine");
   f=loadFirmware("nem4",a,b);require(f.board=="rh29"&&f.bootable,"the flash layout chooses the board");
   // The same ranges laid out for the N-Gage's three chips. Its MCU files carry
   // the QD's word at 0x17c, so only the addresses tell.
   write(a,{{0,low},{0x04000000,main}});write(b,{{0x04730000,lang}});
   for(const char* selected:{"nem4","rh29","rh47"}){f=loadFirmware(selected,a,b);require(f.board=="nem4"&&f.bootable&&!f.image.skipped,"N-Gage firmware is recognized whichever device is selected");}
   write(b,{{0x02330000,lang}});
   write(a,{{0,low},{0xb00000,main}},1); // last byte of main changed, nothing recomputed
   f=loadFirmware("rh29",a,b);
   require(!f.bootable&&f.image.damaged==1&&f.origin==Origin::Custom,"modified image accepted and reported");
   bool strict=false;try{Image i(board("rh29"));i.load(a,false);}catch(const std::exception&){strict=true;}
   require(strict,"strict import still refuses a bad checksum");
   write(a,{{0,low},{0xb00000,main},{0x03000000,lang}});
   f=loadFirmware("rh29",a,"-");require(f.image.skipped==1&&!f.bootable,"records outside the flash skipped and reported");
   bool refused=false;std::ofstream(a)<<"not firmware";try{loadFirmware("rh29",a,b);}catch(const std::exception&){refused=true;}
   require(refused,"a file that is not firmware is an error");
   std::filesystem::remove(a);std::filesystem::remove(b);
  }
  std::cout<<checks<<" checks passed\n";return 0;
 }catch(const std::exception&e){std::cerr<<e.what()<<"\n";return 1;}
}
// Every machine built above is a local variable: more than the usual 8 MiB.
int main(){
 pthread_attr_t room;pthread_attr_init(&room);pthread_attr_setstacksize(&room,64<<20);
 pthread_t thread;void* result=nullptr;
 if(pthread_create(&thread,&room,[](void*)->void*{return reinterpret_cast<void*>(intptr_t(tests()));},nullptr)||pthread_join(thread,&result)){std::cerr<<"cannot start the test thread\n";return 1;}
 return int(reinterpret_cast<intptr_t>(result));
}
