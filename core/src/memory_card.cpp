#include "memory_card.hpp"
#include "ecp_identity.hpp"
#include <iomanip>
#include <sstream>
#include <iostream>
#include <cstdlib>
#include <algorithm>
namespace iterum {
namespace {
enum Reg{Control=1,Length=2,StatusReg=6,Command=7,Argument=8,Port=9};
// Control bits 5-2. Kinds 5-7 move data to the card, 8-10 from it.
enum Kind{NoAnswer=0,LongAnswer=3,NextOut=6,LastOut=7,NextIn=9,LastIn=10};
std::array<uint8_t,16> ecpTemplateCid(){
 std::array<uint8_t,16> cid={0,0,0,'I','T','E','R','U','M',0x10,0,0,0,1,0xc9,0};
 cid[15]=uint8_t(MemoryCard::crc7(cid.data(),15)<<1|1);
 return cid;
}
void field(std::array<uint8_t,16>& r,unsigned high,unsigned low,uint32_t v){
 for(unsigned b=low;b<=high;b++,v>>=1){auto m=uint8_t(1u<<(b&7));auto& x=r[15-b/8];x=uint8_t(v&1?x|m:x&~m);}
}
}
uint8_t MemoryCard::crc7(const uint8_t* p,size_t n){return mmc::crc7(p,n);}
void MemoryCard::insert(Bytes image,bool readOnly){
 size_t blocks=image.size()/512;unsigned mult=0;
 while((blocks>>(mult+2))>4096&&mult<7)++mult;
 size_t units=blocks>>(mult+2);
 if(image.size()%512||units<1||units>4096||(units<<(mult+2))!=blocks||blocks>(2048u*2048u))
  throw std::runtime_error("card image must be an exact MMC capacity up to 2 GB");
 offBus();otherReading=false;contents=std::move(image);fitted=true;inserted=true;writeProtected=readOnly;changed=false;state=State::Idle;
 csd={};
 // A read-only card is a ROM MMC, as retail game cards are: command classes 0
 // and 2 only. The firmware's card driver reports the type from these.
 field(csd,127,126,2);field(csd,125,122,3);field(csd,119,112,0x26);field(csd,103,96,0x2a);
 field(csd,95,84,readOnly?0x005:0x0f5);field(csd,83,80,9);field(csd,79,79,1);field(csd,73,62,uint32_t(units-1));
 field(csd,61,50,0xfff);field(csd,49,47,mult);field(csd,46,37,0x3ff);field(csd,36,32,31);field(csd,28,26,2);
 field(csd,25,22,9);field(csd,12,12,readOnly);csd[15]=uint8_t(crc7(csd.data(),15)<<1|1);
 // Stable per-image synthetic identity, never claimed as a real card.
 imageSynthetic=mmc::syntheticCid(contents);cid=imageSynthetic;ordinarySynthetic=false;digestRecovery.reset();digestCacheHit=false;
}
void MemoryCard::replaceMedia(MemoryCard&& staged){
 // At physical insertion the controller belongs to the handset, not the MMC.
 // Retain its registers, bus clock, statistics and QD slot regulator state.
 offBus();otherReading=false;
 contents=std::move(staged.contents);cid=staged.cid;csd=staged.csd;
 imageSynthetic=staged.imageSynthetic;ordinarySynthetic=staged.ordinarySynthetic;
 digestRecovery=std::move(staged.digestRecovery);digestCacheHit=staged.digestCacheHit;
 fitted=staged.fitted;writeProtected=staged.writeProtected;changed=false;
 inserted=false;readGroup=writeGroup=~0u;
}
namespace {
std::array<uint8_t,16> registerFrom(const std::string& text,const char* name){
 std::string h;for(char c:text)if(c!=' '&&c!=':'&&c!='-')h.push_back(c);
 std::array<uint8_t,16> r{};
 if(h.size()!=32||h.find_first_not_of("0123456789abcdefABCDEF")!=std::string::npos)throw std::runtime_error(std::string(name)+" must be 16 bytes of hex");
 for(unsigned i=0;i<16;i++)r[i]=uint8_t(std::stoul(h.substr(2*i,2),nullptr,16));
 if(r[15]!=uint8_t(MemoryCard::crc7(r.data(),15)<<1|1))throw std::runtime_error(std::string(name)+" check byte is wrong; read the card again");
 return r;
}
uint32_t bits(const std::array<uint8_t,16>& r,unsigned high,unsigned low){
 uint32_t v=0;for(unsigned b=high+1;b-->low;)v=v<<1|((r[15-b/8]>>(b&7))&1);return v;
}
}
void MemoryCard::identify(const std::string& hex){cid=registerFrom(hex,"CID");ordinarySynthetic=false;digestRecovery.reset();digestCacheHit=false;}
std::string MemoryCard::identifyGeneric(){
 if(!fitted)throw std::runtime_error("no memory card fitted");
 cid=imageSynthetic;ordinarySynthetic=true;digestRecovery.reset();digestCacheHit=false;
 return "generic synthetic CID (automatic identification off); raw CID "+mmc::hexCid(cid,true);
}
void MemoryCard::restoreSyntheticIdentity(const std::string& saved){
 if(!ordinarySynthetic)throw std::runtime_error("synthetic identity state is only for ordinary cards");
 const auto r=registerFrom(saved,"synthetic CID");
 if(!mmc::isSyntheticCid(r))throw std::runtime_error("invalid ITERUM synthetic CID state");
 cid=r;
}
std::string MemoryCard::identify(bool manualEnabled,const std::string& savedCid,const Bytes* firmware,size_t keyOffset,const std::optional<mmc::Cid>& candidate,const mmc::RecoveryOptions* recovery,const std::optional<mmc::CachedRecovery>& saved){
 if(!fitted)throw std::runtime_error("no memory card fitted");
 std::ostringstream log;
 ordinarySynthetic=false;digestRecovery.reset();digestCacheHit=false;
 if(manualEnabled&&!savedCid.empty()){
  identify(savedCid);
  log<<"manual CID";
  const auto result=ecp::recover(contents);
  // The explicit original-card setting has precedence; report, never silently
  // replace, a manually supplied CID when external identity evidence disagrees.
  if(result.nokiaDat&&firmware){
   try{
    const auto mid=mmc::manufacturer(*firmware,keyOffset,mmc::productName(cid),*result.nokiaDat);
    log<<(mid==cid[0]?"; nokia.dat verified":"; WARNING: nokia.dat manufacturer mismatch");
   }catch(const std::runtime_error&){log<<"; WARNING: nokia.dat does not verify this manual CID";}
  }else if(result.hasNokiaDat)log<<"; WARNING: nokia.dat verification unavailable";
 }else{
  cid=imageSynthetic;
  if(manualEnabled)log<<"manual CID enabled but empty; ";
  const auto result=ecp::recover(contents);
  auto verifiedCandidate=[&](){
   if(!candidate||!result.nokiaDat||!firmware)throw std::runtime_error("verified card identity requires a candidate CID and readable nokia.dat");
   auto r=*candidate;
   r[0]=mmc::manufacturer(*firmware,keyOffset,mmc::productName(r),*result.nokiaDat);
   // A label is not a physical dump. Only accept original/corrected MID
   // when the supplied check byte independently validates the entire CID.
   if(!mmc::validCid(r))throw std::runtime_error("candidate CID checksum does not validate");
   return r;
  };
  switch(result.result){
  case ecp::Result::Recovered:
   // Preserve the previously validated automatic ECP metadata template.
   cid=ecpTemplateCid();
   std::copy(result.token.begin(),result.token.end(),cid.begin()+1);
   cid[9]=0x01;
   log<<"automatic ECP CID ("<<result.detail<<"), token";
   for(auto b:result.token)log<<" "<<std::hex<<std::setw(2)<<std::setfill('0')<<unsigned(b);
   if(result.nokiaDat&&firmware){
    try{
     cid[0]=mmc::manufacturer(*firmware,keyOffset,mmc::productName(cid),*result.nokiaDat);
     log<<"; nokia.dat verified manufacturer "<<std::setw(2)<<unsigned(cid[0]);
     if(candidate){
      try{
       auto r=verifiedCandidate();
       if(!std::equal(result.token.begin(),result.token.end(),r.begin()+1))throw std::runtime_error("candidate token differs");
       cid=r;log<<"; verified named CID candidate retained";
      }catch(const std::runtime_error& e){log<<"; named CID candidate ignored ("<<e.what()<<")";}
     }
    }catch(const std::runtime_error& e){
     log<<"; nokia.dat manufacturer unresolved ("<<e.what()<<"); original manual CID may be required";
    }
   }else if(result.hasNokiaDat){
    log<<"; nokia.dat or firmware key table unavailable; original manual CID may be required";
   }else log<<"; no nokia.dat, manufacturer is synthetic";
   cid[15]=uint8_t(crc7(cid.data(),15)<<1|1);
   break;
  case ecp::Result::NotFound:
   if(result.hasNokiaDat){
    // Named card metadata retains priority over synthesized fields.
    bool selected=false;
    try{
     cid=verifiedCandidate();
     log<<"non-ECP CID; nokia.dat and CRC verified";
     if(cid[0]!=(*candidate)[0])log<<"; manufacturer corrected from named CID candidate";
     selected=true;
    }catch(const std::runtime_error& e){
     if(candidate)log<<"named CID candidate ignored ("<<e.what()<<"); ";
    }
    if(!selected){
     if(!result.nokiaDat||!firmware)
      throw std::runtime_error("non-ECP nokia.dat identity unresolved (digest or firmware unavailable); supply the original CID");
     // Cards whose search is done already. Checked like any other cache.
     static const char* const known[]={
      "ITERUM-DIGEST-CID-v1\n343507dd02f084022d9fb53e21d01fc39fa8a5b8\n070004000b35d81dde0100000001c905\n", // Splinter Cell: Team Stealth Action v1.2.8
      "ITERUM-DIGEST-CID-v1\ncc232cee0f351a366f6135d32713a32a9acacafb\n070004000b7c1972040100000001c98d\n", // Splinter Cell: Chaos Theory v1.0.240
     };
     auto cache=saved;
     if(!cache)for(const char* text:known)if(auto k=mmc::parseRecoveryCache(text);k&&k->digest==*result.nokiaDat)cache=k;
     if(cache){
      try{
       if(cache->digest!=*result.nokiaDat)throw std::runtime_error("cached digest differs");
       const auto product=mmc::productName(cache->cid);
       if(product[0]!=0||product[1]!=0x0b||cache->cid!=mmc::recoveredCid(cache->cid[0],product))
        throw std::runtime_error("cached CID metadata does not match recovery format");
       if(mmc::manufacturer(*firmware,keyOffset,product,*result.nokiaDat)!=cache->cid[0])
        throw std::runtime_error("cached manufacturer differs");
       cid=cache->cid;digestRecovery=*cache;digestCacheHit=true;selected=true;
       log<<"non-ECP CID recovered from verified digest cache; OEM/revision/serial/date synthetic";
      }catch(const std::runtime_error& e){log<<"digest cache ignored ("<<e.what()<<"); ";}
     }
     if(!selected&&recovery){
      const auto hit=mmc::recoverProduct(*firmware,keyOffset,*result.nokiaDat,*recovery);
      if(hit){
       cid=mmc::recoveredCid(hit->manufacturer,hit->product);
       digestRecovery=mmc::CachedRecovery{*result.nokiaDat,cid};selected=true;
       log<<"non-ECP CID recovered from nokia.dat; "<<hit->tested<<" candidate hashes in "
          <<std::fixed<<std::setprecision(1)<<hit->seconds<<" s; OEM/revision/serial/date synthetic";
      }else log<<"no match in configured recovery domain; ";
     }
     if(!selected)throw std::runtime_error(std::string("non-ECP nokia.dat identity unresolved; ")+log.str()+"supply the original CID using the manual override");
    }
   }else{
    ordinarySynthetic=true;
    log<<"ordinary synthetic CID ("<<result.detail<<")";
   }
   break;
  case ecp::Result::Unsupported:
   // A completely erased/unformatted card contains no game identity data.
   // Do not silently assign an ordinary synthetic CID to unreadable media or
   // a detected but incomplete ECP set: non-ECP status is not established.
   if(!result.hasNokiaDat&&!contents.empty()&&(contents.front()==0||contents.front()==0xff)&&
      std::all_of(contents.begin(),contents.end(),[&](uint8_t b){return b==contents.front();})){
    ordinarySynthetic=true;log<<"ordinary synthetic CID (blank unformatted media)";
   }else throw std::runtime_error("card identity inspection incomplete ("+result.detail+"); supply the original CID using the manual override");
   break;
  }
 }
 log<<"; raw CID "<<mmc::hexCid(cid,true);
 return log.str();
}

void MemoryCard::describe(const std::string& hex){
 auto r=registerFrom(hex,"CSD");
 uint64_t size=(uint64_t(bits(r,73,62))+1)<<(bits(r,49,47)+2+bits(r,83,80));
 if(size!=contents.size())throw std::runtime_error("CSD capacity "+std::to_string(size)+" does not match the image, "+std::to_string(contents.size())+" bytes");
 if(bits(r,13,12))writeProtected=true;
 else if(writeProtected){field(r,12,12,1);r[15]=uint8_t(crc7(r.data(),15)<<1|1);}
 csd=r;
}
uint64_t MemoryCard::eraseGroupBytes() const{
 // MMC 3.x CSD: ERASE_GRP_SIZE and ERASE_GRP_MULT are each group factor minus one.
 return (uint64_t(bits(csd,46,42))+1)*(uint64_t(bits(csd,41,37))+1)*(uint64_t(1)<<bits(csd,25,22));
}
void MemoryCard::clearErase(){
 eraseStart=eraseEnd=0;eraseStartSet=eraseEndSet=erasePending=false;
}
void MemoryCard::clearCommand(){
 status&=~uint32_t(CommandBusy|TimedOut|Responded|0x202);wordCount=wordAt=0;commandDone=tailDone=0;tailPassed=false;
}
// 26 MHz, a third, a 144th or a 180th of it; other settings are not known and
// leave it as it is.
void MemoryCard::setClock(unsigned bits){
 switch(bits){
 case 8:case 12:commandTicks=122*4;break;
 case 9:case 13:commandTicks=330*4;break;
 case 10:case 11:commandTicks=15040*4;break;
 case 14:case 15:commandTicks=18690*4;break;
 default:break;
 }
}
void MemoryCard::endFlow(){
 flow=Flow::None;remaining=0;dataReady=0;open=closing=stopNow=false;status&=~uint32_t(DataBusy);
 if(state>State::Transfer)state=State::Transfer;
}
// The card leaves the bus: a power-down, an eject, or a reset all look the same.
void MemoryCard::offBus(){
 endFlow();clearCommand();clearErase();programDone=0;state=State::Idle;address=0;
}
void MemoryCard::controllerReset(){
 offBus();regs={0x00a500a5};status=0;otherReading=false;commandTicks=1320;
}
void MemoryCard::supply(bool on){
 if(on==powered)return;
 powered=on;offBus();
}
// QD only: the user pulls the card out of the slot, or pushes one back in. An
// absent card answers nothing, as on the phone; the firmware polls and notices.
void MemoryCard::setInserted(bool in){
 if(in==inserted)return;
 inserted=in;offBus();
 std::cerr<<(in?"CARD inserted\n":"CARD removed\n");
}
bool MemoryCard::answer(uint32_t extra){
 words[0]=extra|uint32_t(state)<<9|(state==State::Programming?0u:0x100u);wordCount=1;return true;
}
bool MemoryCard::answer(const std::array<uint8_t,16>& r){
 for(unsigned i=0;i<4;i++)words[i]=uint32_t(r[4*i])<<24|uint32_t(r[4*i+1])<<16|uint32_t(r[4*i+2])<<8|r[4*i+3];
 wordCount=4;return true;
}
bool MemoryCard::execute(unsigned index,uint32_t arg,uint64_t now){
 if(!present()||state==State::Inactive)return false;
 bool mine=uint16_t(arg>>16)==address;
 switch(index){
 case 0:endFlow();if(erasePending)programDone=0;clearErase();state=State::Idle;return false;
 case 1:if(state>State::Ready)return false;state=State::Ready;words[0]=0x80ff8000u;wordCount=1;return true;
 case 2:if(state!=State::Ready)return false;state=State::Identify;return answer(cid);
 case 3:if(state!=State::Identify)return false;answer();address=uint16_t(arg>>16);state=State::Standby;return true;
 default:break;
 }
 if(state<State::Standby)return false;
 // During an erase only status and reset are modeled. Do not let another
 // command move the card out of its programming state while it is busy.
 if(erasePending&&index!=13){++refused;return answer(0x00400000u);}
 switch(index){
 case 7:answer();state=mine&&address?State::Transfer:State::Standby;return true;
 case 9:return mine&&state==State::Standby&&answer(csd);
 case 10:return mine&&state==State::Standby&&answer(cid);
 case 12:
  answer();
  if(state==State::Receiving){flow=Flow::None;remaining=0;open=false;state=State::Programming;status|=DataBusy;if(!programDone)programDone=now+storeLast;}
  else if(state==State::Sending)endFlow();
  return true;
 case 13:return mine&&answer();
 case 15:if(mine){endFlow();state=State::Inactive;}return false;
 case 16:return answer(arg==512?0:0x20000000u);
 case 35:case 36:{ // ERASE_GROUP_START / ERASE_GROUP_END (byte addressed MMC).
  if(state!=State::Transfer){++refused;return answer(0x00400000u);}
  if(writeProtected){++refused;clearErase();return answer(0x04000000u);}
  if(!(bits(csd,95,84)&(1u<<5))){++refused;clearErase();return answer(0x00400000u);}
  if(arg>=contents.size()){++refused;clearErase();return answer(0x80000000u);}
  if(arg%512){++refused;clearErase();return answer(0x40000000u);}
  const uint64_t group=eraseGroupBytes(), base=uint64_t(arg)/group*group;
  if(index==35){clearErase();eraseStart=base;eraseStartSet=true;}
  else {
   if(!eraseStartSet||base<eraseStart){++refused;clearErase();return answer(0x10000000u);}
   eraseEnd=std::min<uint64_t>(base+group,contents.size());eraseEndSet=true;
  }
  return answer();
 }
 case 38:{ // ERASE: R1b response, followed by DAT0 busy.
  if(state!=State::Transfer){++refused;return answer(0x00400000u);}
  if(writeProtected){++refused;clearErase();return answer(0x04000000u);}
  if(arg){++refused;clearErase();return answer(0x08000000u);}
  if(!eraseStartSet||!eraseEndSet||eraseEnd<=eraseStart){++refused;clearErase();return answer(0x10000000u);}
  answer(); // immediate R1 before the programming state
  state=State::Programming;status|=DataBusy;erasePending=true;++eraseCommands;
  // Erase duration has not been measured. Use existing measured write-area
  // penalty as a nominal time per advertised erase group, not a phone claim.
  const uint64_t groups=(eraseEnd-eraseStart+eraseGroupBytes()-1)/eraseGroupBytes();
  programDone=now+groups*storeGroup;
  if(traceMMC)std::cerr<<"MMC ERASE queued ["<<eraseStart<<","<<eraseEnd<<") at "<<now<<" until "<<programDone<<"\n";
  return true;
 }
 case 17:case 18:case 24:case 25:{
  bool out=index>=24;
  if(state!=State::Transfer)return answer(0x00400000u);
  if(arg>=contents.size()){++refused;return answer(0x80000000u);}
  if(arg%512){++refused;return answer(0x40000000u);}
  if(out&&writeProtected){++refused;return answer(0x04000000u);}
  answer();position=arg;remaining=regs[Length];flow=out?Flow::ToCard:Flow::FromCard;open=index==18||index==25;
  state=out?State::Receiving:State::Sending;status|=DataBusy;
  if(!out){dataReady=now+(arg>>16==readGroup?nearAccess:farAccess);readGroup=arg>>16;}
  return true;
 }
 default:++refused;return false;
 }
}
uint32_t MemoryCard::portRead(){
 if(flow!=Flow::FromCard||!remaining)return 0;
 uint32_t v=0;
 for(unsigned i=0;i<4&&remaining&&position<contents.size();i++,--remaining){v|=uint32_t(contents[position++])<<(8*i);if(!(position%512))++blocksRead;}
 if(position>=contents.size())endFlow();
 else if(!remaining){if(!open)endFlow();else if(closing)stopNow=true;else status&=~uint32_t(DataBusy);}
 return v;
}
void MemoryCard::portWrite(uint32_t v,uint64_t now){
 if(flow!=Flow::ToCard||!remaining)return;
 changed=true;
 for(unsigned i=0;i<4&&remaining&&position<contents.size();i++,--remaining){contents[position++]=uint8_t(v>>(8*i));if(!(position%512))++blocksWritten;}
 if(position>=contents.size()){remaining=0;open=false;}
 if(remaining)return;
 {const uint32_t group=(position-1)>>16;const bool fresh=group!=writeGroup;writeGroup=group;
  programDone=now+(open?storeNext:storeOne)+(fresh?storeGroup:0);}
 if(!open){flow=Flow::None;closing=false;state=State::Programming;status&=~uint32_t(DataBusy);}
 else if(closing)stopNow=true;
}
uint32_t MemoryCard::read(unsigned r){
 if(r==Control)return regs[Control]&~1u;
 if(r==StatusReg)return status;
 if(r==Port)return portRead();
 if(r!=Argument)return regs[r&15];
 if(wordAt>=wordCount)return 0;
 uint32_t v=words[wordAt++];
 if(wordAt==wordCount)status&=~uint32_t(Responded);
 if(tailPassed&&wordAt+1>=wordCount){tailPassed=false;status&=~uint32_t(CommandBusy);}
 return v;
}
void MemoryCard::write(unsigned r,uint32_t v,uint64_t now){
 if(r==0||r==StatusReg)return;
 if(r==Port){portWrite(v,now);return;}
 regs[r&15]=v;
 if(r!=Control)return;
 clearCommand();
 if(!(v&1))return;
 unsigned kind=(v>>2)&15;
 bool in=kind==NextIn||kind==LastIn,next=kind==NextIn||kind==NextOut,last=kind==LastIn||kind==LastOut;
 bool resume=open&&!remaining&&regs[Length]&&flow==(in?Flow::FromCard:Flow::ToCard);
 if((next||last)&&resume){remaining=regs[Length];status|=DataBusy;closing=last;if(in)dataReady=now+nextBlock;return;}
 if(next)return;
 ++commands;status|=CommandBusy;commandDone=now+commandTicks;
}
void MemoryCard::advance(uint64_t now){
 if(dataReady&&now>=dataReady)dataReady=0;
 if(stopNow){stopNow=closing=false;++commands;status|=CommandBusy;commandDone=now+commandTicks;}
 if(tailDone&&now>=tailDone){tailDone=0;if(wordAt+1<wordCount)tailPassed=true;else status&=~uint32_t(CommandBusy);}
 if(programDone&&now>=programDone){
  programDone=0;
  if(erasePending){
   // The raw card contains only blocks; the guest must write its own FAT,
   // boot sector, partition table and directories. Erase completion is
   // modeled atomically and uses FF as an uncalibrated erased-state value.
   std::fill(contents.begin()+size_t(eraseStart),contents.begin()+size_t(eraseEnd),uint8_t(0xff));
   blocksErased+=(eraseEnd-eraseStart)/512;changed=true;
   if(traceMMC)std::cerr<<"MMC ERASE completed ["<<eraseStart<<","<<eraseEnd<<") at "<<now<<"\n";
   clearErase();readGroup=writeGroup=~0u;
  }
  if(state==State::Programming)endFlow();else if(!remaining)status&=~uint32_t(DataBusy);
 }
 if(!commandDone||now<commandDone)return;
 commandDone=0;status&=~uint32_t(CommandBusy);wordCount=wordAt=0;
 unsigned kind=(regs[Control]>>2)&15;
 const unsigned index=regs[Command]&63;const uint32_t arg=regs[Argument];
 bool heard=execute(index,arg,now);
 if(traceMMC){ // one write a line: a phone's storage is slow
  std::ostringstream line;line<<"MMC CMD"<<index<<" arg="<<std::hex<<arg<<" r1=";
  if(heard&&wordCount==1)line<<words[0];else line<<(heard?"long":"none");
  line<<std::dec<<" state="<<unsigned(state)<<" busy="<<bool(status&DataBusy)<<" tick="<<now<<"\n";
  std::cerr<<line.str();
 }
 if(kind==NoAnswer)return;
 if(!heard){status|=TimedOut;return;}
 status|=Responded;
 // A long answer is read word by word while the bus is still busy.
 if(kind==LongAnswer){status|=CommandBusy;tailDone=now+identityTail;}
}
uint64_t MemoryCard::next() const{
 if(stopNow)return 0;
 uint64_t t=~0ull;for(auto at:{commandDone,tailDone,programDone,dataReady})if(at)t=std::min(t,at);return t;
}
// Writes are refused as if no card answered: that the DSP makes any is not known.
int MemoryCard::otherHostCommand(unsigned index,uint32_t arg,uint8_t out[17],uint64_t now){
 otherReading=false;++otherCommands;
 if((index>=24&&index<=28)||(index>=35&&index<=38)||index==42)return 0;
 const auto keptWords=words;const auto keptCount=wordCount,keptAt=wordAt;
 const auto keptPosition=position;const auto keptGroup=readGroup;int length=0;
 if(execute(index,arg,now)){
  if((index==17||index==18)&&flow==Flow::FromCard){
   // The transfer is the other host's; the MCU's controller has none.
   flow=Flow::None;remaining=0;open=false;status&=~uint32_t(DataBusy);dataReady=0;readGroup=keptGroup;
   otherPosition=arg;otherReading=true;position=keptPosition;
   if(index==17)state=State::Transfer;
  }
  if(wordCount==4){
   out[0]=0x3f;for(unsigned i=0;i<16;i++)out[1+i]=uint8_t(words[i/4]>>(24-8*(i%4)));
   length=17;
  }else{
   out[0]=index==1?0x3f:uint8_t(index);
   for(unsigned i=0;i<4;i++)out[1+i]=uint8_t(words[0]>>(24-8*i));
   out[5]=index==1?0xff:uint8_t(crc7(out,5)<<1|1);length=6;
  }
 }
 if(std::getenv("ITERUM_TRACE_CARD")){std::cerr<<"ADSP CARD: command "<<index<<" argument "<<std::hex<<arg<<std::dec<<" length "<<length<<" state "<<unsigned(state)<<" at "<<now<<"\n";}
 words=keptWords;wordCount=keptCount;wordAt=keptAt;return length;
}
int MemoryCard::otherHostRead(uint8_t* out,int n){
 int i=0;for(;i<n&&otherReading&&otherPosition<contents.size();i++)out[i]=contents[otherPosition++];
 otherBytes+=unsigned(i);return i;
}
}
