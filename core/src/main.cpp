#include "integrity.hpp"
#include "firmware.hpp"
#include "ecp_identity.hpp"
#include "cpu.hpp"
#include "network.hpp"
#include "imei.hpp"
#include "audio_mix.hpp"
#include "snapshot.hpp"
#include <iostream>
#include <atomic>
#include <thread>
#include <iomanip>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <cstring>
#include <vector>
#include <algorithm>
#include <charconv>
#include <memory>
#include "storage_bridge.hpp"
#include <chrono>
#include <ctime>
#include <functional>
// Collects the phone's audio (16-bit mono, 48 kHz) while the guest runs, for
// an optional WAV sink. Enabled by ITERUM_AUDIO=<file>; off, it costs nothing.
struct AudioCapture {
 // Tones/DevSound (mdi.sound), the audio DSP's decoded output (bus.audio) and
 // the cellular DSP's own output, when it runs its own program (bus.radio).
 iterum::AudioMixer mixer{3};
 std::vector<int16_t>& pcm=mixer.pcm;
 void drain(iterum::Bus& bus,uint64_t now){
  int16_t v[4096];int n;
  while((n=bus.mdi.sound.take(v,4096))>0)mixer.add(0,v,n);
  while((n=bus.audio.audio(v,4096))>0)mixer.add(1,v,n);
  while((n=bus.radio.audio(v,4096))>0)mixer.add(2,v,n);
  mixer.run(now);
 }
};
static void writeWav(const std::string& path,const std::vector<int16_t>& pcm){
 std::ofstream f(path,std::ios::binary);
 const uint32_t rate=48000,dataBytes=uint32_t(pcm.size()*2);
 auto w32=[&](uint32_t v){char b[4]={char(v),char(v>>8),char(v>>16),char(v>>24)};f.write(b,4);};
 auto w16=[&](uint16_t v){char b[2]={char(v),char(v>>8)};f.write(b,2);};
 f.write("RIFF",4);w32(36+dataBytes);f.write("WAVE",4);
 f.write("fmt ",4);w32(16);w16(1);w16(1);w32(rate);w32(rate*2);w16(2);w16(16);
 f.write("data",4);w32(dataBytes);
 f.write(reinterpret_cast<const char*>(pcm.data()),dataBytes);
}
// Strict decimal settings; reject missing, negative, overflow and trailing text.
static uint32_t boundedSetting(const std::string& token,uint32_t low,uint32_t high,const char* name){
 uint32_t value=0;auto result=std::from_chars(token.data(),token.data()+token.size(),value);
 if(result.ec!=std::errc()||result.ptr!=token.data()+token.size()||value<low||value>high)
  throw std::invalid_argument(std::string(name)+" must be "+std::to_string(low)+".."+std::to_string(high));
 return value;
}
// One default virtual phone per board + exact decoded firmware + name.
// Do not store writable phone state alongside the immutable firmware.
static std::filesystem::path defaultPhoneState(const iterum::Image& image,const std::string& board){
 namespace fs=std::filesystem;
 fs::path root;
 if(const char* d=std::getenv("ITERUM_STATE_DIR")){if(!*d)throw iterum::Stop("ITERUM_STATE_DIR is empty");root=d;}
#ifdef _WIN32
 else if(const char* d=std::getenv("LOCALAPPDATA")){if(*d)root=fs::path(d)/"ITERUM"/"devices";}
#else
 else if(const char* d=std::getenv("XDG_STATE_HOME");d&&*d)root=fs::path(d)/"iterum"/"devices";
 else if(const char* d=std::getenv("HOME");d&&*d)root=fs::path(d)/".local"/"state"/"iterum"/"devices";
#endif
 if(root.empty())throw iterum::Stop("cannot find a private profile directory; set ITERUM_STATE_DIR or ITERUM_FLASH_STATE");
 if(!root.is_absolute())throw iterum::Stop("ITERUM_STATE_DIR must be absolute");
 std::string name="default";
 if(const char* n=std::getenv("ITERUM_DEVICE_PROFILE"))name=n;
 if(name.empty()||name.size()>64||name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")!=std::string::npos)
  throw iterum::Stop("ITERUM_DEVICE_PROFILE must contain 1..64 letters, digits, underscores or hyphens");
 // Same content selects the same device even after moving or renaming files.
 uint64_t h=14695981039346656037ull;
 for(const auto& bank:image.banks)for(auto b:bank)h=(h^b)*1099511628211ull;
 for(auto b:image.bluetooth)h=(h^b)*1099511628211ull;
 std::ostringstream id;id<<std::hex<<std::setfill('0')<<std::setw(16)<<h;
 auto dir=root/board/id.str();fs::create_directories(dir);
 return dir/(name+".iflash");
}
// A profile has a single writer. An abandoned lock requires explicit
// inspection/removal; never assume an active phone can be overwritten.
struct PhoneLock {
 std::filesystem::path path;
 explicit PhoneLock(const std::string& state):path(state+".lock"){
  if(!std::filesystem::create_directory(path))
   throw iterum::Stop("phone profile already in use (or stale lock): "+path.string());
 }
 ~PhoneLock(){std::error_code ec;std::filesystem::remove(path,ec);}
 PhoneLock(const PhoneLock&)=delete;PhoneLock& operator=(const PhoneLock&)=delete;
};
static void syncStartupClock(iterum::Bus& bus){
 const std::time_t wall=std::time(nullptr);std::tm local{};
#ifdef _WIN32
 if(localtime_s(&local,&wall))throw iterum::Stop("startup clock: host local time unavailable");
#else
 if(!localtime_r(&wall,&local))throw iterum::Stop("startup clock: host local time unavailable");
#endif
 bus.syncStartupClockAt(local.tm_year+1900,local.tm_mon+1,local.tm_mday,local.tm_hour,local.tm_min,local.tm_sec);
}
static bool syncRunningClock(iterum::CPU& cpu){
 const std::time_t wall=std::time(nullptr);std::tm local{};
#ifdef _WIN32
 if(localtime_s(&local,&wall))return false;
 const int64_t seconds=_mkgmtime(&local);
#else
 if(!localtime_r(&wall,&local))return false;
 const int64_t seconds=timegm(&local);
#endif
 cpu.bus.tick=cpu.boardTime();return cpu.bus.setRunningClock(seconds);
}
// Live control on standard input, one command a line. Ticks are nominal
// 104 MHz board ticks regardless of OC; with ITERUM_TIMING=cycles or flat, run
// counts instructions instead.
//   run TICKS | key NAME [TICKS HELD] | hold NAME | release NAME | oc MULTIPLIER
//   card eject|insert | mark | shot FILE | restart | quit
//   card browse-eject | browse-insert | set ITERUM_CARD_* VALUE   (set: while removed for Browse)
//   card prepare FILE | card prepared   settles a game card's ID and nokia.dat beside the running phone (may write FILE); PREPARED none|busy|done PERCENT
//   card open FILE | card close   any card in and out of a running QD, whatever it was started with
//   sound FILE    the sound since the last call: 48 kHz 16-bit mono samples; the first call starts it
//   frame         prints FRAME BYTES, then the raw picture: 16-bit little-endian 4:4:4 pixels
//   pcm           like sound, on standard output: PCM BYTES, then the samples
//   save          writes the phone's flash, clock and card as quit does, and goes on
//   clock         sets the running phone to the date and time of this computer
//   freeze FILE   writes the whole running phone to FILE, to be thawed by ITERUM_THAW
//   drop          ends without writing anything: phone and card stay as last saved
//   stats         prints STATS BOARD_TICKS FRAMES PIXELS: what the phone has drawn so far
//   view MODE ZOOM GRID TONE FILE   the screen through a filter of its own; shot is unaffected
// False if everything since the last save is to be forgotten.
static bool control(iterum::CPU& cpu,uint64_t limit,const iterum::DisplaySettings& display,AudioCapture* cap,const std::function<void(const std::string&)>& browseCard,const std::function<void()>& save,bool startupSync,const std::string& settings){
 std::string line;uint32_t held=0;auto& bus=cpu.bus;
 AudioCapture live;size_t soundSent=0; // for a frontend that plays it
 const bool storageEnabled=std::getenv("ITERUM_STORAGE_BRIDGE")&&std::string(std::getenv("ITERUM_STORAGE_BRIDGE"))=="1";
 if(storageEnabled&&cpu.cacheData)throw iterum::Stop("storage bridge incompatible with functional cache");
 iterum::StorageBridge storage(cpu);
 bool pcSync=false; // explicit developer-only live native service command
 auto lastSync=std::chrono::steady_clock::time_point::min();
 uint64_t syncEpoch=~0ull;
 auto syncClock=[&](){
  if(!pcSync||!storageEnabled)return;
  if(syncEpoch!=bus.restarts){lastSync=std::chrono::steady_clock::time_point::min();syncEpoch=bus.restarts;}
  const auto now=std::chrono::steady_clock::now();
  if(lastSync!=std::chrono::steady_clock::time_point::min()&&now-lastSync<std::chrono::seconds(30))return;
  if(!storage.idle())return; // no service until the optional app has started
  lastSync=now;
  try{
   iterum::Bytes q(16,0);q[0]=10;
   auto old=storage.request(q,limit);
   if(old.error||old.data.size()!=24)throw std::invalid_argument("guest clock query failed");
   const std::time_t wall=std::time(nullptr);std::tm local{};
#ifdef _WIN32
   if(localtime_s(&local,&wall))throw std::invalid_argument("host local time unavailable");
#else
   if(!localtime_r(&wall,&local))throw std::invalid_argument("host local time unavailable");
#endif
   std::tm guest{};guest.tm_year=int(iterum::little(old.data.data(),4))-1900;guest.tm_mon=int(iterum::little(old.data.data()+4,4))-1;guest.tm_mday=int(iterum::little(old.data.data()+8,4));
   guest.tm_hour=int(iterum::little(old.data.data()+12,4));guest.tm_min=int(iterum::little(old.data.data()+16,4));guest.tm_sec=int(iterum::little(old.data.data()+20,4));guest.tm_isdst=-1;
   const auto guestTime=std::mktime(&guest);
   if(guestTime!=std::time_t(-1)&&std::abs(std::difftime(wall,guestTime))<=2)return;
   // Delegate calendar conversion and RTC writes to the original Symbian APIs.
   q.resize(1088-28+24,0);q[8]=1;q[12]=24;
   uint32_t date[]={uint32_t(local.tm_year+1900),uint32_t(local.tm_mon+1),uint32_t(local.tm_mday),uint32_t(local.tm_hour),uint32_t(local.tm_min),uint32_t(local.tm_sec)};
   for(unsigned k=0;k<6;k++)for(unsigned j=0;j<4;j++)q[1088-28+k*4+j]=uint8_t(date[k]>>(8*j));
   auto result=storage.request(q,limit);
   if(result.error)throw std::invalid_argument("guest rejected PC time: "+std::to_string(result.error));
   std::cerr<<"CLOCK SYNC: applied host local date/time through Symbian\n";
  }catch(const std::invalid_argument& e){std::cerr<<"CLOCK SYNC: "<<e.what()<<"\n";}
 };
 std::cout<<std::dec<<"READY "<<cpu.boardTime()<<std::endl;
 while(std::getline(std::cin,line)){
  std::istringstream in(line);std::string word,name;in>>word;
  try{
   if(word=="quit")break;
   if(word=="drop")return false;
   if(word=="run"){uint64_t t=0;in>>t;if(cpu.boardTime()+t>limit){std::cout<<"LIMIT"<<std::endl;break;}while(t){uint64_t p=cap?std::min<uint64_t>(t,16000000ull):t;cpu.run(p);t-=p;if(cap)cap->drain(bus,cpu.boardTime());}syncClock();}
   else if(word=="key"){uint64_t t=15600000;in>>name;if(!(in>>t))t=15600000;bus.keypad.press(iterum::keyNamed(name),cpu.boardTime()+1,t);bus.rescheduleBoard();}
   else if(word=="hold"||word=="release"){in>>name;auto b=iterum::keyBit(iterum::keyNamed(name));held=word=="hold"?held|b:held&~b;bus.tick=cpu.boardTime();bus.setKeys(held);}
   else if(word=="restart"){
    std::string mode,extra;
    if(in>>mode){if((mode!="sync"&&mode!="nosync")||(in>>extra))throw std::invalid_argument("restart [sync|nosync]");startupSync=mode=="sync";}
    std::cerr<<"RESTART: by the operator\n";bus.tick=cpu.boardTime();bus.restart(4);cpu.reset();
    if(startupSync){
     try{syncStartupClock(bus);}
     catch(const iterum::Stop& e){throw std::invalid_argument(std::string(e.what())+"; phone restarted without clock synchronization");}
    }
   }
   else if(word=="shot"){std::getline(in>>std::ws,name);if(name.empty())throw std::invalid_argument("shot requires a filename");iterum::savePPM(iterum::present(bus.panel.pixels,display),name);}
   else if(word=="frame"){
    const auto& p=bus.panel.pixels;std::string raw(p.size()*2,0);
    for(size_t k=0;k<p.size();k++){raw[2*k]=char(p[k]);raw[2*k+1]=char(p[k]>>8);}
    std::cout<<"FRAME "<<raw.size()<<"\n";std::cout.write(raw.data(),std::streamsize(raw.size()));
   }
   else if(word=="save"){save();}
   else if(word=="clock"){if(!syncRunningClock(cpu))throw std::invalid_argument("the running clock cannot be set; restart the phone");}
   else if(word=="freeze"){std::getline(in>>std::ws,name);if(name.empty())throw std::invalid_argument("freeze FILE");save();iterum::Snapshot::freeze(cpu,settings,name);}
   else if(word=="sound"||word=="pcm"){
    const bool piped=word=="pcm";
    if(!piped&&(!std::getline(in>>std::ws,name)||name.empty()))throw std::invalid_argument("sound requires a filename");
    if(!cap){ // nothing captured so far: begin now, not with silence since power-on
     live.drain(bus,0);live.mixer=iterum::AudioMixer{3};
     const auto now=cpu.boardTime();live.mixer.made=now/104000000*48000+now%104000000*48000/104000000;cap=&live;
    }
    cap->drain(bus,cpu.boardTime());auto& pcm=cap->pcm;
    std::string bytes;bytes.reserve((pcm.size()-soundSent)*2);
    for(size_t k=soundSent;k<pcm.size();k++){const auto v=uint16_t(pcm[k]);bytes+=char(v);bytes+=char(v>>8);}
    if(piped){std::cout<<"PCM "<<bytes.size()<<"\n";std::cout.write(bytes.data(),std::streamsize(bytes.size()));}
    else{std::ofstream out(name,std::ios::binary);out.write(bytes.data(),std::streamsize(bytes.size()));if(!out)throw std::invalid_argument("sound file write failed");}
    if(cap==&live)pcm.clear();else soundSent=pcm.size();
   }
   else if(word=="view"){
    iterum::DisplaySettings view;
    if(!(in>>view.mode>>view.zoom>>view.grid>>view.tone)||!std::getline(in>>std::ws,name)||name.empty())throw std::invalid_argument("view nearest|smooth|lcd|smooth-lcd ZOOM GRID TONE FILE");
    iterum::savePPM(iterum::present(bus.panel.pixels,view),name);
   }
   else if(word=="battery"){
    std::string config;std::getline(in,config);
    if(config.find_first_not_of(" \t")==std::string::npos)throw std::invalid_argument("battery charge P | charger on/off | load MA | off");
    bus.power.configure(config,cpu.boardTime());bus.rescheduleBoard();
   }
   else if(word=="packet"){
    in>>name;if(!bus.mdi.packetCell)throw std::invalid_argument("enable ITERUM_GPRS first");
    if(name=="read"){std::cout<<"PACKET";if(!bus.mdi.packetOutput.empty()){for(auto v:bus.mdi.packetOutput.front())std::cout<<" "<<std::hex<<std::setw(2)<<std::setfill('0')<<unsigned(v);bus.mdi.packetOutput.pop_front();}std::cout<<std::dec<<"\n";}
    else if(name=="send"){iterum::Bytes b;std::string h;while(in>>h){if(h.size()!=2||h.find_first_not_of("0123456789abcdefABCDEF")!=std::string::npos||b.size()>=1500)throw std::invalid_argument("packet send HEX BYTE(S), maximum 1500");b.push_back(uint8_t(std::stoul(h,nullptr,16)));}if(b.empty()||ng_gprs_ip_in(&bus.mdi.packet.gprs,b.data(),uint32_t(b.size()))!=1)throw std::invalid_argument("packet not accepted: no active PDP context or queue full");}
    else throw std::invalid_argument("packet send HEX BYTE(S) | packet read");
   }
   else if(word=="fbus"){
    in>>name;if(!bus.fbus.enabled)throw std::invalid_argument("enable ITERUM_FBUS first");
    if(name=="send"){iterum::Bytes b;std::string h;while(in>>h){if(h.size()!=2||h.find_first_not_of("0123456789abcdefABCDEF")!=std::string::npos||b.size()>=4096)throw std::invalid_argument("fbus send HEX BYTE(S), maximum 4096");b.push_back(uint8_t(std::stoul(h,nullptr,16)));}if(!bus.fbus.feed(b,cpu.boardTime(),bus.groupPending[1]))throw std::invalid_argument("FBUS receive queue full");bus.irqNext=0;bus.rescheduleBoard();}
    else if(name=="read"){std::cout<<"FBUS";while(!bus.fbus.outgoing.empty()){std::cout<<" "<<std::hex<<std::setw(2)<<std::setfill('0')<<unsigned(bus.fbus.outgoing.front());bus.fbus.outgoing.pop_front();}std::cout<<std::dec<<"\n";}
    else throw std::invalid_argument("fbus send HEX BYTE(S) | fbus read");
   }
   else if(word=="stats"){std::cout<<"STATS "<<std::dec<<cpu.boardTime()<<" "<<bus.panel.frames<<" "<<bus.panel.pixelsWritten
    <<" "<<bus.card.blocksRead<<" "<<bus.card.blocksWritten<<" "<<cpu.idleSkipped<<std::endl;}
   else if(word=="trace"){std::string what,on;in>>what>>on;if(what!="mmc"||(on!="on"&&on!="off"))throw std::invalid_argument("trace mmc on|off");bus.card.traceMMC=on=="on";}
   else if(word=="mark"){std::cerr<<"FPSMARK retired="<<cpu.retired<<" pixels="<<bus.panel.pixelsWritten<<" oc="<<cpu.overclock()<<" board_ticks="<<cpu.boardTime()<<"\n";}
   else if(word=="oc"){std::string token,extra;if(!(in>>token)||(in>>extra))throw std::invalid_argument("usage: oc MULTIPLIER (1..64)");cpu.setOverclock(boundedSetting(token,1,iterum::CPU::maxOverclock,"OC multiplier"));std::cerr<<"OVERCLOCK x"<<cpu.overclock()<<" board_ticks="<<cpu.boardTime()<<"\n";}
   else if(word=="storage"){
    if(!storageEnabled)throw std::invalid_argument("enable ITERUM_STORAGE_BRIDGE=1 and open the native helper");
    in>>name;
    if(name=="status"){std::cout<<"STORAGE "<<(storage.idle()?"READY":"UNAVAILABLE")<<"\n";}
    else {
     if(name.empty()||name.size()%2||name.size()>8136||name.find_first_not_of("0123456789abcdefABCDEF")!=std::string::npos)
      throw std::invalid_argument("storage request must be bounded hexadecimal");
     iterum::Bytes packet;for(size_t j=0;j<name.size();j+=2)packet.push_back(uint8_t(std::stoul(name.substr(j,2),nullptr,16)));
     auto response=storage.request(packet,limit);
     std::cout<<std::dec<<"STORAGE "<<response.error<<" "<<response.arg<<" ";
     for(auto b:response.data)std::cout<<std::hex<<std::setw(2)<<std::setfill('0')<<unsigned(b);
     std::cout<<std::dec<<"\n";
    }
   }
   else if(word=="clocksync"){
    if(!storageEnabled)throw std::invalid_argument("PC clock sync requires the native storage service");
    in>>name;if(name!="on"&&name!="off")throw std::invalid_argument("clocksync on|off");
    pcSync=name=="on";lastSync=std::chrono::steady_clock::time_point::min();
    if(pcSync)syncClock();
   }
   else if(word=="card"){
    in>>name;
    if(name=="prepare"){std::string path;std::getline(in>>std::ws,path);if(path.empty())throw std::invalid_argument("card prepare FILE");browseCard("prepare "+path);}
    else if(name=="open"){std::string path;std::getline(in>>std::ws,path);if(path.empty())throw std::invalid_argument("card open FILE");browseCard("open "+path);}
    else if(name=="set"){std::string rest;std::getline(in>>std::ws,rest);browseCard("set "+rest);}
    else if(name=="browse-eject"||name=="browse-insert"||name=="status"||name=="close"||name=="prepared"){browseCard(name);}
    else{browseCard("raw-check");bool ok=name=="eject"?bus.removeCard():name=="insert"?bus.insertCard():(throw std::invalid_argument("card eject|insert|browse-eject|browse-insert|status"),false);
     if(!ok)throw std::invalid_argument(bus.card.fitted?"only the QD can swap a card while running; the NEM-4 slot is under the battery":"no card is loaded");}
   }
   else if(!word.empty())throw std::invalid_argument("unknown command "+word);
   std::cout<<std::dec<<"OK "<<cpu.boardTime()<<std::endl;
  }catch(const std::invalid_argument& e){std::cout<<"ERROR "<<e.what()<<std::endl;}
 }
 return true;
}
int main(int n,char**v){try{
 // Frontends can calculate a canonical IMEI without booting or loading firmware.
 if(n>1&&std::string(v[1])=="--imei"){
  if(n!=3)throw std::invalid_argument("usage: iterum --imei 14_OR_15_DIGITS");
  std::cout<<iterum::normalizeImei(v[2])<<"\n";return 0;
 }
 if(n<4){std::cerr<<"Project ITERUM INTERNAL | RazvanG\nusage: iterum --imei 14_OR_15_DIGITS\n       iterum --identify nem4|rh29|rh47 MCU PPM|-\n       iterum nem4|rh29|rh47 MCU PPM|- [output.bin] [instruction-limit] [controller|bringup] [capture.ppm] [nearest|smooth|lcd|smooth-lcd] [zoom] [grid] [tone]\n";return 1;}
 if(std::string(v[1])=="--identify"){
  if(n!=5)throw std::invalid_argument("usage: iterum --identify nem4|rh29|rh47 MCU PPM|-");
  const auto f=iterum::loadFirmware(v[2],v[3],v[4]);
  std::cout<<"board="<<f.board<<"\nlabel="<<f.label()<<"\nversion="<<f.version<<"\nromcheck="<<(f.bootable?"pass":"fail")<<"\ndetail="<<f.detail<<"\n";return 0;
 }
 auto firmware=iterum::loadFirmware(v[1],v[2],v[3]);auto& i=firmware.image;
 std::cout<<"FIRMWARE: "<<firmware.label()<<(firmware.version.empty()?"":", "+firmware.version)<<" ("<<firmware.detail<<")\n";
 std::cout<<i.model.name<<" records="<<i.blocks<<" bluetooth="<<i.bluetooth.size()<<" bytes\n";
 for(auto b:i.model.flash)std::cout<<"flash 0x"<<std::hex<<b.base<<" size 0x"<<b.size<<"\n";
 std::cout<<"Reset word: 0x"<<iterum::little(i.banks[0].data(),4)<<"\n";
 std::cout<<"Coded area: 0x"<<iterum::little(i.banks[0].data()+0x174,4)<<"..0x"<<iterum::little(i.banks[0].data()+0x178,4)<<" key=0x"<<iterum::little(i.banks[0].data()+0x17c,4)<<"\n";
 const bool bringup=n>6&&std::string(v[6])=="bringup";
 std::string flashPath;
 std::unique_ptr<PhoneLock> profileLock;
 bool advanceRTC=true,startupSync=false;
 if(bringup){
  const char* fresh=std::getenv("ITERUM_FRESH");const std::string mode=fresh?fresh:"0";
  if(mode!="0"&&mode!="1")throw iterum::Stop("ITERUM_FRESH must be 0 or 1");
  const char* overridePath=std::getenv("ITERUM_FLASH_STATE");
  if(mode=="1"&&overridePath)throw iterum::Stop("ITERUM_FRESH and ITERUM_FLASH_STATE are mutually exclusive");
  if(mode=="0"){
   if(overridePath){if(!*overridePath)throw iterum::Stop("ITERUM_FLASH_STATE is empty");flashPath=std::filesystem::absolute(overridePath).string();}
   else flashPath=defaultPhoneState(i,firmware.board).string();
  }else std::cerr<<"PHONE: disposable fresh mode (not saved)\n";
  const char* rtc=std::getenv("ITERUM_RTC_MODE");const std::string rtcMode=rtc?rtc:"elapsed";
  if(rtcMode!="elapsed"&&rtcMode!="deterministic")throw iterum::Stop("ITERUM_RTC_MODE must be elapsed or deterministic");
  advanceRTC=rtcMode=="elapsed";
  const char* sync=std::getenv("ITERUM_SYNC_PC_CLOCK");const std::string syncMode=sync?sync:"0";
  if(syncMode!="0"&&syncMode!="1")throw iterum::Stop("ITERUM_SYNC_PC_CLOCK must be 0 or 1");
  startupSync=syncMode=="1";
 }
 const char* flashState=flashPath.empty()?nullptr:flashPath.c_str();
 auto same=[](const char* a,const char* b){
  namespace fs=std::filesystem;
  return fs::weakly_canonical(a)==fs::weakly_canonical(b)||(fs::exists(a)&&fs::exists(b)&&fs::equivalent(a,b));
 };
 if(n>4&&(same(v[4],v[2])||same(v[4],v[3])))throw iterum::Stop("ROM output must be separate from input MCU/PPM");
 if(n>7&&(same(v[7],v[2])||same(v[7],v[3])||same(v[7],v[4])))throw iterum::Stop("capture must be separate from firmware");
 if(flashState){
  namespace fs=std::filesystem;
  // None of the profile files may alias firmware, card, captures or audio
  // output. Refuse unexpected file types, even dangling symlinks.
  const std::string clock=flashPath+".clock";
  for(const auto& target:{flashPath,clock,flashPath+".tmp",clock+".tmp",flashPath+".lock"}){
   for(int k=2;k<=4&&k<n;k++)if(same(target.c_str(),v[k]))throw iterum::Stop("phone profile must be separate from firmware");
   if(n>7&&same(target.c_str(),v[7]))throw iterum::Stop("phone profile must be separate from capture");
   for(const char* setting:{"ITERUM_CARD","ITERUM_AUDIO","ITERUM_DUMP_PMM","ITERUM_ADSP_FIRMWARE"}){
    if(const char* input=std::getenv(setting);input&&*input&&same(target.c_str(),input))
     throw iterum::Stop("phone profile conflicts with "+std::string(setting));
   }
   if(const char* card=std::getenv("ITERUM_CARD");card&&*card){
    for(const char* suffix:{".tmp",".iterum-cid",".iterum-cid.tmp",".iterum-recovered-cid",".iterum-recovered-cid.tmp"}){
     const auto side=std::string(card)+suffix;
     if(same(target.c_str(),side.c_str()))throw iterum::Stop("phone profile conflicts with MMC sidecar");
    }
   }
   if(target==flashPath||target==clock){
    const auto st=fs::symlink_status(target);
    if(st.type()!=fs::file_type::not_found&&!fs::is_regular_file(st))
     throw iterum::Stop("phone profile state must be a regular file");
   }else if(target!=flashPath+".lock"&&fs::symlink_status(target).type()!=fs::file_type::not_found)
     throw iterum::Stop("phone profile has a pending temporary file; inspect before retrying");
  }
  profileLock=std::make_unique<PhoneLock>(flashPath);
  if(!fs::exists(flashPath)&&fs::exists(clock))throw iterum::Stop("orphaned RTC state; preserve and inspect the phone profile");
  std::cerr<<"PHONE PROFILE: "<<flashPath<<"\n";
 }
 if(n>4)i.dump(v[4]);
 if(n>5){
 // Every capture uses these. RazvanG's LCD filter unless told otherwise.
 iterum::DisplaySettings display;if(n>8)display.mode=v[8];if(n>9)display.zoom=std::stoul(v[9]);if(n>10)display.grid=std::stoul(v[10]);if(n>11)display.tone=std::stoul(v[11]);
 auto& network=iterum::NetworkProfile::current(); // before the SIM is made
 if(const char* code=std::getenv("ITERUM_SIM")){ // set the SIM/home identity
  network.identity(code);
  if(!network.isTestAccepted())std::cerr<<"SIM: note: the supplied firmware accepts only test SIMs (MCC 001, MNC 00-09); "
   <<network.home.mcc<<" "<<network.home.mnc<<" will be shown as \"SIM card rejected\"\n";
 }
 if(const char* code=std::getenv("ITERUM_ROAMING"))network.roam(code); // visit another network
 std::cout<<"Virtual network profile: "<<network.label()<<"\n";
 uint32_t ramMiB=16,overclock=1;
 if(const char* r=std::getenv("ITERUM_RAM"))ramMiB=boundedSetting(r,16,32,"ITERUM_RAM (MiB)");
 if(const char* o=std::getenv("ITERUM_OC"))overclock=boundedSetting(o,1,iterum::CPU::maxOverclock,"ITERUM_OC");
 iterum::Bus bus(i,ramMiB);bus.bringup=bringup;
 if(const char* p=std::getenv("ITERUM_BATTERY")){bus.power.configure(p,0);bus.rescheduleBoard();}
 bus.cbusTimed=std::getenv("ITERUM_CBUS_TIMING")!=nullptr;bus.power.timed=bus.power.timed||bus.cbusTimed;
 bus.fbus.enabled=std::getenv("ITERUM_FBUS")!=nullptr;
 if(const char* d=std::getenv("ITERUM_CLOCK_DIVIDER"))bus.guestClockDivider=std::string(d)!="0";
 if(const char* bt=std::getenv("ITERUM_BT_FIRMWARE")){
  std::string mode=bt;if(mode!="1"&&mode!="jit")throw iterum::Stop("ITERUM_BT_FIRMWARE must be 1 or jit");
  if(!bus.bluetooth.enableFirmware(i.bluetooth,mode=="jit"))throw iterum::Stop("Bluetooth firmware absent, too large or companion JIT unsupported");
 }

 if(ramMiB!=16)std::cerr<<"SDRAM: "<<ramMiB<<" MiB (stock 16; guest recognition not guaranteed)\n";
 bus.controller=bringup||(n>6&&std::string(v[6])=="controller");bus.tracePMM=std::getenv("ITERUM_TRACE_PMM")!=nullptr;bus.traceFlash=std::getenv("ITERUM_TRACE_FLASH")!=nullptr;bus.mdi.traceRadio=std::getenv("ITERUM_TRACE_RADIO")!=nullptr;
 const char* frozen=bringup&&flashState?std::getenv("ITERUM_THAW"):nullptr;std::array<iterum::Bytes,3> keptFlash;
 if(bringup){
  const bool existing=flashState&&bus.loadFlashState(flashState);
  if(existing){
   if(!bus.loadClockState(flashPath+".clock",advanceRTC))std::cerr<<"CLOCK STATE missing: battery-backed domain begins unset; internal flash is retained\n";
  }else{
   // Service programming changes NOR, not the powered UEM. A new virtual
   // handset models a healthy, already running backup battery (RTC counter
   // starts at zero). The stock first-boot app still asks for date/time
   // because the guest's own C: first-boot record has not been created.
   // Do not synthesize this bit for existing or invalid saved hardware.
   bus.companions[0x24]=0xc0;
  }
  if(frozen&&existing)keptFlash=bus.flashOverlay;else frozen=nullptr;
  // Guarded by the actual NOR and PMM blank checks, even for a saved
  // zero-instruction session. Never provision populated storage.
  bus.provisionFresh();
  if(startupSync)syncStartupClock(bus);
  bus.traceRTC=std::getenv("ITERUM_TRACE_RTC")!=nullptr;
 }
 // Audio DSP firmware (NEM-4): with it the real TMS320DA250 runs for MP3/AAC;
 // without it the audio DSP is a functional peer and music stays silent.
 if(bus.audio.fitted){if(const char* adsp=std::getenv("ITERUM_ADSP_FIRMWARE")){
  std::ifstream af(adsp,std::ios::binary);
  if(af){af.seekg(0,std::ios::end);std::streamoff sz=af.tellg();af.seekg(0);std::vector<uint8_t> fw((size_t)sz);af.read(reinterpret_cast<char*>(fw.data()),sz);bus.audio.loadFirmware(fw.data(),fw.size());}
  else std::cerr<<"ADSP firmware not readable: "<<adsp<<"\n";
 }}
 // Device identity carried by the fabricated mask-ROM security record. The
 // Nokia format is the nibble sequence 'A' + 14 IMEI digits + 'F', stored
 // nibble-swapped (the all-zero default decodes the same way).
 if(const char* imei=std::getenv("ITERUM_IMEI")){
  const auto normalized=iterum::normalizeImei(imei);
  bus.deviceIdentity=iterum::imeiSecurityRecord(normalized);
  if(i.model.americas&&normalized.substr(0,8)!="01033900")std::cerr<<"DEVICE: note: RH-47 firmware switches the phone off unless the IMEI begins with 01033900 (or is a test number)\n";
  std::cerr<<"DEVICE: IMEI "<<normalized<<" (check digit calculated; 14 identity digits set in the security record)\n";
 }
 if(const char* hx=std::getenv("ITERUM_DEVICE_ID")){ // raw 8-byte override
  std::string h;for(const char* p=hx;*p;++p){char c=*p;if((c>='0'&&c<='9')||(c>='a'&&c<='f')||(c>='A'&&c<='F'))h.push_back(c);}
  if(h.size()!=16)throw iterum::Stop("ITERUM_DEVICE_ID needs 16 hex characters");
  auto v=[](char c)->int{return c<='9'?c-'0':(c<='F'?c-'A'+10:c-'a'+10);};
  for(int i=0;i<8;i++)bus.deviceIdentity[i]=uint8_t((v(h[2*i])<<4)|v(h[2*i+1]));
 }
 // The cellular DSP's own program is part of the MCU image. Off by default:
 // without it the functional peer in mdi.cpp answers for it.
 if(const char* own=std::getenv("ITERUM_RADIO_DSP"))bus.radio.wanted=bringup&&std::string(own)=="1";
 if(std::getenv("ITERUM_GPRS")){
  if(bus.radio.wanted||network.home.digits()!="00101"||network.cell.digits()!="00101")throw iterum::Stop("experimental GPRS peer needs the home network 00101 without roaming and the functional DSP peer");
  bus.mdi.packetCell=true;
 }

 bus.radio.traceAir=bus.mdi.traceRadio;
 if(const char* keys=std::getenv("ITERUM_KEYS")){bus.keypad.parse(keys);bus.rescheduleBoard();}
 const char* cardPath=bringup?std::getenv("ITERUM_CARD"):nullptr;bool cardWritable=false;
 std::unique_ptr<PhoneLock> cardLock;
 auto mountCard=[&](iterum::MemoryCard& target){
  if(!cardPath)throw iterum::Stop("no card image selected");
  const char* mode=std::getenv("ITERUM_CARD_MODE");const std::string m=mode?mode:"ro";
  if(m!="ro"&&m!="rw")throw iterum::Stop("ITERUM_CARD_MODE must be ro or rw");
  for(int k=2;k<n;k++)if((k<=4||k==7)&&same(cardPath,v[k]))throw iterum::Stop("card image must be separate from the other files");
  if(flashState&&same(cardPath,flashState))throw iterum::Stop("card image must be separate from flash state");
  cardWritable=m=="rw";
  // Exclusive mount/editor lock. Both Browse and the core use this name.
  auto lock=std::make_unique<PhoneLock>(std::filesystem::weakly_canonical(cardPath).string()+".iterum-card");
  if(cardWritable){
   const std::string temp=std::string(cardPath)+".tmp";
   for(int k=2;k<n;k++)if((k<=4||k==7)&&same(temp.c_str(),v[k]))throw iterum::Stop("card save temporary path conflicts with firmware or capture");
   if(same(temp.c_str(),cardPath)||(flashState&&same(temp.c_str(),flashState))||std::filesystem::symlink_status(temp).type()!=std::filesystem::file_type::not_found)
    throw iterum::Stop("card save temporary path exists or conflicts with another file");
  }
  // Find out now, not after a long run, that changes could not be kept.
  if(cardWritable&&!std::fstream(cardPath,std::ios::in|std::ios::out|std::ios::binary))throw iterum::Stop("card image is not writable");
  target.insert(iterum::loadFile(cardPath),!cardWritable);
  const char* id=std::getenv("ITERUM_CARD_CID");
  const char* enabled=std::getenv("ITERUM_CARD_CID_ENABLED");
  const std::string toggle=enabled?enabled:"0";
  if(toggle!="0"&&toggle!="1")throw iterum::Stop("ITERUM_CARD_CID_ENABLED must be 0 or 1");
  namespace fs=std::filesystem;
  // An ID in the file's name is not looked at: a card is known by what is on it.
  const std::optional<iterum::mmc::Cid> candidate;
  iterum::mmc::RecoveryOptions recovery;
  const char* recoverySetting=std::getenv("ITERUM_CARD_RECOVERY");
  const std::string recoveryToggle=recoverySetting?recoverySetting:"1";
  if(recoveryToggle!="0"&&recoveryToggle!="1")throw iterum::Stop("ITERUM_CARD_RECOVERY must be 0 or 1");
  if(const char* count=std::getenv("ITERUM_CARD_RECOVERY_THREADS")){
   const std::string t=count;
   if(t.empty()||t.size()>2||t.find_first_not_of("0123456789")!=std::string::npos)throw iterum::Stop("ITERUM_CARD_RECOVERY_THREADS must be 1-64");
   recovery.workers=unsigned(std::stoul(t));
   if(!recovery.workers||recovery.workers>64)throw iterum::Stop("ITERUM_CARD_RECOVERY_THREADS must be 1-64");
  }
  if(const char* list=std::getenv("ITERUM_CARD_RECOVERY_MIDS")){
   recovery.manufacturers.clear();
   std::string values=list;
   if(values=="all"){
    for(unsigned i=0;i<256;i++)recovery.manufacturers.push_back(uint8_t(i));
   }else{
    if(values.empty()||values.back()==',')throw iterum::Stop("ITERUM_CARD_RECOVERY_MIDS must contain comma-separated hexadecimal manufacturer IDs");
    std::istringstream in(values);std::string mid;
    while(std::getline(in,mid,',')){
     if(mid.empty()||mid.size()>2||mid.find_first_not_of("0123456789abcdefABCDEF")!=std::string::npos)
      throw iterum::Stop("ITERUM_CARD_RECOVERY_MIDS must contain comma-separated hexadecimal manufacturer IDs");
     const auto v=uint8_t(std::stoul(mid,nullptr,16));
     if(std::find(recovery.manufacturers.begin(),recovery.manufacturers.end(),v)!=recovery.manufacturers.end())
      throw iterum::Stop("duplicate ITERUM_CARD_RECOVERY_MIDS manufacturer");
     recovery.manufacturers.push_back(v);
    }
   }
  }
  recovery.progress=[](uint64_t tested,uint64_t total,double seconds){
   std::ostringstream info;
   if(!tested&&seconds==0)info<<"MMC RECOVERY: "<<iterum::mmc::recoveryEngine()<<", search domain "<<total<<" candidate hashes";
   else info<<"MMC RECOVERY: "<<tested<<"/"<<total<<" hashes, "<<std::fixed<<std::setprecision(1)<<seconds<<" s";
   std::cerr<<info.str()<<"\n";
  };
  // Recovered identity cache is optional and is never itself trusted as a CID.
  // Each hit is checked against the actual mounted digest and firmware table.
  const std::string cachePath=std::string(cardPath)+".iterum-recovered-cid";
  const std::string cacheTmp=cachePath+".tmp";
  auto cacheConflicts=[&](const std::string& path){
   for(int k=2;k<n;k++)if((k<=4||k==7)&&same(path.c_str(),v[k]))return true;
   return same(path.c_str(),cardPath)||(flashState&&same(path.c_str(),flashState));
  };
  std::optional<iterum::mmc::CachedRecovery> cached;
  bool cacheSave=false;
  if(toggle!="1"||!id||!*id){
   try{
    if(cacheConflicts(cachePath))throw iterum::Stop("cache path conflicts with other files");
    const auto st=fs::symlink_status(cachePath);
    if(st.type()==fs::file_type::not_found)cacheSave=true;
    else if(fs::is_regular_file(st)){
     std::ifstream f(cachePath,std::ios::binary);
     char bytes[257];f.read(bytes,sizeof bytes);const auto length=f.gcount();
     if(length>0&&length<257)cached=iterum::mmc::parseRecoveryCache(std::string(bytes,size_t(length)));
     if(cached)cacheSave=true;
     else std::cerr<<"MMC CACHE: invalid cache ignored and preserved\n";
    }else std::cerr<<"MMC CACHE: non-regular cache path ignored and preserved\n";
   }catch(const std::exception& e){std::cerr<<"MMC CACHE: "<<e.what()<<"; continuing without cache\n";}
  }
  const char* automatic=std::getenv("ITERUM_CARD_AUTO_ID");const std::string autoId=automatic?automatic:"1";
  if(autoId!="0"&&autoId!="1")throw iterum::Stop("ITERUM_CARD_AUTO_ID must be 0 or 1");
  const bool generic=autoId=="0"&&(toggle!="1"||!id||!*id);
  auto identity=generic?target.identifyGeneric():target.identify(toggle=="1",id?id:"",&i.banks[0],iterum::mmc::findCardKeyTable(i.banks[0],i.model.name),candidate,
                                  recoveryToggle=="1"?&recovery:nullptr,cached);
  if(const char* d=std::getenv("ITERUM_CARD_CSD"))target.describe(d);
  if(target.digestRecovery&&!target.digestCacheHit&&cacheSave){
   bool created=false;
   try{
    if(cacheConflicts(cacheTmp)||same(cacheTmp.c_str(),cachePath.c_str())||fs::symlink_status(cacheTmp).type()!=fs::file_type::not_found)
     throw iterum::Stop("cache temporary file conflicts with another file");
    std::ofstream f(cacheTmp,std::ios::out|std::ios::trunc);
    if(!f)throw iterum::Stop("cannot create recovery cache");
    created=true;f<<iterum::mmc::recoveryCacheText(*target.digestRecovery);f.close();
    if(!f)throw iterum::Stop("recovery cache write failed");
    fs::rename(cacheTmp,cachePath);
    std::cerr<<"MMC CACHE: verified recovery saved\n";
   }catch(const std::exception& e){
    if(created){std::error_code ignored;fs::remove(cacheTmp,ignored);}
    std::cerr<<"MMC CACHE: "<<e.what()<<"; continuing with verified identity\n";
   }
  }
  // Only ordinary synthetic cards use this sidecar. Immutable images need
  // no extra file; mutable cards retain their original synthetic CID even
  // after the guest writes to the image. A renamed/copied writable card
  // should carry its sidecar with it.
  if(target.ordinarySynthetic){
   const std::string statePath=std::string(cardPath)+".iterum-cid";
   for(int k=2;k<n;k++)if((k<=4||k==7)&&same(statePath.c_str(),v[k]))throw iterum::Stop("synthetic CID state must be separate from firmware and capture files");
   if(same(statePath.c_str(),cardPath)||(flashState&&same(statePath.c_str(),flashState)))throw iterum::Stop("synthetic CID state must be separate from card and flash files");
   const auto status=fs::symlink_status(statePath);
   if(status.type()!=fs::file_type::not_found){
    if(!fs::is_regular_file(status))throw iterum::Stop("synthetic CID state must be a regular file");
    std::ifstream f(statePath);std::string magic,saved,extra;
    if(!(f>>magic>>saved)||magic!="ITERUM-SYNTHETIC-CID-v1"||f>>extra)
     throw iterum::Stop("invalid synthetic CID state; preserve the file and inspect it");
    target.restoreSyntheticIdentity(saved);
    identity="ordinary synthetic CID (persistent identity); raw CID "+iterum::mmc::hexCid(target.cid,true);
   }else if(cardWritable&&!target.writeProtected){
    const std::string tmp=statePath+".tmp";
    for(int k=2;k<n;k++)if((k<=4||k==7)&&same(tmp.c_str(),v[k]))throw iterum::Stop("synthetic CID temporary file conflicts with firmware/capture");
    if(same(tmp.c_str(),cardPath)||(flashState&&same(tmp.c_str(),flashState))||fs::symlink_status(tmp).type()!=fs::file_type::not_found)
     throw iterum::Stop("synthetic CID temporary file conflicts with another file");
    std::ofstream f(tmp,std::ios::out|std::ios::trunc);
    f<<"ITERUM-SYNTHETIC-CID-v1\n"<<iterum::mmc::hexCid(target.cid)<<"\n";f.close();
    if(!f)throw iterum::Stop("synthetic CID state write failed");
    fs::rename(tmp,statePath);
   }
  }
  std::cerr<<"CARD ID: "<<identity<<"\n";
  std::cerr<<"CARD: "<<cardPath<<", "<<target.contents.size()/1048576<<" MiB, "<<(target.writeProtected?"read-only":"writable")<<"\n";
  cardLock=std::move(lock);
 };
 bus.card.traceMMC=std::getenv("ITERUM_TRACE_MMC")!=nullptr; // of the slot, whatever card comes into it later
 if(cardPath)mountCard(bus.card);
 auto commitCard=[&](){
 // Writable cards keep what the phone wrote. Replaced whole, so an
 // interrupted save leaves the previous image intact.
 if(cardWritable&&bus.card.changed){
  const std::string temp=std::string(cardPath)+".tmp";
  if(std::filesystem::symlink_status(temp).type()!=std::filesystem::file_type::not_found)
   throw iterum::Stop("card save temporary path already exists; preserve and inspect it");
  std::ofstream f(temp,std::ios::binary|std::ios::trunc);
  f.write(reinterpret_cast<const char*>(bus.card.contents.data()),std::streamsize(bus.card.contents.size()));f.close();
  if(!f)throw iterum::Stop("card image write failed");
  std::filesystem::rename(temp,cardPath);std::cerr<<"CARD saved: "<<cardPath<<"\n";bus.card.changed=false;
 }
 };
 bool browseDetached=false;std::string openedCard;
 // Settles the ID of a game's card and its nokia.dat ahead of its insertion,
 // beside the running phone.
 struct Search {std::thread worker;std::atomic<bool> done{false},stop{false};std::atomic<unsigned> percent{0};
  void end(){stop=true;if(worker.joinable())worker.join();}~Search(){end();}} search;
 auto browseCard=[&](const std::string& cmd){
  if(cmd=="status"){
   std::cout<<"CARDSTATUS "<<(bus.card.fitted?1:0)<<" "<<(bus.card.inserted?1:0)<<" "<<(bus.card.powered?1:0)<<" "<<(browseDetached?1:0)<<" "<<(bus.card.writeProtected?1:0)<<std::endl;return;
  }
  if(cmd.rfind("set ",0)==0){
   // How the card is read when it is put back. Never on a card in the slot.
   if(!browseDetached&&bus.card.inserted)throw std::invalid_argument("remove the card with browse-eject before changing its settings");
   const auto gap=cmd.find(' ',4);const std::string name=cmd.substr(4,gap==std::string::npos?gap:gap-4),value=gap==std::string::npos?"":cmd.substr(gap+1);
   if(name!="ITERUM_CARD_MODE"&&name!="ITERUM_CARD_CID"&&name!="ITERUM_CARD_CID_ENABLED"&&name!="ITERUM_CARD_AUTO_ID"&&name!="ITERUM_CARD_RECOVERY")throw std::invalid_argument("card set ITERUM_CARD_MODE|CID|CID_ENABLED|AUTO_ID|RECOVERY VALUE");
#ifdef _WIN32
   _putenv_s(name.c_str(),value.c_str());
#else
   setenv(name.c_str(),value.c_str(),1);
#endif
   return;
  }
  if(cmd=="raw-check"){if(browseDetached)throw std::invalid_argument("card is open in Browse; close Browse to reinsert");return;}
  if(cmd=="close"||cmd.rfind("open ",0)==0){
   // Any card in or out of a running QD, whatever it was started with.
   if(!i.model.hotSwap)throw std::invalid_argument("only the QD can swap a card while running; the NEM-4 slot is under the battery");
   if(browseDetached)throw std::invalid_argument("card is open in Browse; close Browse to reinsert");
   try{
    if(cmd=="close"){
     if(!cardLock||!bus.card.inserted)throw std::invalid_argument("no card is inserted");
     commitCard();bus.removeCard();cardLock.reset();cardPath=nullptr;
     std::cerr<<"CARD taken out\n";return;
    }
    if(bus.card.inserted)throw std::invalid_argument("take the other card out first");
    openedCard=cmd.substr(5);cardPath=openedCard.c_str();
    iterum::MemoryCard staged;mountCard(staged);
    bus.card.replaceMedia(std::move(staged));bus.insertCard();
    std::cerr<<"CARD put in\n";
   }catch(const std::exception& e){if(!bus.card.inserted){cardLock.reset();cardPath=nullptr;}throw std::invalid_argument(e.what());}
   return;
  }
  if(cmd=="prepared"){
   std::cout<<"PREPARED "<<(!search.worker.joinable()?"none":!search.done?"busy":"done")<<" "<<search.percent<<std::endl;return;
  }
  if(cmd.rfind("prepare ",0)==0){
   search.end();search.done=search.stop=false;search.percent=0;
   search.worker=std::thread([&,path=cmd.substr(8)]{
    const std::string cache=path+".iterum-recovered-cid";
    try{
     if(!std::filesystem::exists(cache)){
      auto image=iterum::loadFile(path);const auto table=iterum::mmc::findCardKeyTable(i.banks[0],i.model.name);
      const auto ecp=iterum::ecp::recover(image);const bool named=ecp.result==iterum::ecp::Result::Recovered;
      auto keep=[](const std::string& to,const char* bytes,size_t size){
       {std::ofstream f(to+".tmp",std::ios::binary|std::ios::trunc);f.write(bytes,std::streamsize(size));if(!f.flush())throw iterum::Stop("card write failed");}
       std::filesystem::rename(to+".tmp",to);
      };
      auto remember=[&](const iterum::mmc::CachedRecovery& r){const auto text=iterum::mmc::recoveryCacheText(r);keep(cache,text.data(),text.size());};
      // Where nokia.dat is, if it has to be made: in place of what the frontend
      // left for a dump that has none, or of one whose card is not known. The
      // original ID could be searched for, but not every card is where ITERUM
      // looks and it can take minutes; the phone only compares the two.
      static const std::string absent="ITERUM-NO-NOKIA-DAT!";
      auto at=std::search(image.begin(),image.end(),absent.begin(),absent.end());
      if(at==image.end()&&!named&&ecp.nokiaDat){
       iterum::MemoryCard card;card.insert(image,true);
       iterum::mmc::RecoveryOptions options;options.workers=1;options.suffixLimit=1; // the cards it knows
       try{card.identify(false,"",&i.banks[0],table,std::nullopt,&options,std::nullopt);}catch(const std::runtime_error&){} // not one of them
       if(card.digestRecovery)remember(*card.digestRecovery);
       else{
        at=std::search(image.begin(),image.end(),ecp.nokiaDat->begin(),ecp.nokiaDat->end());
        if(at!=image.end())keep(path+".iterum-original-nokia.dat",reinterpret_cast<const char*>(ecp.nokiaDat->data()),ecp.nokiaDat->size());
       }
      }
      if(at!=image.end()){
       iterum::mmc::ProductName product{0,0x0b,0,0,0,0};uint32_t h=2166136261u;for(auto v:image)h=(h^v)*16777619u;
       for(unsigned k=0;k<4;k++)product[2+k]=uint8_t(h>>(24-8*k));
       if(named)std::copy_n(ecp.token.begin()+2,product.size(),product.begin()); // CID bytes 3-8
       const auto digest=iterum::mmc::nokiaDat(i.banks[0],table,7,product);
       std::copy(digest.begin(),digest.end(),at);keep(path,reinterpret_cast<const char*>(image.data()),image.size());
       if(!named)remember({digest,iterum::mmc::recoveredCid(7,product)});
      }
     }
    }catch(const std::exception&){std::error_code ignored;std::filesystem::remove(cache+".tmp",ignored);} // inserting it says what is wrong
    search.done=true;
   });
   return;
  }
  if(!i.model.hotSwap||!cardPath||!bus.card.fitted)throw std::invalid_argument("live Browse requires a selected QD MMC");
  try{
   if(cmd=="browse-eject"){
    if(browseDetached||!cardLock||!bus.card.inserted)throw std::invalid_argument("card already removed or not locked");
    // Caller must first obtain the stock firmware safe-removal confirmation.
    commitCard();
    if(!bus.removeCard())throw std::invalid_argument("card could not be removed");
    browseDetached=true;cardLock.reset();
    std::cerr<<"CARD released for Browse\n";
   }else{
    if(!browseDetached||cardLock||bus.card.inserted)throw std::invalid_argument("card is not released for Browse");
    // Reload the edited image using the exact initial CID/CSD policy. Commit
    // only after complete validation, leaving the old slot empty on failure.
    iterum::MemoryCard staged;
    mountCard(staged);
    bus.card.replaceMedia(std::move(staged));
    if(!bus.insertCard())throw std::invalid_argument("could not reinsert card");
    browseDetached=false;
    std::cerr<<"CARD reloaded from Browse\n";
   }
  }catch(const std::exception& e){throw std::invalid_argument(e.what());}
 };
 iterum::CPU cpu(bus);cpu.setOverclock(overclock);
 if(overclock!=1)std::cerr<<"OVERCLOCK: CPU x"<<overclock<<" (stock 1; board clock unchanged)\n";
 cpu.cacheTranslations=std::getenv("ITERUM_NO_TLB")==nullptr;cpu.traceUser=std::getenv("ITERUM_TRACE_ABORT")!=nullptr;
 const std::string timingName=std::getenv("ITERUM_TIMING")?std::getenv("ITERUM_TIMING"):"measured";
 {const std::string& s=timingName;
  if(s=="flat"||s=="nominal"||s=="off"||s=="0")cpu.cycleTiming=false;
  else if(s=="cycles"||s=="real"||s=="arm920t"||s=="on"||s=="1")cpu.cycleTiming=true;
  else if(s=="measured")cpu.measured=bringup;
  else throw iterum::Stop("ITERUM_TIMING must be measured, cycles or flat");}
 cpu.cacheData=std::getenv("ITERUM_CACHE_DATA")!=nullptr;
 if(cpu.cacheData&&!cpu.measured)throw iterum::Stop("ITERUM_CACHE_DATA requires measured timing");
 cpu.skipIdle=std::getenv("ITERUM_NO_IDLE_SKIP")==nullptr;
 cpu.fastLane=std::getenv("ITERUM_NO_FAST_LANE")==nullptr;
 if(const char* v=std::getenv("ITERUM_MEM_LINEFILL"))cpu.memLineFill=std::strtoul(v,nullptr,10);
 if(const char* v=std::getenv("ITERUM_MEM_UNCACHED"))cpu.memUncached=std::strtoul(v,nullptr,10);
 if(const char* v=std::getenv("ITERUM_MEM_DEVICE"))cpu.memDevice=std::strtoul(v,nullptr,10);
 if(const char* v=std::getenv("ITERUM_MEM_WALK"))cpu.memWalk=std::strtoul(v,nullptr,10);
 if(std::getenv("ITERUM_TRACE_CARD")&&!cpu.findCardDriver())std::cerr<<"CARD DRIVER: not recognized in this firmware\n";
 // A phone frozen earlier goes on from there, if nothing has been kept since.
 if(frozen){
  const std::string why=iterum::Snapshot::thaw(cpu,timingName,frozen,keptFlash,advanceRTC);
  if(why.empty()&&startupSync)syncRunningClock(cpu);
  std::cout<<"THAW "<<(why.empty()?"yes":"no: "+why)<<std::endl;
  if(why.empty()&&cpu.overclock()!=overclock)cpu.setOverclock(overclock);
  if(why.empty())if(const char* p=std::getenv("ITERUM_BATTERY")){bus.power.configure(p,cpu.boardTime());bus.rescheduleBoard();}
  for(auto& b:keptFlash)b=iterum::Bytes();
 }
 bool keepAll=true;
 const auto saveAll=[&]{
  if(cardLock)commitCard();
  if(flashState){bus.saveFlashState(flashState);bus.saveClockState(std::string(flashState)+".clock");}
 };
 const char* audioPath=std::getenv("ITERUM_AUDIO");AudioCapture cap;
 try{const uint64_t limit=std::stoull(v[5]);{
   // Optional raw captures at a fixed instruction interval, for boot review.
   const char* every=n>7?std::getenv("ITERUM_SHOT_EVERY"):nullptr;const uint64_t gap=every?std::stoull(every):limit;
   // Audio is drained often enough that the synth queue never overflows.
   auto runChunk=[&](uint64_t t){if(!audioPath){cpu.run(t);return;}while(t){uint64_t p=std::min<uint64_t>(t,16000000ull);cpu.run(p);t-=p;cap.drain(bus,cpu.boardTime());}};
   if(std::getenv("ITERUM_CONTROL"))keepAll=control(cpu,limit,display,audioPath?&cap:nullptr,browseCard,saveAll,startupSync,timingName);
   else for(uint64_t left=limit,k=1;left;k++){auto part=std::min(left,gap?gap:left);runChunk(part);left-=part;
    if(every&&left){auto name=std::string(v[7]);char tag[16];std::snprintf(tag,sizeof tag,".%03u.ppm",unsigned(k));iterum::savePPM(iterum::present(bus.panel.pixels,display),name+tag);}
   }
  }std::cout<<"Instruction limit reached\n";}catch(const iterum::PowerOff& e){std::cout<<"POWER OFF: "<<e.what()<<"\n";}catch(const iterum::Stop&e){std::cout<<"STRICT STOP: "<<e.what()<<"\n";}
 if(audioPath){cap.drain(bus,cpu.boardTime());writeWav(audioPath,cap.pcm);std::cout<<"AUDIO: "<<audioPath<<" ("<<std::dec<<cap.pcm.size()<<" samples, "<<cap.pcm.size()/48000.0<<" s)\n";}
 if(const char* pmmPath=std::getenv("ITERUM_DUMP_PMM")){ // the PMM catalogue region, for format study
  const auto& src=bus.flashOverlay[0].empty()?bus.image.banks[0]:bus.flashOverlay[0];
  if(src.size()>=0x10000){std::ofstream pf(pmmPath,std::ios::binary);pf.write(reinterpret_cast<const char*>(src.data()+src.size()-0x10000),0x10000);std::cerr<<"PMM dumped: "<<pmmPath<<" (64 KiB catalogue)\n";}
 }std::cout<<"bus_reads="<<std::dec<<bus.reads<<" bus_writes="<<bus.writes<<" lcd_transfers="<<bus.lcdTransfers<<" lcd_pixels="<<bus.panel.pixelsWritten<<" irq_entries="<<bus.irqEntries<<" flash_programs="<<bus.flashPrograms<<" flash_erases="<<bus.flashErases<<" erase_completed="<<bus.flashEraseCompleted<<" c_programs="<<bus.cDrivePrograms<<" c_erase_completed="<<bus.cDriveEraseCompleted<<" abort_entries="<<cpu.abortEntries<<" dma_completed="<<bus.dmaCompleted<<" bt_commands="<<bus.bluetooth.commands<<" bt_tests="<<bus.bluetooth.tests<<" bt_unsupported="<<bus.bluetooth.unsupported<<" sim_powerups="<<bus.sim.powerUps<<" sim_apdus="<<bus.sim.card.transactions<<" sim_unsupported="<<bus.sim.card.unsupported<<" mmc_commands="<<bus.card.commands<<" card_read="<<bus.card.blocksRead<<" card_written="<<bus.card.blocksWritten<<" card_erase_commands="<<bus.card.eraseCommands<<" card_blocks_erased="<<bus.card.blocksErased<<" card_refused="<<bus.card.refused<<" adsp_in="<<bus.audio.framesIn<<" adsp_out="<<bus.audio.framesOut<<" adsp_bad="<<bus.audio.badFrames<<" lcd_pixels_read="<<bus.panel.pixelsRead<<" mdi_rx="<<bus.mdi.received<<" mdi_tx="<<bus.mdi.sent<<" mdi_unhandled="<<bus.mdi.unhandled<<" cell_messages="<<bus.mdi.cell.sent<<" cell_registrations="<<bus.mdi.cell.registrations<<" cell_dropped="<<bus.mdi.cell.dropped<<" radio_dsp_cycles="<<bus.radio.core.cpu.cycles<<" radio_access="<<bus.radio.path.accessesHeard<<" radio_blocks="<<bus.radio.path.blocksHeard<<" radio_bad="<<bus.radio.path.badBlocks<<" adsp_cycles="<<bus.audio.core.cpu.cycles<<" adsp_dac_words="<<bus.audio.core.dac_words<<" adsp_card_bytes="<<bus.card.otherBytes<<" mask_rom_calls="<<cpu.maskRomCalls<<" tlb_hits="<<cpu.tlbHits<<" tlb_misses="<<cpu.tlbMisses<<" undefined_entries="<<cpu.undefinedEntries<<" icache_misses="<<cpu.timing.codeMisses<<" dcache_misses="<<cpu.timing.dataMisses<<" write_backs="<<cpu.timing.writeBacks<<" cache_tlb_commands="<<cpu.maintenance<<"\n";std::cout<<"retired="<<std::dec<<cpu.retired<<" instructions="<<cpu.instructions<<" board_ticks="<<cpu.boardTime()<<" idle_skipped="<<cpu.idleSkipped<<" restarts="<<bus.restarts<<" PC="<<iterum::hex32(cpu.r[15])<<" opcode="<<iterum::hex32(cpu.opcode)<<" CPSR="<<iterum::hex32(cpu.cpsr)<<" CP15="<<iterum::hex32(cpu.cpControl)<<" TTBR="<<iterum::hex32(cpu.ttbr)<<" DACR="<<iterum::hex32(cpu.dacr)<<"\n";for(unsigned j=0;j<16;j++)std::cout<<"r"<<j<<"="<<iterum::hex32(cpu.r[j])<<((j%4==3)?"\n":" ");
 {
  // Deterministic end-state digest: registers, SDRAM, on-chip RAM, NOR and
  // raw panel pixels. Two builds that agree here ran the guest identically.
  uint64_t h=14695981039346656037ull;
  auto mix=[&](const void* p,size_t len){auto b=static_cast<const uint8_t*>(p);size_t k=0;
   for(;k+8<=len;k+=8){uint64_t w;std::memcpy(&w,b+k,8);h=(h^w)*1099511628211ull;h^=h>>29;}
   for(;k<len;k++)h=(h^b[k])*1099511628211ull;};
  mix(cpu.r.data(),sizeof cpu.r);mix(&cpu.cpsr,4);mix(&cpu.retired,8);mix(bus.ram.data(),bus.ram.size());mix(bus.internal.data(),bus.internal.size());
  for(auto& f:bus.flashOverlay)mix(f.data(),f.size());
  mix(bus.panel.pixels.data(),sizeof bus.panel.pixels);
  std::cout<<"STATE DIGEST "<<std::hex<<h<<std::dec<<"\n";
 }
 if(keepAll)saveAll();
 if(n>7){const auto& ds=display;iterum::savePPM(iterum::present(bus.panel.pixels,ds),v[7]);std::cout<<"LCD capture: "<<v[7]<<" ("<<ds.mode<<")\n";}
 }
 return 0;}catch(const std::exception&e){std::cerr<<e.what()<<"\n";if(std::getenv("ITERUM_CONTROL"))std::cout<<"ERROR "<<e.what()<<std::endl;return 2;}}
