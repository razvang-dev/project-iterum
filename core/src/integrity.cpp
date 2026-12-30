#include "integrity.hpp"
#include "known_firmware.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
namespace iterum {
Md5 md5(const uint8_t* data,size_t size){
 static const auto constants=[]{std::array<uint32_t,64> k{};for(unsigned i=0;i<64;i++)k[i]=uint32_t(std::floor(std::fabs(std::sin(double(i+1)))*4294967296.0));return k;}();
 constexpr unsigned shifts[4][4]={{7,12,17,22},{5,9,14,20},{4,11,16,23},{6,10,15,21}};
 uint32_t h[4]={0x67452301,0xefcdab89,0x98badcfe,0x10325476};
 auto block=[&](const uint8_t* p){
  uint32_t w[16];for(unsigned i=0;i<16;i++)w[i]=little(p+4*i,4);
  uint32_t a=h[0],b=h[1],c=h[2],d=h[3];
  for(unsigned i=0;i<64;i++){
   uint32_t f;unsigned g;
   if(i<16){f=(b&c)|(~b&d);g=i;}
   else if(i<32){f=(d&b)|(~d&c);g=(5*i+1)&15;}
   else if(i<48){f=b^c^d;g=(3*i+5)&15;}
   else{f=c^(b|~d);g=(7*i)&15;}
   const uint32_t x=a+f+constants[i]+w[g];const unsigned s=shifts[i/16][i&3];
   a=d;d=c;c=b;b+=(x<<s)|(x>>(32-s));
  }
  h[0]+=a;h[1]+=b;h[2]+=c;h[3]+=d;
 };
 size_t p=0;for(;p+64<=size;p+=64)block(data+p);
 uint8_t tail[128]{};const size_t rest=size&63;std::copy_n(data+p,rest,tail);tail[rest]=0x80;
 const size_t length=rest<56?64:128;
 for(unsigned i=0;i<8;i++)tail[length-8+i]=uint8_t(uint64_t(size)*8>>(8*i));
 block(tail);if(length==128)block(tail+64);
 Md5 out{};for(unsigned i=0;i<16;i++)out[i]=uint8_t(h[i/4]>>(8*(i&3)));
 return out;
}
// Chip 0's last MiB is mapped behind the other chips; NEM-4's second chip
// gives the ROM only its lower half (the rest is C:).
Bytes romView(const Image& i){
 constexpr size_t MiB=1024*1024;
 const auto& first=i.banks.at(0);const size_t split=first.size()-MiB;
 Bytes rom(first.begin(),first.begin()+split);
 rom.insert(rom.end(),i.banks.at(1).begin(),i.banks[1].begin()+4*MiB);
 if(i.banks.size()>2)rom.insert(rom.end(),i.banks[2].begin(),i.banks[2].end());
 rom.insert(rom.end(),first.begin()+split,first.end()-0x10000); // not the settings sectors
 return rom;
}
Integrity checkIntegrity(const Image& i){
 const auto rom=romView(i);Integrity result;
 auto check=[&](size_t at){
  RomRange r;const auto* p=i.banks[0].data()+at;
  r.first=little(p,4);r.last=little(p+4,4);std::copy_n(p+8,16,r.expected.begin());
  r.present=r.first!=0xffffffffu||r.last!=0xffffffffu;
  constexpr uint32_t base=0x50000000;
  if(!r.present||r.first<base||r.last<r.first||size_t(r.last-base)>=rom.size())return r;
  r.actual=md5(rom.data()+(r.first-base),size_t(r.last-r.first)+1);r.valid=r.actual==r.expected;
  return r;
 };
 result.language=check(0x8f00);result.main=check(0x8f18);
 return result;
}
Sha256 sha256(const uint8_t* data,size_t size){
 static constexpr uint32_t k[64]={
  0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,
  0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
  0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
  0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
  0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,
  0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
  0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,
  0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2};
 std::array<uint32_t,8> h{0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19};
 auto ror=[](uint32_t x,unsigned s){return (x>>s)|(x<<(32-s));};
 auto block=[&](const uint8_t* p){
  uint32_t w[64];for(unsigned i=0;i<16;i++)w[i]=uint32_t(p[4*i])<<24|uint32_t(p[4*i+1])<<16|uint32_t(p[4*i+2])<<8|p[4*i+3];
  for(unsigned i=16;i<64;i++)w[i]=w[i-16]+(ror(w[i-15],7)^ror(w[i-15],18)^(w[i-15]>>3))+w[i-7]+(ror(w[i-2],17)^ror(w[i-2],19)^(w[i-2]>>10));
  auto v=h;
  for(unsigned i=0;i<64;i++){
   const uint32_t x=v[7]+(ror(v[4],6)^ror(v[4],11)^ror(v[4],25))+((v[4]&v[5])^(~v[4]&v[6]))+k[i]+w[i];
   const uint32_t y=(ror(v[0],2)^ror(v[0],13)^ror(v[0],22))+((v[0]&v[1])^(v[0]&v[2])^(v[1]&v[2]));
   v[7]=v[6];v[6]=v[5];v[5]=v[4];v[4]=v[3]+x;v[3]=v[2];v[2]=v[1];v[1]=v[0];v[0]=x+y;
  }
  for(unsigned i=0;i<8;i++)h[i]+=v[i];
 };
 size_t p=0;for(;p+64<=size;p+=64)block(data+p);
 uint8_t tail[128]{};const size_t rest=size&63;std::copy_n(data+p,rest,tail);tail[rest]=0x80;
 const size_t length=rest<56?64:128;
 for(unsigned i=0;i<8;i++)tail[length-1-i]=uint8_t(uint64_t(size)*8>>(8*i));
 block(tail);if(length==128)block(tail+64);
 Sha256 out{};for(unsigned i=0;i<32;i++)out[i]=uint8_t(h[i/4]>>(24-8*(i&3)));
 return out;
}
static const KnownFirmware* known(const std::string& file,bool mcu){
 const auto data=loadFile(file);const auto digest=sha256(data.data(),data.size());
 std::string hex;for(auto b:digest){hex+="0123456789abcdef"[b>>4];hex+="0123456789abcdef"[b&15];}
 for(const auto& f:knownFirmware)if(f.mcu==mcu&&hex==f.sha256)return &f;
 return nullptr;
}
// The version text every ROM carries, in UTF-16 with literal "\n"s:
// "V 04.10\n09-09-2004\nRH-29\n(c)NMP", or "V 4.00\n..." on RH-47.
struct VersionText { std::string version,model; };
static VersionText versionText(const Bytes& rom){
 constexpr const char* shapes[]={"A 00.00\\n00-00-0000\\n","A 0.00\\n00-00-0000\\n"};
 for(size_t p=0;p+64<=rom.size();p++){
  if(rom[p]<'A'||rom[p]>'Z'||rom[p+1]||rom[p+2]!=' '||rom[p+3])continue;
  auto at=[&](size_t i){return rom[p+2*i+1]?0:rom[p+2*i];};
  for(const std::string shape:shapes){
   bool fits=true;
   for(size_t i=1;fits&&i<shape.size();i++){const int c=at(i);fits=shape[i]=='0'?c>='0'&&c<='9':c==shape[i];}
   if(!fits)continue;
   std::string text;for(size_t i=0;i<shape.size()+9;i++)text+=char(at(i));
   const auto model=text.substr(shape.size(),5),number=text.substr(2,shape.find('\\')-2);
   if(model!="RH-29"&&model!="NEM-4"&&model!="RH-47")continue;
   return {text.substr(0,1)+(number.size()<5?"0":"")+number+(text.substr(shape.size()+5)==" POS"?" POS":""),model};
  }
 }
 return {};
}
const char* Firmware::label() const {
 switch(origin){
  case Origin::Genuine:return "NOKIA GENUINE";
  case Origin::Prototype:return "NOKIA PROTOTYPE (rebuilt from a dump)";
  case Origin::Mismatched:return "NOKIA GENUINE FILES, NOT A MATCHING SET";
  default:return "CUSTOM OR UNKNOWN";
 }
}
Firmware loadFirmware(const std::string& id,const std::string& mcu,const std::string& ppmArgument){
 const std::string ppm=ppmArgument=="-"?"":ppmArgument;
 std::string name=id;Image image(board(id));
 try{image.load(mcu,false,true);}
 catch(const std::exception&){ // perhaps only the board is wrong
  name=id=="nem4"?"rh29":"nem4";image=Image(board(name));image.load(mcu,false,true);
 }
 auto own=boardOf(mcu);
 if(own=="rh29"){ // or its American sibling
  Image look(board(own));look.load(mcu,false,true);
  const auto model=versionText(romView(look)).model;
  own=model=="RH-47"?"rh47":model=="RH-29"?"rh29":name=="rh47"?name:own;
 }
 if(!own.empty()&&own!=name){name=own;image=Image(board(name));image.load(mcu,false,true);}
 if(!ppm.empty())image.load(ppm,true,true);
 Firmware f{image,name,{},Origin::Custom,"","",false};
 std::string notes;auto note=[&](const std::string& s){notes+=(notes.empty()?"":"; ")+s;};
 if(name!=id)note("this is "+std::string(f.image.model.name)+" firmware, so that model is used");
 try{decode(f.image);}catch(const std::exception& e){note(std::string(e.what())+", left as it is");}
 f.integrity=checkIntegrity(f.image);
 if(!f.integrity.main.valid){ // an image rebuilt from a phone's memory has the area plain already
  auto plain=checkIntegrity(image);
  if(plain.main.valid){f.image=image;f.integrity=plain;note("coded area is stored plain");}
 }
 const auto& check=f.integrity;f.bootable=check.verified();
 const auto* a=known(mcu,true);const auto* b=ppm.empty()?nullptr:known(ppm,false);
 f.version=a?std::string(a->version):versionText(romView(f.image)).version;
 if(a&&(ppm.empty()||b)){
  const bool original=a->original&&(!b||b->original);
  f.origin=!f.bootable?Origin::Mismatched:original?Origin::Genuine:Origin::Prototype;
 }else if(a||b)note(a?"the MCU is a known Nokia file, the PPM is not":"the PPM is a known Nokia file, the MCU is not");
 else note("no known Nokia file matches");
 if(f.image.damaged)note(std::to_string(f.image.damaged)+" records have bad checksums");
 if(f.image.skipped)note(std::to_string(f.image.skipped)+" records do not fit this phone's flash");
 if(f.bootable)note("ROM check passes");
 else{
  if(check.combined()&&!ppm.empty()&&check.language.valid)note("ROM check fails");
  else if(check.main.valid&&!check.language.present)note("no language pack; this MCU needs a PPM of its own version");
  else if(check.main.valid)note("the language pack does not match its MD5");
  else if(!ppm.empty()){
   Image alone(board(name));alone.load(mcu,false,true);try{decode(alone);}catch(const std::exception&){}
   const auto solo=checkIntegrity(alone);
   note(!solo.main.valid?"the MCU does not match its MD5":solo.combined()?"this MCU has its languages built in; try it without a PPM":"MCU and PPM are from different versions");
  }else note("the MCU does not match its MD5");
  note("trying anyway, but the phone's own start-up ROM check may halt it");
 }
 f.detail=notes;return f;
}
}
