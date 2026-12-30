#include "ecp_identity.hpp"
#include <algorithm>
#include <cstring>
#include <optional>
#include <utility>
#include <vector>

namespace iterum::ecp {
namespace {
constexpr size_t intermediate=0x74, intermediateSum=0x24074,
                 finalTable=0x24078, finalSum=0x28078, tableEnd=0x2807c;
uint32_t be(const uint8_t* p){
 return uint32_t(p[0])<<24|uint32_t(p[1])<<16|uint32_t(p[2])<<8|p[3];
}
void check(bool valid,const char* message){if(!valid)throw std::runtime_error(message);}
uint32_t sum(const Bytes& b,size_t from,size_t to){
 uint32_t total=0;for(size_t i=from;i<to;i+=4)total+=be(b.data()+i);return total;
}
unsigned position(unsigned i,bool xor2){return xor2?i^2u:i;}
struct Entry {
 std::string name;
 unsigned cluster=0;
 uint32_t size=0;
 bool directory=false;
};
std::string lower(std::string s){
 for(auto& c:s)if(c>='A'&&c<='Z')c=char(c-'A'+'a');
 return s;
}
std::string shortName(const uint8_t* p){
 auto trim=[](std::string s){while(!s.empty()&&s.back()==' ')s.pop_back();return s;};
 auto base=trim(std::string(reinterpret_cast<const char*>(p),8));
 auto ext=trim(std::string(reinterpret_cast<const char*>(p+8),3));
 return lower(base+(ext.empty()?"":"."+ext));
}
unsigned nameChecksum(const uint8_t* p){
 unsigned c=0;for(unsigned i=0;i<11;i++)c=(((c>>1)|(c<<7))+p[i])&255;return c;
}
// Standard short/long directory names. Use an LFN only if the complete sequence
// and its short-name checksum are valid. Non-ASCII characters cannot match our
// fixed markers but still permit walking the directory's cluster.
struct DirectoryReader {
 unsigned pending=0,checksum=0;
 std::string longName;
 bool done=false;
 std::vector<Entry> entries;
 void clear(){pending=0;longName.clear();}
 void scan(const uint8_t* p,size_t size){
  for(size_t i=0;i+32<=size&&!done;i+=32){
   const auto* e=p+i;
   if(!e[0]){done=true;break;}
   if(e[0]==0xe5){clear();continue;}
   if(e[11]==0x0f){
    const unsigned ordinal=e[0]&31;
    if(e[0]&0x40){
     clear();if(ordinal&&ordinal<=20){pending=ordinal;checksum=e[13];longName.resize(13*ordinal,'\0');}
    }
    if(!pending||ordinal!=pending||e[13]!=checksum||e[12]||little(e+26,2)){
     clear();continue;
    }
    constexpr unsigned offsets[]={1,3,5,7,9,14,16,18,20,22,24,28,30};
    for(unsigned j=0;j<13;j++){
     const auto c=little(e+offsets[j],2);
     longName[13*(ordinal-1)+j]=c==0xffff||!c?'\0':c<128?char(c):'?';
    }
    --pending;continue;
   }
   auto name=shortName(e);
   if(!pending&&!longName.empty()&&nameChecksum(e)==checksum){
    name=lower(longName.substr(0,longName.find('\0')));
   }
   clear();
   if(e[11]&8||name=="."||name==".."||name.empty())continue;
   check(entries.size()<65536,"FAT directory is too large");
   entries.push_back({std::move(name),unsigned(little(e+26,2)),little(e+28,4),bool(e[11]&16)});
  }
 }
};
// Bounded read-only FAT12/16 reader, independent of the MMC controller.
// Supports a superfloppy or a single primary FAT volume in an MBR.
class Volume {
 const Bytes& disk;
 size_t start=0,fat=0,root=0,rootBytes=0,data=0,clusterBytes=0;
 unsigned count=0;
 bool fat12=false;
 bool geometry(size_t base,size_t maxSectors){
  const auto* p=disk.data()+base;
  if(p[510]!=0x55||p[511]!=0xaa||little(p+11,2)!=512)return false;
  const unsigned spc=p[13],reserved=little(p+14,2),copies=p[16],roots=little(p+17,2),fatSectors=little(p+22,2);
  const size_t total=little(p+19,2)?little(p+19,2):little(p+32,4);
  if(!spc||(spc&(spc-1))||spc>128||!reserved||!copies||copies>2||!roots||!fatSectors||total>maxSectors)return false;
  const size_t dirSectors=(size_t(roots)*32+511)/512;
  const size_t dataSector=reserved+size_t(copies)*fatSectors+dirSectors;
  if(total<=dataSector)return false;
  const size_t clusters=(total-dataSector)/spc;
  if(!clusters||clusters>=65525)return false;
  const bool is12=clusters<4085;
  const size_t fatNeeded=is12?((clusters+2)*3+1)/2:(clusters+2)*2;
  if(fatNeeded>size_t(fatSectors)*512)return false;
  start=base;fat=start+size_t(reserved)*512;
  root=start+(reserved+size_t(copies)*fatSectors)*512;rootBytes=size_t(roots)*32;
  data=start+dataSector*512;clusterBytes=size_t(spc)*512;count=unsigned(clusters);fat12=is12;
  return true;
 }
 bool validCluster(unsigned c) const {return c>=2&&c<count+2&&c<(fat12?0xff0u:0xfff0u);}
 size_t offset(unsigned c) const {check(validCluster(c),"invalid FAT cluster");return data+size_t(c-2)*clusterBytes;}
 bool end(unsigned c) const {return c>=(fat12?0xff8u:0xfff8u);}
 unsigned next(unsigned c) const {
  check(validCluster(c),"invalid FAT cluster");
  if(!fat12)return little(disk.data()+fat+2*c,2);
  unsigned word=little(disk.data()+fat+c+c/2,2);return (c&1)?word>>4:word&0xfff;
 }
public:
 explicit Volume(const Bytes& image):disk(image){
  check(disk.size()>=512,"card has no FAT boot sector");
  if(geometry(0,disk.size()/512))return;
  check(disk[510]==0x55&&disk[511]==0xaa,"unsupported partition or FAT format");
  unsigned matches=0;
  for(unsigned i=0;i<4;i++){
   const auto* p=disk.data()+446+16*i;
   if(p[4]!=1&&p[4]!=4&&p[4]!=6&&p[4]!=0x0e)continue;
   const size_t sector=little(p+8,4),length=little(p+12,4),total=disk.size()/512;
   if(!sector||sector>=total||!length||length>total-sector)continue;
   if(geometry(sector*512,length))++matches;
  }
  check(matches==1,"no unique FAT12/16 volume");
 }
 std::vector<Entry> directory(unsigned c,std::vector<bool>& visited) const{
  DirectoryReader r;
  if(!c)r.scan(disk.data()+root,rootBytes);
  else{
   check(validCluster(c),"invalid FAT directory start");
   while(!end(c)){
    check(validCluster(c)&&!visited[c],"invalid or cyclic FAT directory chain");
    visited[c]=true;r.scan(disk.data()+offset(c),clusterBytes);
    if(r.done)break;
    c=next(c);
   }
  }
  return std::move(r.entries);
 }
 std::vector<bool> visited() const{return std::vector<bool>(count+2,false);}
 Bytes prefix(const Entry& e,size_t need) const{
  check(need<=e.size,"truncated ECP file");
  Bytes out;out.reserve(need);auto seen=visited();unsigned c=e.cluster;
  while(out.size()<need){
   check(validCluster(c)&&!seen[c],"invalid or cyclic FAT file chain");
   seen[c]=true;const size_t at=offset(c),n=std::min(clusterBytes,need-out.size());
   out.insert(out.end(),disk.begin()+at,disk.begin()+at+n);c=next(c);
  }
  return out;
 }
};
bool appName(const std::string& n){
 return n.size()>4&&n.compare(n.size()-4,4,".app")==0;
}
bool e32App(const Volume& v,const Entry& e){
 if(e.size<20)return false;
 const auto b=v.prefix(e,20);
 return (little(b.data(),4)==0x1000007a||little(b.data(),4)==0x10000079)&&std::memcmp(b.data()+16,"EPOC",4)==0;
}
struct Game {Entry nc,key;std::string folder;};
}

Block decrypt(const Bytes& b,const Bytes& encrypted){
 check(encrypted.size()==16,"nc.dat must be exactly 16 bytes");
 check(b.size()>=tableEnd,"truncated Standard_Beta tables");
 check(be(b.data())==0x11223344&&be(b.data()+4)==2,"unsupported white-box container");
 const auto length=be(b.data()+0xc);
 check(length==12&&std::memcmp(b.data()+0x10,"WBAESDecrypt",12)==0,"unsupported white-box algorithm");
 const std::string header(reinterpret_cast<const char*>(b.data()),0x100);
 check(header.find("Standard_Beta")!=std::string::npos,"unsupported white-box family");
 check(sum(b,intermediate,intermediateSum)==be(b.data()+intermediateSum)&&
       sum(b,finalTable,finalSum)==be(b.data()+finalSum),"white-box table checksum mismatch");
 constexpr unsigned perm[]={0,13,10,7,4,1,14,11,8,5,2,15,12,9,6,3};
 Block s{};std::copy(encrypted.begin(),encrypted.end(),s.begin());
 for(int round=8;round>=0;--round){
  Block next{};
  for(unsigned col=0;col<4;col++){
   uint32_t w=0;
   for(unsigned j=0;j<4;j++){
    const unsigned p=4*col+j;
    w^=be(b.data()+intermediate+4*((unsigned(round)*16+p)*256+s[perm[p]]));
   }
   for(unsigned j=0;j<4;j++)next[4*col+j]=uint8_t(w>>(24-8*j));
  }
  s=next;
 }
 Block plain{};
 for(unsigned p=0;p<16;p++)plain[p]=uint8_t(be(b.data()+finalTable+4*(p*256+s[perm[p]])));
 return plain;
}
Token recoverToken(const Block& p){
 const uint8_t delta=uint8_t(p[8]-p[0]);
 for(unsigned i=1;i<8;i++)check(uint8_t(p[i+8]-p[i])==delta,"inconsistent affine halves");
 constexpr std::array<uint8_t,4> prefix={0,4,0,0x0b};
 std::optional<Token> result;
 for(bool xor2:{false,true}){
  const uint8_t b=uint8_t(p[0]-position(0,xor2));
  for(unsigned a=1;a<256;a+=2){
   unsigned inverse=1;while((a*inverse&255)!=1)inverse+=2;
   Token t{};bool exact=true;
   for(unsigned i=0;i<8;i++){
    const unsigned offset=position(i,xor2);
    t[i]=uint8_t(inverse*uint8_t(p[i]-b-offset));
    const uint8_t first=uint8_t(a*t[i]+b+offset);
    exact&=first==p[i]&&uint8_t(first+delta)==p[i+8];
   }
   if(exact&&std::equal(prefix.begin(),prefix.end(),t.begin())){
    check(!result,"ambiguous affine recovery");result=t;
   }
  }
 }
 check(bool(result),"unsupported affine token");return *result;
}
uint8_t manufacturer(const Bytes& flash,size_t tableOffset,const Token& token,const Digest& digest){
 mmc::ProductName product{};std::copy(token.begin()+2,token.end(),product.begin());
 return mmc::manufacturer(flash,tableOffset,product,digest);
}
Recovery recover(const Bytes& image){
 Recovery out;
 try{
  Volume v(image);auto visited=v.visited();
  struct Pending {unsigned cluster;std::string folder;};
  std::vector<Pending> pending={{0,"/"}};
  std::optional<Game> game;std::optional<Entry> nokia;bool duplicateNokia=false,partial=false;
  auto rootFiles=v.directory(0,visited);
  for(const auto& e:rootFiles)if(!e.directory&&e.name=="nokia.dat"){
   out.hasNokiaDat=true;
   if(nokia)duplicateNokia=true;else nokia=e;
  }
  if(nokia&&!duplicateNokia&&nokia->size==20){
   try{
    const auto bytes=v.prefix(*nokia,20);Digest digest{};
    std::copy(bytes.begin(),bytes.end(),digest.begin());out.nokiaDat=digest;
   }catch(const std::runtime_error&){/* unreadable digest is not trusted */}
  }
  while(!pending.empty()){
   auto current=std::move(pending.back());pending.pop_back();
   auto files=current.cluster==0?std::move(rootFiles):v.directory(current.cluster,visited);
   const Entry* nc=nullptr,*key=nullptr,*cis=nullptr,*cwp=nullptr;
   bool duplicate=false;unsigned apps=0;
   for(const auto& e:files){
    if(e.directory){
     check(e.cluster!=0,"invalid FAT directory");
     // Report abbreviated paths for unusually deep trees.
     auto path=current.folder.size()<512?current.folder+e.name+"/":std::string(".../");
     check(pending.size()<65536,"too many FAT directories");
     pending.push_back({e.cluster,std::move(path)});continue;
    }
    const Entry** target=e.name=="nc.dat"?&nc:e.name=="cwivenc.dat"?&key:e.name=="cis.dat"?&cis:e.name=="cwp.dat"?&cwp:nullptr;
    if(target){if(*target)duplicate=true;*target=&e;}
   }
   if(!(nc||key||cis||cwp))continue;
   if(!(nc&&key&&cis&&cwp)){partial=true;continue;}
   for(const auto& e:files)if(!e.directory&&appName(e.name)&&e32App(v,e))++apps;
   check(!duplicate&&apps==1,"ECP directory must have unique markers and one E32 APP");
   check(!game,"multiple ECP directories on one card");
   game=Game{*nc,*key,std::move(current.folder)};
  }
  if(!game){
   out.result=partial?Result::Unsupported:Result::NotFound;
   out.detail=partial?"incomplete ECP file set":"no ECP file set";return out;
  }
  check(game->nc.size==16,"nc.dat must be exactly 16 bytes");
  out.token=recoverToken(decrypt(v.prefix(game->key,tableEnd),v.prefix(game->nc,16)));
  out.result=Result::Recovered;out.detail=game->folder;
 }catch(const std::runtime_error& e){out.result=Result::Unsupported;out.detail=e.what();}
 return out;
}
}
