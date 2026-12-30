#include "firmware.hpp"
#include "transform_data.hpp"
namespace iterum {
// Which phone an MCU file is for, from where it wants to be written: only the
// N-Gage has a third flash chip, only the QD has flash between 8 and 16 MiB.
// (The word at 0x17c does not tell: 0x11c4 in every MCU file, 0xbc4 in PPMs.)
std::string boardOf(const std::string& file) {
 const auto f=loadFile(file);
 auto big=[&](size_t p,unsigned n){uint32_t x=0;while(n--)x=(x<<8)|f[p++];return x;};
 if(f.size()<9||f[0]!=0xa2)return "";
 for(size_t p=5ull+big(1,4);p+15<=f.size();){
  switch(f[p]){
   case 0x14:{
    const uint32_t a=big(p+1,4);
    if(a>=0x04000000&&a<0x04800000)return "nem4";
    if(a>=0x00800000&&a<0x01000000)return "rh29";
    p+=10ull+big(p+6,3);break;
   }
   case 0x25:p+=15;break;
   case 0x21:p+=6;break;
   case 0x20:p+=6ull+big(p+1,4);break;
   default:return "";
  }
 }
 return "";
}
void decode(Image& i) {
 auto& b=i.banks.at(0);
 // Header: coded range, then a word that differs by board and two that differ
 // in every image. The coding itself is the same in all of them, so the range
 // is checked for shape and the result by the ROM's MD5 table (integrity.cpp).
 const uint32_t begin=little(b.data()+0x174,4),end=little(b.data()+0x178,4);
 if(begin!=0xa000||(end&0xfff)||end<=begin||end>0x400000)throw std::runtime_error("unrecognized firmware header (coded area)");
 // Evaluate the measured mapping over all input values once. Address polynomial
 // is independently applied in decoded-word coordinates.
 std::array<uint16_t,65536> lut{};
 for(unsigned x=1;x<lut.size();++x){unsigned low=x&(~x+1u),bit=0;while((1u<<bit)!=low)++bit;lut[x]=lut[x^low]^word_columns[bit];}
 for(uint32_t a=begin;a<end;a+=2){
  uint16_t w=lut[little(b.data()+a,2)];uint32_t h=a/2;
  for(auto t:address_terms)if((h&t.mask)==t.mask)w^=t.contribution;
  b[a]=uint8_t(w);b[a+1]=uint8_t(w>>8);
 }
}
}
