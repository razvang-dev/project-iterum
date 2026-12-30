#include "mmc_identity.hpp"
#include "integrity.hpp"
#include <algorithm>
#include <iomanip>
#include <sstream>

namespace iterum::mmc {
namespace {
uint32_t be(const uint8_t* p){
 return uint32_t(p[0])<<24|uint32_t(p[1])<<16|uint32_t(p[2])<<8|p[3];
}
void check(bool valid,const char* message){if(!valid)throw std::runtime_error(message);}
}
// SHA-1 for the protocol's single 16-byte message. No external dependency.
Digest identityHash(const Block& message){
 constexpr auto rotate=[](uint32_t x,unsigned s){return (x<<s)|(x>>(32-s));};
 constexpr uint32_t initial[]={0x67452301,0xefcdab89,0x98badcfe,0x10325476,0xc3d2e1f0};
 std::array<uint32_t,80> words{};
 for(unsigned i=0;i<4;i++)words[i]=be(message.data()+4*i);
 words[4]=0x80000000;words[15]=128; // 16-byte message, padding and bit length.
 for(unsigned i=16;i<words.size();i++)words[i]=rotate(words[i-3]^words[i-8]^words[i-14]^words[i-16],1);
 uint32_t a=initial[0],b=initial[1],c=initial[2],d=initial[3],e=initial[4];
 for(unsigned i=0;i<80;i++){
  const unsigned round=i/20;
  const uint32_t f=round==0?((b&c)|((~b)&d)):round==2?((b&c)|(b&d)|(c&d)):(b^c^d);
  constexpr uint32_t constants[]={0x5a827999,0x6ed9eba1,0x8f1bbcdc,0xca62c1d6};
  const uint32_t next=rotate(a,5)+f+e+constants[round]+words[i];
  e=d;d=c;c=rotate(b,30);b=a;a=next;
 }
 const uint32_t h[]={initial[0]+a,initial[1]+b,initial[2]+c,initial[3]+d,initial[4]+e};
 Digest digest{};
 for(unsigned i=0;i<digest.size();i++)digest[i]=uint8_t(h[i/4]>>(24-8*(i%4)));
 return digest;
}
size_t cardKeyOffset(const std::string& boardName){
 if(boardName=="NEM-4")return 0x313fb0;
 if(boardName=="RH-29"||boardName=="RH-47")return 0x30de98;
 throw std::runtime_error("unqualified card key location");
}
namespace detail {
const uint8_t* qualifiedTable(const Bytes& flash,size_t tableOffset){
 constexpr size_t tableSize=128*12;
 check(tableOffset<=flash.size()&&tableSize<=flash.size()-tableOffset,"firmware card key table unavailable");
 const auto* table=flash.data()+tableOffset;
 for(unsigned i=0;i<128;i++){
  const auto* p=table+12*i;
  check(!p[9]&&!p[10]&&!p[11]&&std::any_of(p+1,p+9,[p](uint8_t b){return b!=p[0];}),
        "unrecognized firmware card key table");
 }
 return table;
}
}
size_t findCardKeyTable(const Bytes& flash,const std::string& boardName){
 constexpr size_t count=128,entry=12,tableSize=count*entry;
 // MD5 of the table in RH-29 v4.10; v3.06 to v5.00 hold it unchanged.
 constexpr Md5 known={0x50,0x7a,0x69,0xb9,0x48,0x2d,0xde,0x0a,0xcd,0x95,0x74,0xf4,0x6c,0x48,0xdf,0x9e};
 const size_t usual=cardKeyOffset(boardName);
 auto matches=[&](size_t at){
  const auto* t=flash.data()+at;
  for(unsigned i=0;i<count;i++){const auto* p=t+entry*i;if(p[9]|p[10]|p[11])return false;}
  return md5(t,tableSize)==known;
 };
 if(flash.size()<tableSize)return usual;
 if(usual<=flash.size()-tableSize&&matches(usual))return usual;
 for(size_t at=0;at<=flash.size()-tableSize;at+=4)if(matches(at))return at;
 return usual;
}
Digest nokiaDat(const Bytes& flash,size_t tableOffset,uint8_t mid,const ProductName& product){
 const auto* table=detail::qualifiedTable(flash,tableOffset);
 Block message{};message[0]=mid;
 std::copy(product.begin(),product.end(),message.begin()+1);
 std::copy_n(table+12*(product[5]&0x7f),9,message.begin()+7);
 return identityHash(message);
}
uint8_t manufacturer(const Bytes& flash,size_t tableOffset,const ProductName& product,const Digest& digest){
 const auto* table=detail::qualifiedTable(flash,tableOffset);
 Block message{};
 std::copy(product.begin(),product.end(),message.begin()+1);
 const auto* key=table+12*(product[5]&0x7f);
 std::copy_n(key,9,message.begin()+7);
 std::optional<uint8_t> found;
 for(unsigned m=0;m<256;m++){
  message[0]=uint8_t(m);
  if(identityHash(message)==digest){check(!found,"ambiguous nokia.dat manufacturer");found=uint8_t(m);}
 }
 check(bool(found),"no manufacturer matches nokia.dat for the supplied product name");
 return *found;
}
ProductName productName(const Cid& cid){
 ProductName product{};std::copy_n(cid.begin()+3,product.size(),product.begin());return product;
}
uint8_t crc7(const uint8_t* p,size_t n){
 unsigned c=0;for(size_t i=0;i<n;i++)for(int b=7;b>=0;b--){unsigned f=((c>>6)^(p[i]>>b))&1;c=((c<<1)&127)^(f?9:0);}return uint8_t(c);
}
bool validCid(const Cid& cid){return cid[15]==uint8_t(crc7(cid.data(),15)<<1|1);}
// The full image is fingerprinted once at insert. 64 bits are stored across
// the synthetic product and serial fields; no real manufacturer is claimed.
Cid syntheticCid(const Bytes& image){
 uint64_t h=14695981039346656037ull;
 for(uint8_t v:image)h=(h^v)*1099511628211ull;
 Cid cid={0,0,0,'I','T',0,0,0,0,0x10,0,0,0,0,0xc9,0};
 for(unsigned i=0;i<4;i++){cid[5+i]=uint8_t(h>>(56-8*i));cid[10+i]=uint8_t(h>>(24-8*i));}
 cid[15]=uint8_t(crc7(cid.data(),15)<<1|1);
 return cid;
}
bool isSyntheticCid(const Cid& cid){
 return cid[0]==0&&cid[1]==0&&cid[2]==0&&cid[3]=='I'&&cid[4]=='T'&&cid[9]==0x10&&cid[14]==0xc9&&validCid(cid);
}
std::optional<Cid> candidateFromFilename(const std::string& basename){
 // Archive-style MMC-ID words are written in reverse 32-bit word order,
 // occasionally omitting leading zeroes. Never treat the label as verified.
 std::string lower=basename;
 for(auto& c:lower)if(c>='A'&&c<='Z')c=char(c-'A'+'a');
 auto start=lower.find("(mmc-id ");
 if(start==std::string::npos||lower.find("(mmc-id ",start+1)!=std::string::npos)return {};
 size_t at=start+8;
 Cid cid{};
 for(unsigned w=0;w<4;w++){
  const size_t end=lower.find(w==3?')':'-',at);
  if(end==std::string::npos||end==at||end-at>8)return {};
  uint32_t v=0;
  for(size_t j=at;j<end;j++){
   const char c=lower[j];unsigned nibble;
   if(c>='0'&&c<='9')nibble=unsigned(c-'0');
   else if(c>='a'&&c<='f')nibble=unsigned(c-'a'+10);
   else return {};
   v=(v<<4)|nibble;
  }
  for(unsigned j=0;j<4;j++)cid[4*(3-w)+j]=uint8_t(v>>(24-8*j));
  at=end+1;
 }
 return cid;
}
Cid recoveredCid(uint8_t mid,const ProductName& product){
 Cid r={mid,0,4,0,0,0,0,0,0,1,0,0,0,1,0xc9,0};
 std::copy(product.begin(),product.end(),r.begin()+3);
 r[15]=uint8_t(crc7(r.data(),15)<<1|1);return r;
}
std::string hexDigest(const Digest& digest){
 std::ostringstream s;
 for(auto v:digest)s<<std::hex<<std::setw(2)<<std::setfill('0')<<unsigned(v);
 return s.str();
}
namespace {
template<size_t N> bool parseHex(const std::string& s,std::array<uint8_t,N>& b){
 if(s.size()!=2*N||s.find_first_not_of("0123456789abcdefABCDEF")!=std::string::npos)return false;
 for(size_t i=0;i<N;i++)b[i]=uint8_t(std::stoul(s.substr(2*i,2),nullptr,16));
 return true;
}
}
std::optional<CachedRecovery> parseRecoveryCache(const std::string& text){
 std::istringstream s(text);std::string magic,hash,cid,extra;CachedRecovery cache{};
 if(!(s>>magic>>hash>>cid)||magic!="ITERUM-DIGEST-CID-v1"||s>>extra)return {};
 if(!parseHex(hash,cache.digest)||!parseHex(cid,cache.cid)||!validCid(cache.cid))return {};
 return cache;
}
std::string recoveryCacheText(const CachedRecovery& cache){
 return "ITERUM-DIGEST-CID-v1\n"+hexDigest(cache.digest)+"\n"+hexCid(cache.cid)+"\n";
}
std::string hexCid(const Cid& cid,bool spaced){
 std::ostringstream s;
 for(unsigned i=0;i<cid.size();i++){if(spaced&&i)s<<' ';s<<std::hex<<std::setw(2)<<std::setfill('0')<<unsigned(cid[i]);}
 return s.str();
}
}
