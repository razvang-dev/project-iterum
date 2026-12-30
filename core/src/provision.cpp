#include "cpu.hpp"
#include <algorithm>
#include <iostream>
#include <utility>
namespace iterum {
bool Bus::cDriveErased() const{
 if(image.banks.size()<2||image.banks[1].size()<0x800000)return false;
 const auto& data=flashOverlay[1].empty()?image.banks[1]:flashOverlay[1];
 return std::all_of(data.begin()+0x400000,data.begin()+0x800000,[](uint8_t v){return v==255;});
}
// A service image omits the phone's initial permanent settings and C:.
// The factory-format request is stored in the per-device volatile overlay,
// not in decoded flash banks. Only seed wholly erased media.
bool Bus::provisionFresh(){
 if(!bringup||image.banks.size()<2||image.banks[0].size()<0x10000||image.banks[1].size()<0x800000)return false;
 if(!flashOverlay[0].empty()||!flashOverlay[1].empty())return false;
 unsigned base=image.banks[0].size()-0x10000;
 auto blank=[](auto b,auto e){return std::all_of(b,e,[](uint8_t v){return v==255;});};
 if(!blank(image.banks[0].begin()+base,image.banks[0].end())||
    !cDriveErased())return false;
 flashOverlay[0]=image.banks[0];
 auto& data=flashOverlay[0];
 const uint8_t active[]={0xf0,0xf0,0xf8,0xff,2,0,'P','M','M','C','A','T',1,0,0,0};
 const uint8_t area[]={0,0,0,0,0xff,0xff,0xff,0xff,2,0,0xff,0xff};
 const uint8_t spare[]={0xf0,0xf0,0xfe,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,0xff,1,0,0,0};
 const uint8_t record[]={0xf4,0xd4,3,0,0x55,0xff,0xff,0xff,2,0,0x2e,0,105,0};
 if(image.model.hotSwap){
  // QD's own initialization trace writes eight 8 KiB catalogue regions.
  // Active area 0 starts at +0, active area 2 at +0xC000; all remaining
  // areas have the native spare header. This is data, not a driver.
  for(unsigned j=0;j<8;j++){
   auto at=data.begin()+base+j*0x2000;
   if(j==0||j==6){
    std::copy(std::begin(active),std::end(active),at);
    std::copy(std::begin(area),std::end(area),at+16);
    if(j==6)at[18]=2;
   }else std::copy(std::begin(spare),std::end(spare),at);
  }
 }else{
  std::copy(std::begin(active),std::end(active),data.begin()+base);
  std::copy(std::begin(area),std::end(area),data.begin()+base+16);
  std::copy(std::begin(spare),std::end(spare),data.begin()+base+0x4000);
 }
 std::copy(std::begin(record),std::end(record),data.begin()+base+0x20);
 std::cerr<<"PROVISION: erased media, volatile PMM format request 105"<<"\n";
 return true;
}
// Native ENOS PMM calendar values are Symbian microseconds (1970-01-01
// is 62168256000000000). Verified against firmware-written dates in 2003,
// 2004, 2005 and 2026. The virtual UEM day count must be re-anchored at
// zero, or rtc.dll can add stale days to the newly programmed calendar.
bool Bus::setRunningClock(std::optional<int64_t> target,int64_t ahead){
 constexpr uint64_t epoch=62168256000000000ull,million=1000000,year=31556952*million;
 constexpr int64_t millennium=946684800; // 2000-01-01
 constexpr size_t kernel=0xf00000,apart=0x64; // the last megabyte is the kernel's
 auto word=[&](size_t a){return little(&ram[a],4);};
 auto wide=[&](size_t a){return uint64_t(word(a+4))<<32|word(a);};
 auto put=[&](size_t a,uint64_t v,unsigned n){for(unsigned k=0;k<n;k++)ram[a+k]=uint8_t(v>>(8*k));};
 auto unknown=[](const char* what){std::cerr<<"CLOCK: "<<what<<" was not recognized\n";return false;};
 // When it was switched on, noted twice.
 size_t noted=0,counter=0;unsigned found=0;
 for(size_t a=kernel;a+16<=kernel+0x100000;a+=4){
  const uint64_t v=wide(a);
  if(v>=epoch&&v<epoch+130*year&&v%million==0&&wide(a+8)==v){noted=a;++found;}
 }
 if(found!=1)return unknown("the time of its start");
 const int64_t on=int64_t((wide(noted)-epoch)/million),now=on-on%86400+int64_t(rtcSeconds()),delta=target?*target-now:ahead;
 // Its ticks, 64 a second since 2000: the lower half in one place, and all of
 // it, already at the next one, in another.
 const uint32_t ticks=uint32_t((now-millennium)*64);found=0;
 for(size_t a=kernel;a+apart+8<=kernel+0x100000;a+=4){
  const uint32_t v=word(a),off=v-ticks+192;
  if(off<384&&word(a+4)==0&&word(a+apart)-v<2&&uint64_t((now-millennium)*64)-wide(a+apart)+192<384){counter=a;++found;}
 }
 if(found!=1)return unknown("its tick counter");
 if(delta<5&&delta>-600)return true; // hidden stretches run faster than real time
 // Backward, everything it waits for would be that much later.
 if(delta<0){std::cerr<<"CLOCK: "<<-delta<<" s ahead, not set back\n";return false;}
 for(size_t a=kernel;a<kernel+0x100000;a+=4)if(word(a)-uint32_t(now-millennium)+2<4)put(a,word(a)+uint32_t(delta),4); // whole seconds since 2000
 put(counter,word(counter)+uint32_t(delta*64),4);put(counter+apart,wide(counter+apart)+uint64_t(delta*64),8);
 const uint64_t v=epoch+uint64_t(on+delta)*million;put(noted,v,8);put(noted+8,v,8);
 rtcBase=uint64_t(now+delta-((on+delta)-(on+delta)%86400));rtcFraction=rtcSubticks();rtcAnchorTick=tick;
 ++restlessReads;scheduleRTC();rescheduleBoard();irqNext=0;
 std::cerr<<"CLOCK: moved by "<<delta<<" s\n";return true;
}
void Bus::syncStartupClockAt(int year,int month,int day,int hour,int minute,int second){
 auto leap=[](int y){return y%4==0&&(y%100!=0||y%400==0);};
 auto daysIn=[&](int y,int m){const int lengths[]={31,28,31,30,31,30,31,31,30,31,30,31};return lengths[m-1]+(m==2&&leap(y));};
 if(year<1970||year>2099||month<1||month>12||day<1||day>daysIn(year,month)||hour<0||hour>23||minute<0||minute>59||second<0||second>59)
  throw Stop("startup clock: host calendar outside qualified 1970..2099 range");
 int64_t days=0;
 for(int y=1970;y<year;y++)days+=365+leap(y);
 for(int m=1;m<month;m++)days+=daysIn(year,m);
 days+=day-1;
 const uint64_t seconds=uint64_t(hour*3600+minute*60+second);
 const uint64_t time=62168256000000000ull+(uint64_t(days)*86400+seconds)*1000000ull;
 if(!bringup||image.banks.empty()||image.banks[0].size()<0x10000)
  throw Stop("startup clock: no qualified handset PMM");
 const auto& data=flashOverlay[0].empty()?image.banks[0]:flashOverlay[0];
 const size_t base=data.size()-0x10000, step=image.model.hotSwap?0x2000:0x4000;
 const uint8_t active[]={0xf0,0xf0,0xf8,0xff,2,0,'P','M','M','C','A','T',1,0,0,0};
 const uint8_t area[]={0,0,0,0,0xff,0xff,0xff,0xff,2,0,0xff,0xff};
 const uint8_t freshRecord[]={0xf4,0xd4,3,0,0x55,0xff,0xff,0xff,2,0,0x2e,0,105,0};
 std::array<size_t,2> date{};
 size_t activeArea=0, end=0; bool foundArea=false;
 for(size_t o=base;o<data.size();o+=step){
  if(!std::equal(std::begin(active),std::end(active),data.begin()+o)||
     !std::equal(std::begin(area),std::end(area),data.begin()+o+16))continue;
  if(foundArea)throw Stop("startup clock: multiple PMM calendar catalogues");
  activeArea=o;foundArea=true;
  size_t x=32;
  for(;x+12<=step;){
   const auto* p=data.data()+o+x;
   if(little(p,2)==0xffff){end=x;break;}
   const auto tag=little(p,2), sub=little(p+2,2), length=little(p+8,2), next=little(p+10,2);
   if(next!=x+12+length||next>step)throw Stop("startup clock: invalid PMM record chain");
   if(tag==0xd4f4&&sub<2){
    if(length!=8||little(p+4,4)!=0xffffff55||date[sub])throw Stop("startup clock: invalid or duplicate native calendar record");
    date[sub]=o+x+12;
   }
   x=next;
  }
 }
 if(!foundArea||!end)throw Stop("startup clock: native PMM catalogue not recognized");
 const bool fresh=!date[0]&&!date[1]&&cDriveErased()&&end==0x2e&&
  std::equal(std::begin(freshRecord),std::end(freshRecord),data.begin()+activeArea+32)&&
  std::all_of(data.begin()+activeArea+end,data.begin()+activeArea+step,[](uint8_t v){return v==255;});
 if(!fresh&&(!date[0]||!date[1]))throw Stop("startup clock: native calendar records missing (complete first boot with sync off)");
 // All checks finish before modifying a private overlay. This is optional
 // host service programming of the two clock records, not NOR bus writes
 // from the guest and not changes to firmware, C:, or the mounted card.
 if(flashOverlay[0].empty())flashOverlay[0]=image.banks[0];
 auto& out=flashOverlay[0];
 if(fresh){
  for(unsigned i=0;i<2;i++){
   const size_t at=activeArea+end;
   const uint8_t header[]={0xf4,0xd4,uint8_t(i),0,0x55,0xff,0xff,0xff,8,0,uint8_t(end+20),uint8_t((end+20)>>8)};
   std::copy(std::begin(header),std::end(header),out.begin()+at);
   date[i]=at+12;end+=20;
  }
 }
 for(auto at:date)for(unsigned j=0;j<8;j++)out[at+j]=uint8_t(time>>(j*8));
 rtcBase=seconds;rtcFraction=0;rtcAnchorTick=tick;
 companions[0x24]=0xc0;
 ++mapEpoch;scheduleRTC();rescheduleBoard();
 std::cerr<<"CLOCK SYNC: startup local "<<year<<"-"<<month<<"-"<<day<<" "<<hour<<":"<<minute<<":"<<second<<" (native PMM calendar + UEM RTC; no guest service)\n";
}

}
