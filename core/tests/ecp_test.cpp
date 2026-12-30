#include "../src/ecp_identity.hpp"
#include "../src/memory_card.hpp"
#include <algorithm>
#include <cstring>
#include <iomanip>
#include <iostream>
#include <sstream>
using namespace iterum;
namespace {
unsigned checks=0;
void require(bool b,const char* name){if(!b)throw std::runtime_error(name);++checks;}
template<class F> void rejects(F f,const char* name){bool bad=false;try{f();}catch(const std::runtime_error&){bad=true;}require(bad,name);}
void put(Bytes& b,size_t off,uint32_t v,unsigned n){for(unsigned i=0;i<n;i++)b.at(off+i)=uint8_t(v>>(8*i));}
void putbe(Bytes& b,size_t off,uint32_t v){for(unsigned i=0;i<4;i++)b.at(off+i)=uint8_t(v>>(24-8*i));}
ecp::Block encode(ecp::Token t,unsigned a,unsigned offset,unsigned delta,bool xor2){
 ecp::Block p{};for(unsigned i=0;i<8;i++){p[i]=uint8_t(a*t[i]+offset+(xor2?i^2u:i));p[i+8]=uint8_t(p[i]+delta);}return p;
}
struct Fixture{Bytes tables,cipher;};
Fixture fixture(const ecp::Block& p){
 Fixture f{Bytes(0x2807c),Bytes(16)};auto& b=f.tables;
 putbe(b,0,0x11223344);putbe(b,4,2);putbe(b,12,12);
 std::memcpy(b.data()+0x10,"WBAESDecrypt",12);std::memcpy(b.data()+0x28,"Standard_Beta",13);
 uint32_t sumI=0,sumF=0;
 // Separate position-specific lookup contributions. The intermediate rounds
 // implement the row shift and the final table applies another shift and an
 // index-dependent XOR. Construct the input independently by undoing that.
 for(unsigned r=0;r<9;r++)for(unsigned pos=0;pos<16;pos++)for(unsigned x=0;x<256;x++){
  const uint32_t w=uint32_t(x)<<(24-8*(pos%4));
  putbe(b,0x74+4*((r*16+pos)*256+x),w);sumI+=w;
 }
 for(unsigned pos=0;pos<16;pos++)for(unsigned x=0;x<256;x++){
  uint32_t w=x^(pos*13u);putbe(b,0x24078+4*(pos*256+x),w);sumF+=w;
 }
 putbe(b,0x24074,sumI);putbe(b,0x28078,sumF);
 for(unsigned i=0;i<16;i++){
  // Ten inverse row shifts equal two (period four).
  unsigned row=i%4,col=i/4,src=4*((col+4-2*row%4)%4)+row;
  f.cipher[src]=uint8_t(p[i]^(i*13u));
 }
 return f;
}
struct Disk {
 Bytes image;
 size_t base,fat,root,data;
 unsigned next=2,clusters;
 bool fat12;
 Disk(bool mbr,bool small):image((small?2u:8u)<<20),base(mbr?32*512:0),fat(base+512),fat12(small){
  unsigned total=unsigned((image.size()-base)/512),fz=small?12:64;
  root=base+(1+2*fz)*512;data=root+512*2;clusters=unsigned((image.size()-data)/512);
  image[base]=0xeb;image[base+510]=0x55;image[base+511]=0xaa;
  put(image,base+11,512,2);image[base+13]=1;put(image,base+14,1,2);
  image[base+16]=2;put(image,base+17,32,2);put(image,base+19,total,2);
  image[base+21]=0xf8;put(image,base+22,fz,2);setFat(0,small?0xff8:0xfff8);setFat(1,small?0xfff:0xffff);
  if(mbr){image[446+4]=small?1:6;put(image,454,32,4);put(image,458,total,4);image[510]=0x55;image[511]=0xaa;}
 }
 void setFat(unsigned c,unsigned value){
  if(!fat12){put(image,fat+2*c,value,2);return;}
  size_t off=fat+c+c/2;unsigned current=little(image.data()+off,2);
  put(image,off,(c&1)?(current&15)|(value<<4):(current&0xf000)|value,2);
 }
 unsigned store(const Bytes& b){
  unsigned count=unsigned(std::max<size_t>(1,(b.size()+511)/512)),first=next;
  for(unsigned i=0;i<count;i++){
   unsigned c=next;next+=2; // intentionally fragmented
   if(c>=clusters+2)throw std::runtime_error("test disk full");
   setFat(c,i+1==count?(fat12?0xfff:0xffff):next);
   size_t n=i*512<b.size()?std::min<size_t>(512,b.size()-i*512):0;
   if(n)std::copy_n(b.begin()+i*512,n,image.begin()+data+(c-2)*512);
  }
  return first;
 }
 size_t at(unsigned c){return data+(c-2)*512;}
 void dirent(size_t off,const char* name,unsigned attr,unsigned c,unsigned n){
  std::memcpy(image.data()+off,name,11);image[off+11]=uint8_t(attr);
  put(image,off+26,c,2);put(image,off+28,n,4);
 }
 void game(size_t rootEntry,const char* dirname,const Fixture& f,bool validApp=true,bool complete=true){
  unsigned dir=store(Bytes(512)),nc=store(f.cipher),key=store(f.tables);
  Bytes app(64);put(app,0,validApp?0x10000079:0,4);std::memcpy(app.data()+16,"EPOC",4);
  auto ac=store(app);
  dirent(rootEntry,dirname,16,dir,0);
  auto d=at(dir);
  dirent(d,"NC      DAT",32,nc,unsigned(f.cipher.size()));
  dirent(d+32,"CWIVENC DAT",32,key,unsigned(f.tables.size()));
  dirent(d+64,"CIS     DAT",32,0,0);
  if(complete)dirent(d+96,"CWP     DAT",32,0,0);
  dirent(d+128,"GAME    APP",32,ac,unsigned(app.size()));
 }
};
std::string hex(const std::array<uint8_t,16>& cid){
 std::ostringstream s;for(auto v:cid)s<<std::hex<<std::setw(2)<<std::setfill('0')<<unsigned(v);return s.str();
}
std::array<uint8_t,16> response(MemoryCard& m){
 uint64_t t=0;
 auto cmd=[&](unsigned index,uint32_t arg,unsigned kind){
  m.write(7,index,t);m.write(8,arg,t);m.write(1,kind<<2|1,t);t+=m.commandTicks;m.advance(t);
 };
 cmd(0,0,0);cmd(1,0,2);require(m.read(8)==0x80ff8000,"OCR");
 cmd(2,0,3);std::array<uint8_t,16> raw{};
 for(unsigned i=0;i<4;i++){
  const auto w=m.read(8);for(unsigned j=0;j<4;j++)raw[4*i+j]=uint8_t(w>>(24-8*j));
 }
 return raw;
}
}
int main(){try{
 const ecp::Token glim={0,4,0,0x0b,0x37,0xd8,0x17,0xd8};
 const ecp::Token one={0,4,0,0x0b,0x2b,0x18,0x79,0x7d};
 const ecp::Token civ={0,4,0,0x0b,0x7b,0xd9,0x6b,0x8c};
 const ecp::Block worked={0xb2,0x1f,0xb0,0x5a,0x03,0x7f,0xa1,0x7d,0xba,0x27,0xb8,0x62,0x0b,0x87,0xa9,0x85};
 require(ecp::recoverToken(worked)==glim,"known Glimmerati affine fixture");
 const ecp::Block retail={0xb2,0x1f,0xb0,0x5a,0x82,0x3f,0x82,0x19,0xba,0x27,0xb8,0x62,0x8a,0x47,0x8a,0x21};
 const ecp::Token retailToken={0,4,0,0x0b,0x24,0x18,0x4a,0x6c};
 require(ecp::recoverToken(retail)==retailToken,"separate retail Glimmerati fixture");

 require(ecp::recoverToken(encode(one,243,0xe8,0xf8,true))==one,"ONE affine fixture");
 require(ecp::recoverToken(encode(glim,177,0x90,8,false))==glim,"Civilization pre-retail fixture");
 require(ecp::recoverToken(encode(civ,177,0x90,8,false))==civ,"Civilization retail fixture");
 auto bad=worked;bad[15]^=1;rejects([&]{ecp::recoverToken(bad);},"bad affine delta rejected");
 auto f=fixture(worked);
 require(ecp::decrypt(f.tables,f.cipher)==worked,"full white-box block walk");
 auto corrupt=f.tables;corrupt[0x75]^=1;rejects([&]{ecp::decrypt(corrupt,f.cipher);},"intermediate checksum");
 corrupt=f.tables;corrupt[0x24079]^=1;rejects([&]{ecp::decrypt(corrupt,f.cipher);},"final checksum");
 corrupt=f.tables;corrupt.resize(0x2807b);rejects([&]{ecp::decrypt(corrupt,f.cipher);},"truncated table");
 for(bool mbr:{false,true})for(bool small:{false,true}){
  Disk disk(mbr,small);disk.game(disk.root,"GAME       ",f);
  auto r=ecp::recover(disk.image);
  require(r.result==ecp::Result::Recovered&&r.token==glim,"FAT12/16 MBR/superfloppy fragmented files");
  MemoryCard card;card.insert(disk.image,true);const auto base=card.cid;
  auto manual=base;manual[0]=7;manual[15]=uint8_t(MemoryCard::crc7(manual.data(),15)<<1|1);
  auto log=card.identify(false,hex(manual));
  require(log.find("automatic ECP CID")!=std::string::npos&&std::equal(glim.begin(),glim.end(),card.cid.begin()+1),"disabled saved manual CID uses auto");
  require(card.cid[0]==base[0]&&card.cid[9]==1&&card.cid[15]==uint8_t(MemoryCard::crc7(card.cid.data(),15)<<1|1),"synthetic metadata and CRC");
  require(response(card)==card.cid,"CMD2 emits computed raw CID");
  auto raw=card.cid;std::reverse(raw.begin(),raw.end());
  ecp::Token guest{};for(unsigned i=0;i<8;i++)guest[i]=raw[14-i];
  require(guest==glim,"expected reversed guest response mapping");
  require(card.contents==disk.image&&card.writeProtected&&!card.changed,"image and media type unchanged");
  card.insert(disk.image,true);card.identify(true,hex(manual));
  require(card.cid==manual,"enabled manual override is exact");
  card.insert(disk.image,true);card.identify(false,"invalid saved CID");
  require(std::equal(glim.begin(),glim.end(),card.cid.begin()+1),"disabled invalid manual is ignored");
  card.insert(disk.image,true);rejects([&]{card.identify(true,"bad");},"enabled malformed manual rejected");
  card.insert(disk.image,true);card.identify(true,"");
  require(std::equal(glim.begin(),glim.end(),card.cid.begin()+1),"enabled empty manual uses auto");
 }
 ecp::Block message{};for(unsigned i=0;i<message.size();i++)message[i]=uint8_t(i);
 const ecp::Digest hash={0x56,0x17,0x8b,0x86,0xa5,0x7f,0xac,0x22,0x89,0x9a,0x99,0x64,0x18,0x5c,0x2c,0xc9,0x6e,0x7d,0xa5,0x89};
 require(ecp::identityHash(message)==hash,"SHA-1 independent 16-byte vector");
 const ecp::Digest digest={0x7b,0x93,0xf5,0xef,0xf3,0x29,0x68,0xc1,0x09,0xaf,0x27,0xeb,0xf1,0x82,0x3f,0xbb,0x55,0xf8,0xf8,0x11};
 Bytes flash(4096);for(unsigned i=0;i<128;i++)for(unsigned j=0;j<9;j++)flash[512+12*i+j]=uint8_t(i*3+j*17+11);
 require(ecp::manufacturer(flash,512,glim,digest)==0x42,"unique nokia.dat MID");
 rejects([&]{ecp::manufacturer(flash,512,glim,ecp::Digest{});},"wrong nokia.dat digest rejected");
 rejects([&]{ecp::manufacturer(flash,4095,glim,digest);},"truncated firmware table refused");
 auto broken=flash;broken[512+9]=1;
 rejects([&]{ecp::manufacturer(broken,512,glim,digest);},"invalid table padding rejected");
 Disk retailCard(true,false);retailCard.game(retailCard.root,"GAME       ",f);
 auto digestCluster=retailCard.store(Bytes(digest.begin(),digest.end()));
 retailCard.dirent(retailCard.root+32,"NOKIA   DAT",32,digestCluster,20);
 MemoryCard resolved;resolved.insert(retailCard.image,true);
 auto selected=resolved.identify(false,"",&flash,512);
 require(resolved.cid[0]==0x42&&selected.find("verified manufacturer 42")!=std::string::npos,"mount-time manufacturer resolution");
 require(std::equal(glim.begin(),glim.end(),resolved.cid.begin()+1)&&resolved.cid[15]==uint8_t(MemoryCard::crc7(resolved.cid.data(),15)<<1|1),"CID after manufacturer CRC");
 resolved.insert(retailCard.image,true);
 auto ownCid=resolved.cid;ownCid[0]=0x33;ownCid[15]=uint8_t(MemoryCard::crc7(ownCid.data(),15)<<1|1);
 resolved.identify(true,hex(ownCid),&flash,512);
 require(resolved.cid==ownCid,"manual MID not replaced by automatic hash");
 resolved.identify(false,hex(ownCid),&flash,512);
 require(resolved.cid[0]==0x42&&std::equal(glim.begin(),glim.end(),resolved.cid.begin()+1),"new automatic selection does not retain old manual CID");
 retailCard.image[retailCard.at(digestCluster)]^=1;
 resolved.insert(retailCard.image,true);
 selected=resolved.identify(false,"",&flash,512);
 require(selected.find("manufacturer unresolved")!=std::string::npos&&resolved.cid[0]==0&&std::equal(glim.begin(),glim.end(),resolved.cid.begin()+1),"bad hash warns without guessing");
 Disk ordinary(true,false);MemoryCard card;card.insert(ordinary.image,false);auto base=card.cid;
 require(ecp::recover(ordinary.image).result==ecp::Result::NotFound,"ordinary FAT card");
 card.identify(false,"");require(card.cid==base&&!card.writeProtected,"ordinary card unchanged");
 Disk lfn(true,false);
 lfn.game(lfn.root,"GAME       ",f);
 // Re-encode NC.DAT's first short entry as an LFN + alias, preserving
 // its cluster/size. This simulates make_card.py's lower-case name.
 auto first=lfn.at(unsigned(little(lfn.image.data()+lfn.root+26,2)));
 std::move_backward(lfn.image.begin()+first,lfn.image.begin()+first+160,lfn.image.begin()+first+192);
 auto alias=first+32;std::memcpy(lfn.image.data()+alias,"NC~1    DAT",11);
 unsigned checksum=0;for(unsigned i=0;i<11;i++)checksum=(((checksum>>1)|(checksum<<7))+lfn.image[alias+i])&255;
 std::fill_n(lfn.image.begin()+first,32,uint8_t(0));lfn.image[first]=0x41;lfn.image[first+11]=0xf;
 lfn.image[first+13]=uint8_t(checksum);
 const unsigned lfnOffsets[]={1,3,5,7,9,14,16,18,20,22,24,28,30};
 const std::string name="nc.dat";
 for(unsigned i=0;i<13;i++)put(lfn.image,first+lfnOffsets[i],i<name.size()?uint8_t(name[i]):i==name.size()?0:0xffff,2);
 require(ecp::recover(lfn.image).result==ecp::Result::Recovered,"validated lower-case LFN marker");
 lfn.image[first+13]^=1;
 require(ecp::recover(lfn.image).result==ecp::Result::Unsupported,"invalid LFN checksum not trusted");
 Disk incomplete(true,false);incomplete.game(incomplete.root,"GAME       ",f,true,false);
 require(ecp::recover(incomplete.image).result==ecp::Result::Unsupported,"incomplete marker set");
 Disk invalid(true,false);invalid.game(invalid.root,"GAME       ",f,false);
 require(ecp::recover(invalid.image).result==ecp::Result::Unsupported,"non-E32 APP refused");
 Disk ambiguous(true,false);ambiguous.game(ambiguous.root,"GAME       ",f);ambiguous.game(ambiguous.root+32,"OTHER      ",f);
 require(ecp::recover(ambiguous.image).result==ecp::Result::Unsupported,"ambiguous game directories refused");
 card.insert(ambiguous.image,true);
 rejects([&]{card.identify(false,"");},"ambiguous ECP requires manual CID, never ordinary fallback");
 card.insert(incomplete.image,true);
 rejects([&]{card.identify(false,"");},"incomplete ECP requires manual CID even without nokia.dat");
 card.insert(invalid.image,true);
 rejects([&]{card.identify(false,"");},"invalid ECP requires manual CID");
 card.insert(Bytes(8192,0),false);
 auto blankLog=card.identify(false,"");
 require(card.ordinarySynthetic&&mmc::isSyntheticCid(card.cid)&&blankLog.find("blank unformatted")!=std::string::npos,"zeroed blank media gets ordinary synthetic CID");
 card.insert(Bytes(8192,0xff),false);
 card.identify(false,"");
 require(card.ordinarySynthetic&&mmc::isSyntheticCid(card.cid),"erased blank media gets ordinary synthetic CID");
 card.insert(Bytes(8192,0x35),true);
 rejects([&]{card.identify(false,"");},"unclassified nonblank unsupported media requires manual CID");
 Disk cycle(true,false);auto c=cycle.store(Bytes(512));cycle.dirent(cycle.root,"CYCLE      ",16,c,0);
 cycle.dirent(cycle.at(c),"CYCLE      ",16,c,0);
 require(ecp::recover(cycle.image).result==ecp::Result::Unsupported,"cyclic directories refused");
 // Independent MMC verification on a non-ECP card.
 Disk nonEcp(true,false);
 auto digestAt=nonEcp.store(Bytes(digest.begin(),digest.end()));
 nonEcp.dirent(nonEcp.root,"NOKIA   DAT",32,digestAt,20);
 auto evidence=ecp::recover(nonEcp.image);
 require(evidence.result==ecp::Result::NotFound&&evidence.hasNokiaDat&&evidence.nokiaDat==digest,"non-ECP root digest inspected");
 auto original=mmc::Cid{0x42,0,4,0,0x0b,0x37,0xd8,0x17,0xd8,1,0x12,0x34,0x56,0x78,0x57,0};
 original[15]=uint8_t(MemoryCard::crc7(original.data(),15)<<1|1);
 require(mmc::manufacturer(flash,512,mmc::productName(original),digest)==0x42,"independent MMC manufacturer");
 MemoryCard ne;ne.insert(nonEcp.image,true);
 rejects([&]{ne.identify(false,"",&flash,512);},"digest without candidate cannot invent identity");
 auto named=original;named[0]=0x52;
 auto corrected=ne.identify(false,"",&flash,512,named);
 require(ne.cid==original&&corrected.find("manufacturer corrected")!=std::string::npos&&!ne.ordinarySynthetic,"MID corrected only with retained CRC");
 require(response(ne)==original,"non-ECP verified raw CID emitted");
 ne.insert(nonEcp.image,true);
 auto corruptCandidate=named;corruptCandidate[15]^=2;
 rejects([&]{ne.identify(false,"",&flash,512,corruptCandidate);},"bad recorded CRC refuses correction");
 corruptCandidate=named;corruptCandidate[8]^=1;
 rejects([&]{ne.identify(false,"",&flash,512,corruptCandidate);},"wrong recorded product refused");
 ne.identify(true,hex(original),&flash,512);
 require(ne.cid==original&&!ne.ordinarySynthetic,"manual takes precedence");
 auto other=original;other[0]=0x52;other[15]=uint8_t(MemoryCard::crc7(other.data(),15)<<1|1);
 auto warning=ne.identify(true,hex(other),&flash,512);
 require(ne.cid==other&&warning.find("WARNING")!=std::string::npos,"manual mismatch warns but does not replace");
 auto mislabeled=mmc::candidateFromFilename("Mile High Pinball (MMC-ID 56785737-80011234-b7fd97f-6000400) (Retail).img");
 require(mislabeled&&mmc::hexCid(*mislabeled)=="060004000b7fd97f8001123456785737","archive word ordering and missing leading zeroes");
 require(!mmc::candidateFromFilename("bad (MMC-ID 1-2-3-g).img"),"invalid candidate rejected");
 require(!mmc::candidateFromFilename("bad (MMC-ID 1-2-3-123456789).img"),"oversized word rejected");
 require(!mmc::candidateFromFilename("bad (MMC-ID 1-2-3-4) (MMC-ID 1-2-3-4).img"),"ambiguous label rejected");
 Disk invalidDat(true,false);
 auto tiny=invalidDat.store(Bytes(19));invalidDat.dirent(invalidDat.root,"NOKIA   DAT",32,tiny,19);
 ne.insert(invalidDat.image,true);
 rejects([&]{ne.identify(false,"",&flash,512,original);},"malformed nokia.dat never treated as missing");

 // Per-image synthetic identities are stable across mounts, card modes,
 // and host endianness; a sidecar can retain the original after guest writes.
 Disk oneDisk(true,false),differentDisk(true,false);
 differentDisk.image.back()=1;
 MemoryCard aCard,bCard,cCard;
 aCard.insert(oneDisk.image,true);
 auto ordinaryLog=aCard.identify(false,"",&flash,512);
 require(aCard.ordinarySynthetic&&mmc::isSyntheticCid(aCard.cid)&&ordinaryLog.find("ordinary synthetic CID")!=std::string::npos,"ordinary fallback with valid CRC");
 bCard.insert(oneDisk.image,false);bCard.identify(false,"");
 require(aCard.cid==bCard.cid&&bCard.ordinarySynthetic,"identical image same CID across modes");
 cCard.insert(differentDisk.image,false);cCard.identify(false,"");
 require(aCard.cid!=cCard.cid&&mmc::isSyntheticCid(cCard.cid),"different image different CID");
 cCard.restoreSyntheticIdentity(hex(aCard.cid));
 require(cCard.cid==aCard.cid,"persistent original synthetic identity restored");
 rejects([&]{cCard.restoreSyntheticIdentity(hex(original));},"real CID rejected as synthetic state");
 cCard.setInserted(false);cCard.setInserted(true);
 require(cCard.cid==aCard.cid,"hot swap retains synthetic CID");
 cCard.identify(true,hex(original));
 rejects([&]{cCard.restoreSyntheticIdentity(hex(aCard.cid));},"manual identity cannot be overwritten by state");
 require(cCard.cid==original&&!cCard.ordinarySynthetic,"manual CID still exact");
 // Bounded independent digest recovery, with a suffix not supplied to the search.
 mmc::ProductName expectedProduct={0,0x0b,0,0,1,0xa5};
 mmc::Block msg{};msg[0]=0x16;std::copy(expectedProduct.begin(),expectedProduct.end(),msg.begin()+1);
 std::copy_n(flash.begin()+512+12*(expectedProduct[5]&127),9,msg.begin()+7);
 const auto targetDigest=mmc::identityHash(msg);
 mmc::RecoveryOptions search;search.workers=2;search.suffixLimit=512;
 uint64_t reported=0;
 search.progress=[&](uint64_t tested,uint64_t total,double){if(total!=1024||tested>total)throw std::runtime_error("bounded recovery progress");reported=tested;};
 auto hit=mmc::recoverProduct(flash,512,targetDigest,search);
 require(hit&&hit->manufacturer==0x16&&hit->product==expectedProduct&&reported==hit->tested,"digest-only product recovery");
 const auto reconstructed=mmc::recoveredCid(hit->manufacturer,hit->product);
 require(mmc::validCid(reconstructed)&&reconstructed[1]==0&&reconstructed[2]==4&&mmc::productName(reconstructed)==expectedProduct,"recovered CID valid synthetic fields");
 auto limited=search;limited.progress={};limited.suffixLimit=256;
 require(!mmc::recoverProduct(flash,512,targetDigest,limited),"bounded no-match");
 auto badOptions=limited;badOptions.manufacturers={7,7};
 rejects([&]{mmc::recoverProduct(flash,512,targetDigest,badOptions);},"duplicate manufacturers rejected");
 badOptions=limited;badOptions.workers=65;
 rejects([&]{mmc::recoverProduct(flash,512,targetDigest,badOptions);},"invalid thread count rejected");
 rejects([&]{mmc::recoverProduct(flash,flash.size()-1,targetDigest,limited);},"unqualified key table rejected");
 auto explicitMid=limited;explicitMid.suffixLimit=512;explicitMid.manufacturers={0x16};
 require(bool(mmc::recoverProduct(flash,512,targetDigest,explicitMid)),"explicit manufacturer supported");

 Disk onlyDigest(true,false);auto dc=onlyDigest.store(Bytes(targetDigest.begin(),targetDigest.end()));
 onlyDigest.dirent(onlyDigest.root,"NOKIA   DAT",32,dc,20);
 MemoryCard digestCard;digestCard.insert(onlyDigest.image,true);
 auto digestLog=digestCard.identify(false,"",&flash,512,{},&search);
 require(digestCard.cid==reconstructed&&digestCard.digestRecovery&&!digestCard.digestCacheHit&&digestLog.find("recovered from nokia.dat")!=std::string::npos,"digest-only card mount");
 require(response(digestCard)==reconstructed,"digest-recovered CID emitted by controller");
 const auto savedRecovery=*digestCard.digestRecovery;
 auto parsed=mmc::parseRecoveryCache(mmc::recoveryCacheText(savedRecovery));
 require(parsed&&parsed->cid==savedRecovery.cid&&parsed->digest==targetDigest,"recovery cache serialization");
 require(!mmc::parseRecoveryCache("wrong magic"),"invalid cache refused");
 require(!mmc::parseRecoveryCache(mmc::recoveryCacheText(savedRecovery)+"extra"),"trailing cache data refused");
 digestCard.insert(onlyDigest.image,true);
 digestLog=digestCard.identify(false,"",&flash,512,{},nullptr,parsed);
 require(digestCard.cid==reconstructed&&digestCard.digestCacheHit&&digestLog.find("verified digest cache")!=std::string::npos,"valid cache with search disabled");
 auto stale=savedRecovery;stale.digest[0]^=1;
 rejects([&]{digestCard.identify(false,"",&flash,512,{},nullptr,stale);},"digest mismatch invalidates cache");
 auto wrongProduct=expectedProduct;wrongProduct[5]^=1;
 auto wrongCache=savedRecovery;wrongCache.cid=mmc::recoveredCid(0x16,wrongProduct);
 rejects([&]{digestCard.identify(false,"",&flash,512,{},nullptr,wrongCache);},"valid CRC but wrong product rejected");
 auto wrongMid=savedRecovery;wrongMid.cid=mmc::recoveredCid(7,expectedProduct);
 rejects([&]{digestCard.identify(false,"",&flash,512,{},nullptr,wrongMid);},"valid CRC but wrong manufacturer rejected");
 auto wrongMeta=savedRecovery;wrongMeta.cid[10]^=1;wrongMeta.cid[15]=uint8_t(mmc::crc7(wrongMeta.cid.data(),15)<<1|1);
 rejects([&]{digestCard.identify(false,"",&flash,512,{},nullptr,wrongMeta);},"unverified physical metadata not cached");
 auto badCrc=savedRecovery;badCrc.cid[15]^=2;
 require(!mmc::parseRecoveryCache(mmc::recoveryCacheText(badCrc)),"bad CRC cache rejected");
 digestCard.identify(false,"",&flash,512,{},&search,stale);
 require(digestCard.cid==reconstructed&&!digestCard.digestCacheHit,"stale cache repaired by recovery");
 digestCard.identify(true,hex(original),&flash,512,{},&search,savedRecovery);
 require(digestCard.cid==original&&!digestCard.digestRecovery,"manual overrides verified recovery cache");
 std::cout<<checks<<" ECP and MMC identity checks passed\n";return 0;
}catch(const std::exception& e){std::cerr<<"ECP test failed: "<<e.what()<<"\n";return 1;}}
