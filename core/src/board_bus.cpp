#include "cpu.hpp"
#include <iostream>
#include <algorithm>
namespace iterum {
namespace {
// Documented boot configuration registers with as-yet unknown bit functions.
bool bootLatch(uint32_t a,unsigned n) {
 constexpr uint32_t half[]={0x0c14f008,0x0c14f010,0x0c150216,0x0c150218,0x0c15021a,0x0c14f00a,0x0c14f000,0x0c14f006,0x0c14f004,0x0c150024,0x0c150028,0x0c14d000,0x0c14d002,0x0c14d004,0x0c14d008,0x0c14d00e,0x0c14d010,0x0c14f012,0x0c14f018,0x0c14f00e,0x0c15004a,0x0c15004c,0x0c150046,0x0c15011a,0x0c15002c,0x0c150006,0x0c150406,0x0c150412,0x0c150418,0x0c15043a,0x0c15042c,0x0c14f01a,0x0c14f01c,0x0c142002,0x0c142006,0x0c142008,0x0c14200a,0x0c14200c,0x0c14b002,0x0c14b004};
 if(n==2)for(auto x:half)if(a==x)return true;
 return n==4&&(a==0x0c120074||a==0x0c120044);
}
int pendingGroup(uint32_t a){
 if(a==0x0c1500b8)return 0;
 if(a==0x0c1500ba)return 1;
 if(a>=0x0c150100&&a<=0x0c150108&&!(a&1))return 2+(a-0x0c150100)/2;
 return -1;
}
}

// The time base is `tick` (= CPU::boardTime()), expressed in nominal 104 MHz MCU
// clocks, four clocks per 26 MHz reference tick after PLL setup. With cycle
// timing on (ITERUM_TIMING=cycles) each instruction advances it by its real
// ARM920T cost, so wall-clock-paced behaviour matches the hardware; with it off
// the legacy 1:1 "one instruction = one clock" base is kept for bit-exact
// regression digests. Optional OC changes CPU cycles per board tick only;
// timers and the RTC always read the same nominal-rate `tick`.
void Bus::syncTimer(unsigned i){
 auto& t=timers[i];uint64_t elapsed=tick-t.anchor;t.anchor=tick;
 if(t.mode!=1&&t.mode!=2)return;
 uint64_t divisor=timerDivisor(i);
 uint64_t q=t.fraction+elapsed,clocks=q/divisor;t.fraction=q%divisor;
 if(clocks<=t.counter){t.counter-=uint32_t(clocks);return;}
 t.served=1;clocks-=uint64_t(t.counter)+1;
 if(t.mode==2)t.counter=t.reload-uint32_t(clocks%(uint64_t(t.reload)+1));
 else t.counter=0xffffffffu-uint32_t(clocks);
}

void Bus::syncFrame(){
 uint64_t delta=tick-frameAnchor;frameAnchor=tick;
 uint64_t scaled=frameRemainder+delta*32768;
 uint64_t clocks=scaled/104000000;frameRemainder=scaled%104000000;
 if(clocks<=frameCounter){frameCounter-=uint16_t(clocks);return;}
 clocks-=uint64_t(frameCounter)+1;
 uint64_t count=1+clocks/(uint64_t(frameReload)+1);
 uint16_t distance=uint16_t(frameCompare-frameNumber);
 if(count>=(distance?distance:65536u))groupPending[2]|=0x100;
 groupPending[2]|=0x80;
 frameNumber+=uint16_t(count);frameCounter=frameReload-uint16_t(clocks%(uint64_t(frameReload)+1));
}
namespace {uint32_t dmaPhysical(uint32_t v){return (v>>28)==1?v-0x04000000u:v;}}
bool Bus::cardPort(uint32_t a){return dmaPhysical(a)==0x0c120624;}
bool Bus::cardReadyFor(unsigned ch) const{
 return card.portReady(cardPort(dma[ch][5])?MemoryCard::Flow::FromCard:MemoryCard::Flow::ToCard);
}
// Measured: 24 ticks of 26 MHz a byte (one data line at 26/3 MHz), and 56 from
// the last byte until the bus is idle.
uint64_t Bus::cardTicks(unsigned ch) const{return ((uint64_t(dma[ch][11])+1)*24+56)*4;}
// Finish due card work, then release any DMA channel the card was holding.
void Bus::syncMMC(){
 if(tick>=card.next())card.advance(tick);
 for(unsigned ch=0;ch<dma.size();ch++)if(dmaWaiting[ch]&&cardReadyFor(ch)){
  dmaWaiting[ch]=false;dmaDue[ch]=tick+1+cardTicks(ch);
  if(!nextDma||dmaDue[ch]<nextDma)nextDma=dmaDue[ch];
 }
}
// QD: GENIO 12 enables the slot regulator. NEM-4 keeps the slot supplied.
void Bus::cardSupply(){if(image.model.hotSwap)card.supply(latch[0x0c150202]&0x1000);}
bool Bus::removeCard(){
 if(!image.model.hotSwap||!card.fitted)return false; // NEM-4 slot is under the battery
 card.setInserted(false);irqNext=0;rescheduleBoard();return true;
}
bool Bus::insertCard(){
 if(!image.model.hotSwap||!card.fitted)return false;
 card.setInserted(true);irqNext=0;rescheduleBoard();return true;
}
// What a step register adds to an address: on the QD bits 2 to 5 count, signed.
uint32_t Bus::dmaStep(uint32_t v) const {return image.model.hotSwap?((v&0x3cu)^0x20u)-0x20u:v&~3u;}
void Bus::scheduleDMA(unsigned ch,uint32_t command){
 auto& r=dma[ch];
 dmaWaiting[ch]=false;
 if(command==0){dmaDue[ch]=0;return;}
 if(!(command&3))return;
 uint32_t src=dmaPhysical(r[5]),dst=dmaPhysical(r[8]);
 if(command&1){ // runs freely: a copy in memory
  unsigned width=r[7]&0x38;uint64_t units=uint64_t(r[11]&0xfffff)+1;
  auto inside=[&](uint32_t a,uint32_t step){
   if(int32_t(step)<0)return false;
   uint64_t last=uint64_t(step)*uint64_t(units-1)+width/8;
   if(a>=0x0a000000&&uint64_t(a-0x0a000000)+last<=ram.size())return true;
   if(a==dst)return false;
   for(const auto& f:image.model.flash)if(a>=f.base&&uint64_t(a-f.base)+last<=f.size)return true;
   return false;
  };
  if(r[7]!=r[10]||(width!=8&&width!=16&&width!=32)||!inside(src,dmaStep(r[6]))||!inside(dst,dmaStep(r[9])))
   throw Stop("unsupported memory DMA "+hex32(src)+" -> "+hex32(dst)+" steps "+hex32(r[6])+" "+hex32(r[9])+" widths "+hex32(r[7])+" "+hex32(r[10])+" count "+hex32(r[11]));
  // Measured on both phones: bus ticks and CPU cycles a unit, and cycles more
  // between two rows of one SDRAM bank or from flash.
  const auto& speed=image.model.values();
  uint64_t each=speed.dmaTicks*peripheralDivider()+speed.dmaCycles;if(src<0x08000000)each+=speed.dmaFlash;else if(((src^dst)&0x00c00000)==0&&((src^dst)&0x003ffc00u))each+=speed.dmaRow;
  dmaDue[ch]=tick+1+each*units;if(!nextDma||dmaDue[ch]<nextDma)nextDma=dmaDue[ch];
  return;
 }
 bool from=cardPort(src),to=cardPort(dst);
 auto memory=[&](uint32_t a,uint64_t bytes){return a>=0x0a000000&&!(a&3)&&uint64_t(a-0x0a000000)+bytes<=ram.size();};
 if(from!=to){
  uint64_t bytes=(uint64_t(r[11])+4)&~3ull;
  if(r[11]>=0x10000u||!(from?r[6]==0&&r[9]==4&&memory(dst,bytes):r[6]==4&&r[9]==0&&memory(src,bytes)))
   throw Stop("unsupported card DMA "+hex32(src)+" -> "+hex32(dst)+" steps "+hex32(r[6])+" "+hex32(r[9])+" count "+hex32(r[11]));
  dmaDue[ch]=0;dmaWaiting[ch]=true;syncMMC();return; // the card paces it
 }
 if(dst!=0x0c121208||r[9]!=0||r[6]!=4||r[11]>=0x100000u)
  throw Stop("unsupported DMA transfer "+hex32(src)+" -> "+hex32(dst));
 if(!memory(src,4ull*(r[11]+1)))throw Stop("DMA source outside SDRAM");
 {const unsigned d=peripheralDivider();dmaDue[ch]=tick+1+uint64_t(image.model.values().dmaLcd+(14+d-1)/d)*d*(r[11]+1);} // measured: 308 ns a word, 288 on the QD
 if(!nextDma||dmaDue[ch]<nextDma)nextDma=dmaDue[ch];
}
void Bus::syncDMA(){
 if(!nextDma||tick<nextDma)return;
 nextDma=0;
 for(unsigned ch=0;ch<dma.size();ch++){
  if(!dmaDue[ch])continue;
  if(tick<dmaDue[ch]){if(!nextDma||dmaDue[ch]<nextDma)nextDma=dmaDue[ch];continue;}
  auto& r=dma[ch];uint32_t src=dmaPhysical(r[5]),dst=dmaPhysical(r[8]);
  dmaDue[ch]=0;
  if(r[2]&1){
   unsigned n=(r[7]&0x38)/8;uint32_t units=(r[11]&0xfffff)+1;
   for(uint32_t j=0;j<units;j++)write(dst+j*dmaStep(r[9]),n,read(src+j*dmaStep(r[6]),n));
   r[5]+=units*dmaStep(r[6]);r[8]+=units*dmaStep(r[9]);
  }else if(cardPort(src)||cardPort(dst)){
   if(!cardReadyFor(ch)){dmaWaiting[ch]=true;continue;}
   uint32_t n=(r[11]+4)/4;
   for(uint32_t j=0;j<n;j++){if(cardPort(src))write(dst+4*j,4,card.read(9));else card.write(9,read(src+4*j,4),tick);}
   (cardPort(src)?r[8]:r[5])+=4*n;
  }else{
   uint32_t count=r[11]+1;
   for(uint32_t j=0;j<count;j++)write(0x0c121208,4,read(src+4*j,4));
   r[5]+=4*count;
  }
  r[11]=0xfffff;r[2]=0;++dmaCompleted;
 }
 rescheduleBoard();
}
// GPIO inputs: pin 23 pulled up as measured, pin 19 is a keypad column, and on
// NEM-4 pin 0 is the audio DSP acknowledging the request on pin 1.
uint32_t Bus::gpioLevels() const{
 uint32_t in=image.model.values().gpioHigh|0x00080000u;
 if(keypad.lowLines&0x20)in&=~0x00080000u;
 if(audio.fitted&&!(gpioDirection&2)&&(gpioOutput&2))in|=1;
 return (gpioOutput&~gpioDirection)|(in&gpioDirection);
}
// Re-evaluate the matrix after a key or a pin moved. An interrupt-enabled row
// falling raises group 2 bit 2.
void Bus::keysChanged(){
 auto word=[&](uint32_t a){auto i=latch.find(a);return i==latch.end()?0u:i->second;};
 uint32_t low=(word(0x0c150402)&~word(0x0c150400)&31)|((word(0x0c15040e)&~word(0x0c15040c)&63)<<8);
 if(!(gpioDirection&0x00080000u)&&!(gpioOutput&0x00080000u))low|=0x20;
 low=keypad.settle(low);
 if((low&~keypad.lowLines)>>8&word(0x0c150410)&63)groupPending[2]|=4;
 keypad.lowLines=low;irqNext=0;
}
void Bus::setKeys(uint32_t held){
 uint32_t changed=held^keypad.held,pressed=held&changed;keypad.held=held;
 if(changed&keyBit(Key::Power))companions[0x35]|=0x200; // UEM latches either edge
 if(!keypad.qd)groupPending[3]|=Keypad::rockerEvents(pressed);
 keysChanged();
}
// RTC interrupt requests are hardware-timed, not notifications from a
// particular application. rtc.dll masks/unmasks seconds/minutes events
// while committing the date to PMM; the alarm comparator uses UEM 2/3.
// The mapping of periodic interrupt bits is inferred from the firmware's
// CBUS transactions and must still be checked against physical UEM traces.
void Bus::scheduleRTC(){
 rtcEvent=~0ull;
 if(!bringup||!rtcInterruptConfigured)return;
 const uint32_t enabled=~companions[0x36]&15;
 if(!enabled)return;
 const auto sec=rtcSeconds(),sub=rtcSubticks();
 uint64_t seconds=~0ull;
 if(enabled&1)seconds=1;
 if(enabled&2)seconds=std::min(seconds,60-sec%60);
 if(enabled&4)seconds=std::min(seconds,3600-sec%3600);
 if(enabled&8){
  const unsigned minute=companions[0x22]&63,hour=companions[0x23]&31;
  if(minute<60&&hour<24){
   const uint64_t target=hour*3600+minute*60;
   const uint64_t now=sec%86400;
   // Alarm comparator asserts on its selected minute boundary.
   seconds=std::min(seconds,target>now?target-now:86400+target-now);
  }
 }
 if(seconds!=~0ull)rtcEvent=tick+seconds*rtcRate-sub;
}
void Bus::advanceRTC(){
 if(tick<rtcEvent)return;
 const uint64_t sec=rtcSeconds();
 uint32_t fired=1;
 if(sec%60==0){
  fired|=2;
  if(sec/60%60==(companions[0x22]&63)&&sec/3600%24==(companions[0x23]&31))fired|=8;
 }
 if(sec%3600==0)fired|=4;
 const uint32_t pending=fired&(~companions[0x36])&15;
 companions[0x35]|=pending;
 if(traceRTC&&pending)std::cerr<<"RTC IRQ bits="<<hex32(pending)<<" tick="<<tick<<"\n";
 scheduleRTC();
}
// The stock driver writes minute (UEM 2), then hour with bit 7 set
// (UEM 3), while masking alarm IRQs during its clock-set sequence. This
// loads the hardware time, unlike ordinary alarm hour writes (bit 7 clear).
// Treat the setting strobe as immediate; exact crystal-level latch latency
// is not yet measured on physical hardware.
void Bus::loadRTCTime(unsigned hour,unsigned minute){
 if(hour>=24||minute>=60)return;
 rtcBase=rtcSeconds()/86400*86400+hour*3600+minute*60;
 rtcFraction=0;rtcAnchorTick=tick;
 if(traceRTC)std::cerr<<"RTC time loaded hour="<<hour<<" minute="<<minute<<" tick="<<tick<<"\n";
 scheduleRTC();
}
void Bus::resetRTCDay(){
 const uint64_t seconds=rtcSeconds()%86400,sub=rtcSubticks();
 rtcBase=seconds;rtcFraction=sub;rtcAnchorTick=tick;
 scheduleRTC();
}
// The UEM has two registers of requests, 0x05 and 0x15 (0x25 and 0x35 on the
// bus). A one written to them clears that request; 0x06 and 0x16 mask them.
void Bus::uemLine(){if((companions[0x35]&~companions[0x36])|(companions[0x25]&~companions[0x26]))groupPending[2]|=0x8000;else groupPending[2]&=0x7fff;}
void Bus::rescheduleBoard(){boardAt=std::min({audio.next(),radio.next(),keypad.next(),card.next(),bluetooth.nextEvent(),power.next(),fbus.next(),power.current.due,rtcEvent,watchdogEnd,chipWatchdogEnd,startKeyHeld?uint64_t(powerHoldTicks):uint64_t(~0ull)});}
void Bus::boardEvents(){
 if(tick>=chipWatchdogEnd){chipWatchdogEnd=~0ull;chipWatchdogFired=true;}
 if(tick>=watchdogEnd)throw PowerOff("UEM watchdog expired, supply removed");
 if(startKeyHeld&&tick>=powerHoldTicks){startKeyHeld=false;companions[0x35]|=0x200;}
 while(tick>=keypad.next()){
  auto e=keypad.script[keypad.scriptAt++];
  setKeys(e.down?keypad.held|keyBit(e.key):keypad.held&~keyBit(e.key));
 }
 advanceRTC();power.advance(tick,companions[0x2d],companions[0x2e],companions[0x35]);power.current.advance(companions,tick,power.sense);fbus.advance(tick,groupPending[1]);if(bluetooth.due(tick))bluetooth.advance(tick,groupPending[3]);audio.advance(tick,groupPending[1]);radio.follow(tick,groupPending[2]);syncMMC();irqNext=0;rescheduleBoard();
}
uint32_t Bus::timerPending(){
 syncDMA();
 // A DMA channel's source is a level: up while the channel is idle.
 uint32_t result=0;for(unsigned ch=0;ch<dma.size();ch++)if(!dmaDue[ch]&&!dmaWaiting[ch])result|=1u<<(6+ch);
 if(CurrentSensor::asks(companions))result|=sensorBit;
 if((irqEnable[0]|irqEnable[3])&0x01e00000){
  syncMMC();
  if(!(card.status&MemoryCard::DataBusy))result|=1u<<21;
  if(!(card.status&MemoryCard::CommandBusy))result|=1u<<23;
  if(card.status&MemoryCard::Responded)result|=1u<<24;
 }
 if((irqEnable[0]|irqEnable[3])&((1u<<25)|(1u<<26))){
  syncFrame();sim.updateIRQ(groupPending[0]);uemLine();
  for(unsigned i=0;i<7;i++){
   uint16_t active=(groupPending[i]|(i==2?0x7000:0))&groupEnable[i];
   if(active)result|=1u<<(i<2?26:25);
  }
 }
 for(unsigned i=0;i<timers.size();++i){
  auto& t=timers[i];if((t.mode==1||t.mode==2)&&tick-t.anchor+t.fraction >= (uint64_t(t.counter)+1)*timerDivisor(i))syncTimer(i);
  if(t.served)result|=1u<<i;
 }
 return result;
}
// Earliest future tick at which timerPending() could return something new
// without the guest or a device touching an interrupt source first.
uint64_t Bus::nextIrqEvent() const{
 uint64_t next=nextDma?nextDma:~0ull;
 auto at=[&](uint64_t t){next=std::min(next,t);};
 uint32_t wanted=irqEnable[0]|irqEnable[3];
 if(wanted&0x01e00000)at(card.next());
 if(wanted&((1u<<25)|(1u<<26))){
  uint64_t need=(uint64_t(frameCounter)+1)*104000000ull-frameRemainder;
  at(frameAnchor+(need+32767)/32768);
 }
 for(unsigned i=0;i<timers.size();++i){
  const auto& t=timers[i];if((t.mode!=1&&t.mode!=2)||t.served)continue; // already latched: later wraps add nothing
  uint64_t need=(uint64_t(t.counter)+1)*timerDivisor(i);
  at(need>t.fraction?t.anchor+need-t.fraction:tick);
 }
 return std::max(next,tick+1);
}
// Everything that can change what an idling guest reads, or interrupt it.
uint64_t Bus::nextQuiet() const{
 uint64_t t=std::min<uint64_t>({nextIrqEvent(),boardAt,nextDma?nextDma:~0ull,sim.nextAt?sim.nextAt:~0ull,
  bluetooth.nextEvent(),power.next(),power.current.due,fbus.next(),cbusTimed&&cbusReadyAt>tick?cbusReadyAt:uint64_t(~0ull),power.timed&&power.adcReady>tick?power.adcReady:uint64_t(~0ull)});
 if(!mdi.running)return t;
 if(mdi.dirty)return tick;
 if(mdi.helloPending)t=std::min(t,mdi.helloAt);
 if(mdi.packetCell)t=std::min(t,mdi.packetDue());else if(mdi.cell.powered&&mdi.cell.active())t=std::min(t,mdi.cell.due());
 if(mdi.sound.streamRunning)t=std::min(t,mdi.sound.nextCheck);
 return t;
}
void Bus::restart(uint16_t cause){
 for(size_t i=0;i<erase.size();i++)syncErase(i);
 erase={};program={};flashState={};flashStatus={};flashLockSetup={};sectorOpen={};lockCycle={};chipWatchdogEnd=~0ull;chipWatchdogFired=false;++mapEpoch;
 const std::array<uint32_t,3> battery={companions[0x22],companions[0x23],companions[0x24]};
 memctl.clear();latch.clear();latch[0x0c14f000]=image.model.values().pins;groupEnable={};groupPending={};irqEnable={};irqGate={};irqNext=0;
 companions={};std::copy(battery.begin(),battery.end(),companions.begin()+0x22);power.current.reset(companions,tick);rtcInterruptConfigured=false;rtcEvent=~0ull;
 cbusFrame=cbusCommand=cbusHigh=cbusLow=adcSelect=0;cbusDone=false;cbusReadyAt=0;power.adcReady=0;power.vbat=power.vbatNext=true;
 timers={};for(auto& t:timers)t.anchor=tick;
 frameAnchor=tick;frameRemainder=0;frameCounter=frameReload=159;frameNumber=frameCompare=0;
 gpioOutput=gpioDirection=gpioConfig=0;
 dma={};dmaDue={};dmaWaiting={};nextDma=0;dmaConfig=0x97643272;clockControl=0x2a118480;
 radio.running=false;std::fill(dspMemory.begin(),dspMemory.end(),uint8_t(0));
 std::fill(mdi.memory.begin(),mdi.memory.end(),uint8_t(0));mdi.running=mdi.helloPending=mdi.dirty=false;mdi.cell=TestCell();mdi.packet={};mdi.packetOutput.clear();
 mdi.sound.streamOpen=mdi.sound.streamRunning=mdi.sound.sampleAsked=false;mdi.sound.setTone(tick,false,0,0,0);
 audio.power(false,tick);audio.fifoRead=audio.fifoWrite=0;audio.sentAt=0;
 bluetooth.reset();fbus.reset();{auto up=sim.powerUps;sim=SIMUART();sim.powerUps=up;}
 card.controllerReset();cardSupply();
 {const auto shown=panel.pixels;const auto written=panel.pixelsWritten,frames=panel.frames;panel=LCDPanel(image.model.hotSwap);panel.pixels=shown;panel.pixelsWritten=written;panel.frames=frames;}
 watchdogEnd=tick+32*watchdogUnit;startKeyHeld=false;resetCause=cause;++restarts;
 keypad.lowLines=0;keysChanged();rescheduleBoard();
}
// Exploratory device behavior: each feature has explicit address/width coverage.
// Unknown operations still stop. No rules depend on guest PC or desired boot result.
void Bus::syncErase(size_t i){
 auto& e=erase[i];
 if(!e.active||e.suspended||tick<e.end)return;
 auto& data=flashOverlay[i];++mapEpoch;
 if(data.empty())data=image.banks[i];
 std::fill(data.begin()+e.offset,data.begin()+e.offset+e.length,0xff);
 e.active=false;++flashEraseCompleted;
 if(i==1&&e.offset>=0x400000)++cDriveEraseCompleted;
 if(tracePMM&&i==0&&e.offset>=image.banks[0].size()-0x10000)
  std::cerr<<"PMM ERASE DONE "<<hex32(e.offset)<<" length="<<hex32(e.length)<<" at "<<tick<<"\n";
}
size_t Bus::sectorAt(size_t i,uint32_t offset) const{
 const uint32_t top=uint32_t(image.banks[i].size())-0x10000;
 return offset<top?offset>>16:(top>>16)+((offset-top)>>13);
}
bool Bus::programming(size_t i){
 auto& p=program[i];if(p.active&&tick>=p.end)p.active=false;return p.active;
}
bool Bus::diagnosticRead(uint32_t a,unsigned n,uint32_t& out){
 if(image.model.hotSwap&&a>=0x0c121000&&a+n<=0x0c121040&&((n==4&&!(a&3))||(n==2&&!(a&1)))){
  uint32_t word=latch[a&~3u];out=n==4?word:(word>>((a&2)*8))&65535;return true;
 }
 if(n==4&&(a==0x08000040||a==0x08000044||a==0x08000050)){out=memctl[a];return true;}

 if(n==4&&a>=0x0c120060&&a<=0x0c120068&&!(a&3)){out=dmaConfig;return true;}
 if(n==4&&a>=0x0c120300&&a<0x0c1204c0&&!(a&3)){
  syncDMA();unsigned ch=(a-0x0c120300)/64,r=(a&63)/4;
  out=r==0?0x1b:r==7||r==10||r>=13?0xffffffff:dma[ch][r];return true;
 }
 if(n==4&&a>=0x0c120600&&a<0x0c120640&&!(a&3)){
  syncMMC();out=card.read((a-0x0c120600)/4);syncMMC();rescheduleBoard();return true;
 }
 if(radio.running&&a>=0x0c100000&&uint64_t(a-0x0c100000)+n<=mdi.memory.size()){out=radio_dsp_mdi_read(&radio.core,a-0x0c100000,int(n));return true;}
 if(a>=0x0c100000&&uint64_t(a-0x0c100000)+n<=mdi.memory.size()){out=little(mdi.memory.data()+a-0x0c100000,n);return true;}
 // Functional test SIM UART with scheduled T=0 transfers.
 if(n==2&&a>=0x0c150800&&a<0x0c150820&&!(a&1)){
  out=sim.read(a-0x0c150800,tick,groupPending[0]);return true;
 }
 if(n==2&&a>=0x0c150400&&a<0x0c150418&&!(a&1)){
  auto port=a>=0x0c15040c?0x0c15040c:0x0c150400;auto off=a-port;
  if(off==0){uint32_t dir=latch[port+2]&255,low=port==0x0c150400u?keypad.lowLines&31:(keypad.lowLines>>8)&63;out=(latch[a]&0xff00)|(((latch[a]&dir)|(255&~dir))&~low);return true;}
  if(off==2||off==4||off==8||off==10){out=latch[a];return true;}
 }

 if(a>=0x0d000000&&uint64_t(a)+n<=0x0e000000){out=0;return true;}

 // Disconnected serial service port. Register storage, idle line state,
 // and transmit-complete flag; not yet a UART or audio DSP implementation.
 if(n==2&&a>=0x0c150500&&a<0x0c150580&&!(a&1)){
  auto off=a-0x0c150500;
  if(fbus.enabled&&off==2){out=uint16_t(fbus.rx)<<8;return true;}
  if(fbus.enabled&&off==4){out=0x1c0&~(fbus.txAt?0x100:0);return true;}
  if(off==0x56){out=audio.take();return true;}
  if(off==0x62){out=audio.positions();return true;}
  out=off==4?0x1c0:off==0x14?latch[a]|4:latch[a];return true;
 }
 if(n==2&&a>=0x0c150030&&a<=0x0c150036&&!(a&1)){out=latch[a&~2u];return true;}

 if(n==4&&a>=0x0c120100&&a<0x0c120280&&!(a&3)){
  unsigned bank=(a-0x0c120100)/64,off=a&63;uint32_t pending=bank%3==0?timerPending()&~sensorBit:bank%3==1&&CurrentSensor::asks(companions)?1u<<14:0;
  if(off==0)out=32;else if(off==4)out=irqEnable[bank];else if(off==8||off==12)out=0;else if(off==0x10)out=pending&irqEnable[bank];
  else if(off==0x14){out=0;auto active=pending&irqEnable[bank];for(unsigned i=0;i<32;i++)if(active&(1u<<i)){out=i+1;break;} /* reading acknowledges nothing */}
  else if(off==0x1c)out=latch[a];else throw Stop("unqualified interrupt register read "+hex32(a));
  return true;
 }
 if(n==4&&a>=0x0c120a00&&a<0x0c120ac0&&!(a&3)){
  auto i=(a-0x0c120a00)/32,off=a&31;syncTimer(i);auto& t=timers[i];
  switch(off){case 0:out=0x64;break;case 4:out=t.mode;break;case 8:out=t.served;break;case 12:out=t.prescale;break;case 16:out=t.counter;break;case 24:out=t.reload;break;case 20:case 28:out=0xffffffff;break;default:return false;}return true;
 }
 if(int g=n==2?pendingGroup(a):-1;g>=0){syncFrame();out=groupPending[size_t(g)]|(g==2?0x7000:0);return true;}
 if(n==2&&a>=0x0c150112&&a<=0x0c150118&&!(a&1)){
  syncFrame();out=a==0x0c150112?frameCounter:a==0x0c150114?frameReload:a==0x0c150116?frameNumber:frameCompare;return true;}
 if(n==4&&a==0x0c120c04){out=gpioLevels();return true;}
 if(image.model.hotSwap&&n==4&&(a==0x0c120c00||a==0x0c120c08||a==0x0c120c0c||a==0x0c120c10)){out=a==0x0c120c00?0xf0:a==0x0c120c08?gpioOutput:0x0001000f;return true;}
 if(n==4&&(a==0x0c120c14||a==0x0c120c18)){out=a==0x0c120c14?gpioDirection:gpioConfig;return true;}
 if(n==4&&a==0x0c120050){out=0;return true;}
 if(radio.running&&a>=0x0c010000&&uint64_t(a-0x0c010000)+n<=dspMemory.size()){out=radio_dsp_sram_read(&radio.core,a-0x0c010000,int(n));return true;}
 if(a>=0x0c010000&&uint64_t(a-0x0c010000)+n<=dspMemory.size()){out=little(dspMemory.data()+a-0x0c010000,n);return true;}
 if(bootLatch(a,n)){out=latch[a];return true;}
 if(n==4&&!(a&3)&&bootLatch(a,2)&&bootLatch(a+2,2)){out=latch[a]|(latch[a+2]<<16);return true;}
 if(n==2&&a==0x0c150002){out=latch[a];return true;}
 if(n==2&&a==0x0c14b000){out=image.model.values().chipRevision;return true;}
 if(n==2&&a==0x0c150000){out=resetCause;return true;} // 0 after power-on, else the bits that asked for the restart
 // QD on-chip RAM size is unresolved in supplied research. This entire
 // mapping is enabled solely in exploratory bringup mode.
 if(image.model.hotSwap&&a>=0x0c004000&&uint64_t(a-0x0c000000)+n<=internal.size()){
  out=little(internal.data()+a-0x0c000000,n);return true;
 }
 if(n==4&&(a==0x0c120014||a==0x0c120018)){out=clockControl;return true;}
 if(n==4&&(a==0x0c120008||a==0x0c120034||a==0x0c120038)){out=latch[a];return true;}
 if(n==4&&a==0x0c120020){out=latch[0x0c120020];return true;}
 if((n==2||n==4)&&(a==0x0c148000||a==0x0c149000||a==0x0c14a000)){out=latch[a]|3;return true;}
 if(n==2&&(a==0x0c15021c||a==0x0c150220||a==0x0c150222||a==0x0c150238)){out=latch[a];return true;}
 if(n==2&&a==0x0c15021e){out=(latch[a]&~0x40u)|((latch[a-2]&0x200)?(latch[a]>>1)&0x40:0x40);return true;}
 if(n==2&&a>=0x0c150200&&a<=0x0c150214&&!(a&1)){
  unsigned off=a-0x0c150200;
  if(off==4||off==8)out=uint16_t(~latch[a-2]);
  else if(off==10||off==12){
   out=off==10?image.model.values().genioA&~keypad.rockerLow():image.model.values().genioB;
   auto loop=[&](unsigned dst,unsigned src,uint32_t pins){out=(out&~(1u<<dst))|(((pins>>src)&1)<<dst);};
   if(off==10){
    if(companions[0x2a]&8)loop(1,0,latch[0x0c150202]);
    if(companions[0x3b]&0x400)loop(3,2,latch[0x0c150202]);
   }else if((companions[0x2c]&0x20)&&(latch[0x0c150206]&4))loop(1,0,latch[0x0c150206]);
  } // measured levels and documented loopback pins
  else out=latch[a];
  return true;
 }
 if(n==4&&a==0x0c121204){out=0xfffffffdu;return true;}
 if(n==4&&a==0x0c121200){out=latch[a];return true;}
 if(n==4&&a==0x0c121208){
  if(!image.model.hotSwap){out=0xff;return true;}
  try{out=panel.readData();}catch(const std::runtime_error& e){throw Stop(e.what());}
  return true;
 }
 if(n==2&&a>=0x0c150420&&a<=0x0c150426&&!(a&1)){
  switch(a&7){case 0:out=cbusFrame;break;case 2:out=cbusCommand|(cbusDone&&(!cbusTimed||tick>=cbusReadyAt)?0x400u:0);break;case 4:out=cbusHigh;break;case 6:out=cbusLow;break;default:return false;}
  return true;
 }
 // NOR array, ID, ready and erase polling.
 for(size_t i=0;i<image.model.flash.size();++i){
  const auto b=image.model.flash[i]; if(a<b.base||uint64_t(a-b.base)+n>b.size)continue;
  syncErase(i);
  auto& e=erase[i];uint32_t offset=a-b.base;
  const uint32_t part=flashPartition(i);
  if(programming(i)&&offset/part==program[i].offset/part){
   // The complement of the datum's bit 7, and bit 6 changing at every read.
   auto& p=program[i];auto status=[&]{p.toggle^=0x40;return uint32_t((~unsigned(p.data)&0x80)|p.toggle);};
   out=status();if(n==1)out=(out>>((offset&1)*8))&255;if(n==4)out|=status()<<16;
   return true;
  }
  auto inSector=[&](uint32_t o){return o>=e.offset&&o-e.offset<e.length;};
  if(e.active&&(e.suspended?inSector(offset):(e.length==b.size||offset/part==e.offset/part))){
   auto status=[&](uint32_t o)->uint32_t{
    if(e.suspended){e.toggle^=4;return 0x80|(e.toggle&4);}
    e.toggle^=inSector(o)?0x44:0x40;
    return 8|(e.toggle&(inSector(o)?0x44:0x40));
   };
   out=status(offset);
   if(n==1)out=(out>>((offset&1)*8))&255;
   if(n==4)out|=status(offset+2)<<16;
   return true;
  }
  if(flashStatus[i]){
   out=n==4?0x00800080u:0x80;return true;
  }
  if(flashState[i]==3){
   if(image.model.hotSwap&&offset/part!=idBank[i])return false; // the other partitions go on giving their contents
   if(n==4){out=b.maker*0x00010001u;return true;} // a line fill repeats word 0
   if(n!=2)throw Stop("NOR ID read width "+hex32(a));
   const auto w=((a-b.base)/2)&255;
   if(w==0)out=b.maker;
   else if(w==1)out=b.device;
   else if(w==0xe)out=(b.maker==1?0x2502:0);
   else if(w==0xf)out=(b.maker==1?0x2500:0);
   else if(w==2)out=sectorLocked(i,offset);
   else if(w==3)out=b.maker==1?0x0040:0;
   else throw Stop("unqualified NOR ID word "+hex32(a));
   return true;
  }
 }
 // No fitted flash on these selects. Open-bus high is a bring-up assumption.
 if((a>=0x06000000&&a<0x08000000)||(image.model.hotSwap&&a>=0x04000000&&a<0x06000000)){out=n==4?0xffffffffu:((1u<<(n*8))-1);return true;}
 if(n==2&&(a==0x0c150004||a==0x0c14f008||a==0x0c14f010)){out=latch[a];return true;}
 if(n==2&&a>=0x0c150008&&a<=0x0c150022&&!(a&1)){
  auto index=(a-0x0c150008)/4;out=groupEnable[index];if(!(a&2))out=uint16_t(~out);return true;
 }
 return false;
}
bool Bus::diagnosticWrite(uint32_t a,unsigned n,uint32_t v){
 if(image.model.hotSwap&&a>=0x0c121000&&a+n<=0x0c121040&&((n==4&&!(a&3))||(n==2&&!(a&1)))){
  auto& word=latch[a&~3u];unsigned shift=(a&2)*8;
  if(n==4)word=v;else word=(word&~(65535u<<shift))|((v&65535u)<<shift);return true;
 }
 if(n==4&&(a==0x08000040||a==0x08000044||a==0x08000050)){memctl[a]=v;return true;}

 if(n==4&&a>=0x0c120060&&a<=0x0c120068&&!(a&3)){
  if(a==0x0c120060)dmaConfig=v;else if(a==0x0c120064)dmaConfig|=v;else dmaConfig&=~v;return true;
 }
 if(n==4&&a>=0x0c120300&&a<0x0c1204c0&&!(a&3)){
  syncDMA();unsigned ch=(a-0x0c120300)/64,r=(a&63)/4;
  // Bit 0 of +04 enables the channel, which ignores its other registers without it.
  if(r==1)dma[ch][1]=v&1;
  else if(dma[ch][1]&1){dma[ch][r]=v;if((r==5||r==8)&&image.model.hotSwap)dma[ch][r]&=~3u;if(r==2)scheduleDMA(ch,v);}
  return true;
 }
 if(n==4&&a>=0x0c120600&&a<0x0c120640&&!(a&3)){
  syncMMC();card.write((a-0x0c120600)/4,v,tick);syncMMC();rescheduleBoard();
  return true;
 }
 if(radio.running&&a>=0x0c100000&&uint64_t(a-0x0c100000)+n<=mdi.memory.size()){radio_dsp_mdi_write(&radio.core,a-0x0c100000,v,int(n));return true;}
 if(a>=0x0c100000&&uint64_t(a-0x0c100000)+n<=mdi.memory.size()){
  unsigned offset=a-0x0c100000;
  for(unsigned j=0;j<n;j++)mdi.memory[offset+j]=uint8_t(v>>(8*j));
  if(offset<0x3f0&&offset+n>0x3e8)mdi.dirty=true;
  return true;
 }
 if(n==2&&a==0x0c14b004){latch[a]=uint16_t(v);if((v&0x500)==0x500&&!radio.wanted)mdi.release(tick);else mdi.running=false;return true;}
 if(n==2&&a>=0x0c150800&&a<0x0c150820&&!(a&1)){
  sim.write(a-0x0c150800,uint16_t(v),tick,groupPending[0]);return true;
 }
 if(n==2&&a>=0x0c150400&&a<0x0c150418&&!(a&1)){
  auto port=a>=0x0c15040c?0x0c15040c:0x0c150400;auto off=a-port;
  if(off==0){latch[a]=uint16_t(v);keysChanged();return true;}
  if(off==2||off==4||off==8||off==10){latch[a]=((latch[a]|(v&255))&~(v>>8))&255;keysChanged();return true;}
 }

 if(a>=0x0d000000&&uint64_t(a)+n<=0x0de00000){++traceWrites;return true;}
 if(a>=0x0de00000&&uint64_t(a)+n<=0x0e000000){
  for(unsigned j=0;j<n;j++){
   unsigned ch=(v>>(8*j))&255;
   if(ch==0xc0)debugLine.clear();
   else if(ch==0xe0||ch==10){if(!debugLine.empty())std::cerr<<"GUEST: "<<debugLine<<"\n";debugLine.clear();}
   else if(ch!=13&&debugLine.size()<256)debugLine.push_back(ch>=32&&ch<127?char(ch):'.');
  }return true;
 }

 if(n==2&&a>=0x0c150500&&a<0x0c150580&&!(a&1)){
  if(fbus.enabled&&a==0x0c150500){fbus.send(uint16_t(v),tick);rescheduleBoard();}
  if(fbus.enabled&&a==0x0c150508)fbus.div=uint16_t(v);
  if(a==0x0c150514)latch[a]&=~v;else latch[a]=uint16_t(v);
  if(a==0x0c150554)audio.put(uint8_t(v>>8),tick);
  if(a==0x0c15055a)audio.burst((v&15)+1,tick);
  if(a==0x0c150554||a==0x0c15055a)rescheduleBoard();
  return true;
 }
 if(n==2&&a>=0x0c150030&&a<=0x0c150036&&!(a&1)){
  if(a&2)latch[a&~2u]&=~v;else latch[a]|=v;return true;
 }

 if(int g=n==2?pendingGroup(a):-1;g>=0){
  syncFrame();groupPending[size_t(g)]&=uint16_t(~v);
  // The UEM's line is a level: it is up again at once while a request is open,
  // so that the next handler on it, such as the phone's charging, sees it too.
  if(g==2)uemLine();
  return true;
 }
 if(n==2&&a>=0x0c150112&&a<=0x0c150118&&!(a&1)){
  syncFrame();switch(a&15){case 2:frameCounter=v;break;case 4:frameReload=v;break;case 6:frameNumber=v;break;case 8:frameCompare=v;break;}return true;}
 if(n==4&&a==0x0c120c0c){gpioOutput|=v;keysChanged();return true;}
 if(n==4&&a==0x0c120c10){gpioOutput&=~v;keysChanged();return true;}
 if(n==4&&a==0x0c120c14){gpioDirection=v;keysChanged();return true;}
 if(n==4&&a==0x0c120c18){gpioConfig=v;return true;}
 if(n==4&&a==0x0c120050)return true;
 if(radio.running&&a>=0x0c010000&&uint64_t(a-0x0c010000)+n<=dspMemory.size()){radio_dsp_sram_write(&radio.core,a-0x0c010000,v,int(n));return true;}
 if(a>=0x0c010000&&uint64_t(a-0x0c010000)+n<=dspMemory.size()){for(unsigned j=0;j<n;j++)dspMemory[a-0x0c010000+j]=uint8_t(v>>(8*j));return true;}
 if(fbus.enabled&&n==2&&(a==0x0c15004a||a==0x0c15004c)&&(v&0x10))fbus.wake=a==0x0c15004c;
 if(n==2&&a==0x0c150006){chipWatchdogEnd=tick+(v&255)*20800000ull+1;rescheduleBoard();}
 if(bootLatch(a,n)){latch[a]=v;return true;}
 if(n==4&&!(a&3)&&bootLatch(a,2)&&bootLatch(a+2,2)){latch[a]=v&65535;latch[a+2]=v>>16;return true;}
 if(n==2&&a==0x0c150000&&(v&0x0c)){
  GuestReset e("guest reset request "+hex32(v)+" reason byte="+hex32(internal[0x28e]));e.cause=uint16_t(v&0x0c);throw e;
 }
 if(n==2&&a==0x0c150002){latch[a]=uint16_t(v|((v&0x78)?0:latch[a]&0x78));
  // Bit 0 lets the cellular DSP go, once ENOS has cleared the mailboxes.
  if((v&1)&&radio.wanted){
   if(!radio.start(dspMemory,image.banks[0],ram,mdi.cell,tick))throw Stop("cellular DSP: out of memory");
   rescheduleBoard();
  }
  return true;}

 if(n==4&&a>=0x0c120100&&a<0x0c120280&&!(a&3)){
  unsigned bank=(a-0x0c120100)/64,off=a&63;
  if(off==4)irqEnable[bank]=v;else if(off==8)irqEnable[bank]|=v;else if(off==12)irqEnable[bank]&=~v;
  else if(off==0x1c)latch[a]=v;else if(off==0x10&&bank<3){} // the end of a source; it follows its device here
  else throw Stop("unqualified interrupt register write "+hex32(a));
  gateIrq();
  return true;
 }
 if(n==4&&a>=0x0c120a00&&a<0x0c120ac0&&!(a&3)){
  auto i=(a-0x0c120a00)/32,off=a&31;syncTimer(i);auto& t=timers[i];
  switch(off){case 4:t.mode=v&3;t.fraction=0;if(t.mode==1)t.served=0;break;
  // Mode 2 takes bit 0 as the flag, mode 0 can only set it, mode 1 ignores it.
  case 8:if(t.mode==2)t.served=v&1;else if(t.mode==0)t.served|=v&1;break;case 12:t.prescale=v&4095;t.fraction=0;break;case 16:t.counter=v;if(t.mode)t.served=0;break;case 24:t.reload=v;break;default:throw Stop("unqualified timer write "+hex32(a));}return true;
 }
 // CBUS bring-up: transaction framing and explicit ADC/power-key responses.
 // Transfers complete immediately; watchdog, battery physics and latency absent.
 if(n==2&&a>=0x0c150420&&a<=0x0c150426&&!(a&1)){
  switch(a&7){
  case 0:cbusFrame=uint16_t(v);break;
  case 2:{
   cbusCommand=v&0x3ff;cbusDone=false;
   if(cbusCommand&0x100){
    unsigned addr=(cbusCommand&255)|((cbusCommand>>1)&256);
    uint32_t result=0;
    if(addr==0x3a){
     // Measured samples of each phone (companion/sense.c); even selector
     // fields are not conversions.
     unsigned field=adcSelect>>11;
     result=(power.model.on||power.timed)?power.adc(field,tick):((field&1)&&field/2<14?power.sense.adc[field/2]:0);
    } else if(addr>=0xa0&&addr<=0xbf)result=bluetooth.read(addr-0xa0,tick,groupPending[3]);
    else if(addr==0x3f)result=(companions[addr]&~2u)|(startKeyHeld||(keypad.held&keyBit(Key::Power))?2u:0u)|(power.model.on&&power.sense.charger?8u:0u);
    else if(addr>=0x3b&&addr<=0x3e){unsigned j=2*(addr-0x3b);result=(unsigned(deviceIdentity[j])<<8)|deviceIdentity[j+1];}
    else if(addr==0x80)result=image.model.values().sensorId;
    else if(addr==0x97)result=image.model.values().sensor97;
    else if(addr==0x8f)result=power.sense.zocus_ref;
    else if(addr==0x95)result=power.sense.zocus_sample;
    else if(addr==0x31||addr==0x32||addr==0x33||addr==0x21){
     uint64_t seconds=rtcSeconds();
     result=addr==0x31?seconds%60:addr==0x32?seconds/60%60:addr==0x33?seconds/3600%24:seconds/86400%256;
    } else if(addr==0x2b||addr==0x2d||addr==0x2f||addr==0x30||(power.timed&&addr==0x39))result=0;
    else if((addr>=0x20&&addr<=0x3f)||(addr>=0x80&&addr<=0x9f)||addr==0x139)result=companions[addr];
    else throw Stop("unqualified CBUS read "+hex32(addr));
    unsigned bits=(cbusFrame&31)+1;
    result &= bits==32?0xffffffffu:(1u<<bits)-1;
    if(traceRTC&&((addr>=0x21&&addr<=0x24)||(addr>=0x31&&addr<=0x36)))
     std::cerr<<"RTC READ reg="<<hex32(addr)<<" bits="<<bits<<" value="<<hex32(result)<<" tick="<<tick<<"\n";
    cbusLow=uint16_t(result);cbusHigh=uint16_t(result>>16);
    cbusDone=true;cbusReadyAt=tick+104*(11+((cbusFrame&31)+1));++cbusTransactions;
   }break;}
  case 4:cbusHigh=uint16_t(v);break;
  case 6:{
    unsigned addr=(cbusCommand&255)|((cbusCommand>>1)&256);
    if(cbusCommand&0x100)throw Stop("CBUS write while read command selected");
    if(!((addr>=0x20&&addr<=0x3f)||(addr>=0x80&&addr<=0xbf)||addr==0x139))throw Stop("unqualified CBUS write "+hex32(addr));
    cbusLow=uint16_t(v);
    unsigned bits=(cbusFrame&31)+1;
    uint32_t value=((uint32_t(cbusHigh)<<16)|cbusLow)&(bits==32?0xffffffffu:(1u<<bits)-1);
    if(traceRTC&&((addr>=0x21&&addr<=0x24)||(addr>=0x31&&addr<=0x36)))
     std::cerr<<"RTC WRITE reg="<<hex32(addr)<<" bits="<<bits<<" value="<<hex32(value)<<" tick="<<tick<<"\n";
    const uint32_t previous=companions[addr];
    if(addr==0x35||addr==0x25)companions[addr]&=~value; // UEM interrupt requests, write one to clear
    else companions[addr]=value;
    if(addr==0x81||addr==0x82||addr==0x85||addr==0x8d){power.current.written(companions,addr,previous,tick);irqNext=0;rescheduleBoard();}
    if(addr==0x23&&(value&0x80)&&!(previous&0x80))
     loadRTCTime(value&31,companions[0x22]&63);
    if(addr==0x21&&value==0)resetRTCDay(); // rtc.dll explicitly clears its hardware day counter.
    if(addr==0x36){rtcInterruptConfigured=true;scheduleRTC();rescheduleBoard();irqNext=0;}
    if(addr==0x21||addr==0x22||addr==0x23){scheduleRTC();rescheduleBoard();}
    if(addr==0x32){
     if(bits!=8)throw PowerOff("UEM watchdog register written with a "+std::to_string(bits)+"-bit frame, supply removed");
     if(!(value&63))throw PowerOff("guest switched the phone off");
     watchdogEnd=tick+(value&63)*watchdogUnit;rescheduleBoard();
    }
    if(addr==0x30){audio.power(value&0x20,tick);rescheduleBoard();}
    if(addr==0x28)sim.power(companions[addr],tick,groupPending[0]);
    if(addr>=0xa0&&addr<=0xbf)bluetooth.write(addr-0xa0,uint16_t(companions[addr]),tick,groupPending[3]);
    if((addr&255)==0x39){adcSelect=uint16_t(companions[addr]);power.select(tick,companions[0x29]==0);}
    if(addr==0x2d||addr==0x2e){if(addr==0x2d){power.pulseStart=tick;power.pulseNumber=0;}power.advance(tick,companions[0x2d],companions[0x2e],companions[0x35]);rescheduleBoard();}
    if(addr>=0xa0&&addr<=0xbf)rescheduleBoard();
    cbusDone=true;cbusReadyAt=tick+104*(11+((cbusFrame&31)+1));++cbusTransactions;break;}

  default:return false;}
  return true;
 }
 if(n==2&&(a==0x0c150034||a==0x0c150036)){if(a==0x0c150034)latch[0x0c150034]|=v;else latch[0x0c150034]&=~v;return true;}
 // Transport capture only: panel timing, command execution and pixels still missing.
 if(n==4&&(a==0x0c121200||a==0x0c121204)){latch[a]=v;return true;}
 if(n==4&&a==0x0c121208){panel.transfer(latch[0x0c121200],v);++lcdTransfers;if(lcdTrace.size()<256)lcdTrace.emplace_back(latch[0x0c121200],v);return true;}
 if(n==2&&(a==0x0c15021c||a==0x0c15021e||a==0x0c150220||a==0x0c150222||a==0x0c150238)){
  latch[a]=v&(a==0x0c15021c?0x7fff:0xffff);return true;
 }
 if(n==2&&a>=0x0c150200&&a<=0x0c150214&&!(a&1)){
  unsigned off=a-0x0c150200;
  if(off==2||off==6)latch[a]|=v&0xffff;
  else if(off==4||off==8)latch[a-2]&=~v;
  else if(off==10||off==12)throw Stop("unqualified GENIO input write");
  else latch[a]=v&0xffff;
  if(off==2||off==4){cardSupply();rescheduleBoard();}
  return true;
 }
 if(image.model.hotSwap&&a>=0x0c004000&&uint64_t(a-0x0c000000)+n<=internal.size()){
  for(unsigned k=0;k<n;k++)internal[a-0x0c000000+k]=uint8_t(v>>(8*k));
  return true;
 }
 if(n==4&&a==0x0c120004){latch[a]=v;if((v&12)==12)latch[0x0c120020]|=1u<<26;if((v&3)==3)latch[0x0c120020]|=1u<<27;if(v&32)latch[0x0c120020]|=1u<<25;return true;}
 if(n==4&&(a==0x0c120014||a==0x0c120018)){
  if(guestClockDivider)for(unsigned i=0;i<5;++i)syncTimer(i);
  if(a==0x0c120014)clockControl|=v;else clockControl&=~v;
  if(guestClockDivider)for(unsigned i=0;i<5;++i)timers[i].fraction%=timerDivisor(i);
  card.setClock((clockControl>>7)&15);return true;
 }
 if(n==4&&(a==0x0c120008||a==0x0c120034||a==0x0c120038)){latch[a]=v;return true;}
 if((n==2||n==4)&&(a==0x0c148000||a==0x0c149000||a==0x0c14a000)){latch[a]=v;return true;}
 for(size_t i=0;i<image.model.flash.size();++i){
  const auto b=image.model.flash[i]; if(a<b.base||uint64_t(a-b.base)+n>b.size)continue;
  ++mapEpoch; // any command may change what the bank returns
  if(n!=2)throw Stop("unsupported NOR write width "+hex32(a));
  auto& state=flashState[i]; auto w=(a-b.base)/2;auto cmd=v&0xffff;
  syncErase(i);auto& e=erase[i];
  if(programming(i))return true; // the part takes no command meanwhile
  if(e.active&&!e.suspended){
   if(cmd==0xb0){e.remaining=e.end-tick;e.suspended=true;e.toggle=0;}
   return true;
  }
  if(e.active&&e.suspended&&state==0&&cmd==0x30){
   e.suspended=false;e.end=tick+e.remaining;e.toggle=0;return true;
  }
  auto writable=[&]()->Bytes&{auto& copy=flashOverlay[i];if(copy.empty())copy=image.banks[i];return copy;};
  if(state==4){
   if(e.active&&a-b.base>=e.offset&&a-b.base-e.offset<e.length){state=0;return true;}
   const bool locked=sectorLocked(i,a-b.base);
   if(locked)++lockedOperations;else{auto& copy=writable();copy[a-b.base]&=uint8_t(v);copy[a-b.base+1]&=uint8_t(v>>8);}state=0;++flashPrograms;
   program[i]={true,a-b.base,uint16_t(v),0,tick+(locked?104:programTicks)};
   if(i==1&&a-b.base>=0x400000)++cDrivePrograms;
   if(tracePMM&&i==0&&a-b.base>=b.size-0x10000)
    std::cerr<<"PMM WORD "<<hex32(a-b.base)<<" "<<hex32(v)<<" at "<<tick<<"\n";
   return true;
  }
  if(cmd==0xf0||cmd==0xff){state=0;flashStatus[i]=false;flashLockSetup[i]=false;lockCycle[i]=0;return true;}
  if(state==0){
   // The firmware issues Intel-style lock/status probes to these parts.
   // The QD's Samsung parts take 0x60 as their own protection command.
   if(cmd==0x60){
    flashLockSetup[i]=true;
    if(lockCycle[i]<2)++lockCycle[i];else sectorOpen[i][sectorAt(i,a-b.base)]=(a-b.base)&0x80;
    return true;
   }
   if(flashLockSetup[i]&&(cmd==0xd0||cmd==1||cmd==0x2f)){flashLockSetup[i]=false;flashStatus[i]=true;return true;}
   if(cmd==0x70){flashStatus[i]=true;return true;}
   if(cmd==0x50){flashStatus[i]=false;return true;}
   if(cmd==0x90||cmd==0xb0||cmd==0x30)return true;
  }
  if(cmd==0xaa&&(w&0x7ff)==0x555&&(state==0||state==5)){state=state==5?6:1;return true;}
  if(cmd==0x55&&(state==1||state==6)&&(w&0x7ff)==0x2aa){state=state==6?7:2;return true;}
  if(state==2&&(w&0x7ff)==0x555){
   if(cmd==0x90){state=3;idBank[i]=(a-b.base)/flashPartition(i);return true;}
   if(cmd==0xc0){flashConfiguration[i]=w;state=0;return true;}
   if(cmd==0xa0){state=4;return true;}
   if(cmd==0x80){state=5;return true;}
  }
  if(state==7&&(cmd==0x30||(cmd==0x10&&(w&0x7ff)==0x555))){
   if(e.active)throw Stop("overlapping NOR erase operations");
   // Top-boot parts: the last 64 KiB is split. The guest itself addresses
   // four 16 KiB sectors there on NEM-4 and eight 8 KiB ones on RH-29.
   uint32_t length=0x10000,offset=a-b.base;
   if(offset>=b.size-0x10000)length=image.model.hotSwap?0x2000:0x4000;
   uint32_t start=offset&~(length-1);
   if(cmd==0x10){start=0;length=b.size;}
   if(cmd==0x30&&sectorLocked(i,start)){++lockedOperations;state=0;program[i]={true,start,0,0,tick+10400};return true;}
   const uint64_t time=eraseTime(length);
   e={true,false,start,std::min<uint32_t>(b.size-start,length),0,tick+time,time};
   flashStatus[i]=false;
   state=0;++flashErases;
   if(traceFlash)std::cerr<<"NOR ERASE bank="<<i<<" "<<hex32(start)<<" length="<<hex32(length)<<" at "<<tick<<" programs="<<flashPrograms<<"\n";
   if(tracePMM&&(i==0&&start>=b.size-0x10000))
    std::cerr<<"PMM ERASE START "<<hex32(start)<<" length="<<hex32(length)<<" at "<<tick<<"\n";
   return true;
  }
  throw Stop("unmodelled NOR command "+hex32(a)+" value="+hex32(v)+" sequence="+std::to_string(state));
 }
 if((a>=0x06000000&&a<0x08000000)||(image.model.hotSwap&&a>=0x04000000&&a<0x06000000))return true;
 if(n==2&&(a==0x0c150004||a==0x0c14f008||a==0x0c14f010)){latch[a]=v&0xffff;return true;}
 if(n==2&&a>=0x0c150008&&a<=0x0c150022&&!(a&1)){
  auto index=(a-0x0c150008)/4;if(a&2)groupEnable[index]|=uint16_t(v);else groupEnable[index]&=uint16_t(~v);return true;
 }
 return false;
}
}
