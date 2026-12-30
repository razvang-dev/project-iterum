#include "firmware.hpp"
#include <fstream>
#include <iostream>
#include <algorithm>
namespace iterum {
static constexpr uint32_t MiB=1024*1024;
Board board(const std::string& id) {
 if(id=="nem4") return {"NEM-4",{{0,8*MiB,1,0x257e},{0x02000000,8*MiB,1,0x257e},{0x04000000,8*MiB,1,0x257e}},true,false};
 if(id=="rh29") return {"RH-29",{{0,16*MiB,0xec,0x22f8},{0x02000000,8*MiB,0xec,0x22fa}},false,true};
 // The QD for the Americas: the same board with other radio bands.
 if(id=="rh47") return {"RH-47",{{0,16*MiB,0xec,0x22f8},{0x02000000,8*MiB,0xec,0x22fa}},false,true,true};
 throw std::runtime_error("unknown board");
}
Bytes loadFile(const std::string& name) {
 std::ifstream in(name,std::ios::binary); if(!in) throw std::runtime_error("cannot open "+name);
 return Bytes(std::istreambuf_iterator<char>(in),{});
}
static uint32_t big(const uint8_t* p,unsigned n){uint32_t x=0;while(n--)x=(x<<8)|*p++;return x;}
static unsigned sum(const uint8_t* p,size_t n){unsigned s=0;while(n--)s+=*p++;return s&255;}
Image::Image(Board b):model(std::move(b)){for(auto r:model.flash)banks.emplace_back(r.size,0xff);}
uint8_t Image::read(uint32_t a) const {for(size_t i=0;i<banks.size();i++){auto r=model.flash[i];if(a>=r.base&&a-r.base<r.size)return banks[i][a-r.base];}throw std::runtime_error("unmapped flash");}
void Image::load(const std::string& file,bool ppm,bool tolerant) {
 auto f=loadFile(file); auto need=[&](size_t p,size_t n){if(p>f.size()||n>f.size()-p)throw std::runtime_error("truncated "+file);};
 need(0,9); if(f[0]!=0xa2)throw std::runtime_error("not an A2 image");
 const size_t start=5ull+big(&f[1],4);need(0,start);size_t p=9;unsigned tags=big(&f[5],4);
 while(tags--){if(p+2>start)throw std::runtime_error("bad header");size_t n=f[p+1];p+=2;if(p+n>start)throw std::runtime_error("bad TLV");p+=n;}
 if(p!=start)throw std::runtime_error("header size mismatch");
 // Transactional import: validation failure cannot change caller's image.
 auto next=banks;Bytes bt;size_t btExpected=0;unsigned count=0,bad=0,outside=0;uint64_t total=0;
 auto fault=[&](const char* why){if(!tolerant)throw std::runtime_error(why);++bad;};
 for(p=start;p<f.size();){
  const auto kind=f[p];
  if(kind==0x14){
   need(p,10);uint32_t addr=big(&f[p+1],4),n=big(&f[p+6],3);need(p+10,n);
   if(!n||sum(&f[p+1],9)!=255||((sum(&f[p+10],n)+f[p+5])&255))fault("flash checksum error");
   if(!n)throw std::runtime_error("empty flash record");
   bool found=false;for(size_t i=0;i<next.size();i++){auto r=model.flash[i];if(addr>=r.base&&uint64_t(addr-r.base)+n<=r.size){std::copy_n(f.begin()+p+10,n,next[i].begin()+addr-r.base);found=true;break;}}
   if(found){++count;total+=n;}else if(tolerant)++outside;else throw std::runtime_error("block outside selected board flash");
   p+=10+n;
  }else if(kind==0x25||kind==0x21){
   if((ppm&&!tolerant)||btExpected)throw std::runtime_error("unexpected Bluetooth header");
   if(kind==0x25){need(p,15);btExpected=big(&f[p+6],4);p+=15;}
   else{need(p,6);if(sum(&f[p+1],5)!=255)fault("bad Bluetooth header checksum");btExpected=big(&f[p+1],4);p+=6;}
  }else if(kind==0x20){
   need(p,6);size_t n=big(&f[p+1],4);need(p+6,n);
   if(sum(&f[p+1],5)!=255)fault("bad Bluetooth chunk");
   if(!btExpected||bt.size()>btExpected||n>btExpected-bt.size())throw std::runtime_error("bad Bluetooth chunk");
   bt.insert(bt.end(),f.begin()+p+6,f.begin()+p+6+n);p+=6+n;
  }else throw std::runtime_error("unsupported record kind "+std::to_string(kind));
 }
 if(bt.size()!=btExpected){fault("incomplete firmware");bt.clear();}
 if(!count)throw std::runtime_error("no flash data for this board in "+file);
 damaged+=bad;skipped+=outside;
 banks.swap(next);if(!bt.empty())bluetooth.swap(bt);blocks+=count;bytes+=total;
 std::cout<<(ppm?"PPM":"MCU")<<": "<<count<<(bad?" flash records (":" verified flash records")<<(bad?std::to_string(bad)+" records with bad checksums)":"")<<", "<<total<<" payload bytes"<<(outside?", "+std::to_string(outside)+" records outside this board's flash":"")<<"\n";
}
void Image::dump(const std::string& file)const {std::ofstream out(file,std::ios::binary);for(auto& b:banks)out.write(reinterpret_cast<const char*>(b.data()),b.size());if(!out)throw std::runtime_error("write failed");}
}
