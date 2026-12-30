#include "display.hpp"
extern "C" {
#include "display_filters/DisplayFilters.h"
}
#include <algorithm>
#include <fstream>
#include <mutex>
#include <stdexcept>

namespace iterum {
void LCDPanel::advance(){if(x<x1)++x;else{x=x0;y=y<y1?y+1:y0;}}
size_t LCDPanel::place() const{
 if(x>=ScreenWidth||y>=ScreenHeight)return pixels.size();
 // The QD's panel is mounted upside down: with the driver's scan directions,
 // both backwards, the picture is the right way up.
 const unsigned px=qd&&!(directions&0x40)?ScreenWidth-1-x:x,py=qd&&!(directions&0x80)?ScreenHeight-1-y:y;
 return py*ScreenWidth+px;
}
void LCDPanel::transfer(uint32_t config,uint32_t word){
 if(config&0x80000000u){
  for(unsigned i=0;i<2;i++){
   if(const auto at=place();at<pixels.size()){
    unsigned c=(word>>(i*16))&0xffff;
    if(qd&&pixelFormat==5)c=(c>>12&15)<<8|(c>>7&15)<<4|(c>>1&15); // 5:6:5; the firmware sends 4:4:4
    pixels[at]=uint16_t(c&0xfff);++pixelsWritten;
    if(!frames||drawnIn[at]==frames)++frames;
    drawnIn[at]=frames;
   }
   advance();
  }return;
 }
 const unsigned mode=(config>>16)&0xfff;
 if(mode==(qd?0x928u:0x920u)){
  command=word&255;parameter=readIndex=0;
  if(command==(qd?0x2cu:0x5cu)||(qd&&command==0x2e)){x=x0;y=y0;}
  if(qd)state=newState();
  return;
 }
 if(qd){ // bytes, the first lowest: three in two halves of 12 bits, or four
  if(mode!=0x924&&mode!=0x92c)return;
  unsigned n=4;
  if(mode==0x924){n=3;word=(word&0xfff)|((word>>4)&0xfff000);}
  n=std::min(n,(config&0xffff)+1>parameter?(config&0xffff)+1-parameter:0);
  for(unsigned i=0;i<n;i++)argument(uint8_t(word>>(8*i)));
  return;
 }
 if(mode!=0x924)return;
 if((command==0x15||command==0x75)&&parameter++==0){
  unsigned start=word&0xfff,end=word>>20;
  if(command==0x15){
   x0=std::min(ScreenWidth-1,start>2?start-2:0u);
   x1=std::min(ScreenWidth-1,end>2?end-2:0u);
   if(x0>x1)std::swap(x0,x1);
  }else{
   y0=std::min(ScreenHeight-1,start);y1=std::min(ScreenHeight-1,end?end-1:0);
   if(y0>y1)std::swap(y0,y1);
  }
 }
}
// The status word that command 09 reads, after a command.
uint32_t LCDPanel::newState(){
 uint32_t s=state;
 switch(command){
 case 0x01:directions=0;pixelFormat=5;return Normal;
 case 0x10:return s&~(Awake|Booster);
 case 0x11:return s|Awake|Booster;
 case 0x12:return (s&~Normal)|Partial;
 case 0x13:return (s&~Partial)|Normal;
 case 0x20:return s&~Inverted;
 case 0x21:return s|Inverted;
 case 0x28:return s&~Shown;
 case 0x29:return s|Shown;
 case 0x38:return s&~Idle;
 case 0x39:return s|Idle;
 default:return s;
 }
}
void LCDPanel::argument(uint8_t v){
 if(parameter>=arguments.size())return;
 arguments[parameter++]=v;
 if(command==0x36&&parameter==1)directions=v;
 else if(command==0x3a&&parameter==1)pixelFormat=v&7;
 else if((command==0x2a||command==0x2b)&&parameter==4){
  const int last=int(command==0x2a?ScreenWidth:ScreenHeight)-1;
  auto edge=[&](unsigned i){return unsigned(std::clamp<int>(int16_t(arguments[i]<<8|arguments[i+1]),0,last));};
  (command==0x2a?x0:y0)=edge(0);(command==0x2a?x1:y1)=edge(2);
 }
}
// QD panel reads. Command 04 is the identity, 09 the status and 2E the frame
// memory. lcd.ldd (0x504024A0 and 0x50402554 in v4.10) discards one byte after
// 2E, then takes each pixel as two bytes, high first, and picks its four bits
// per channel out of RGB565 positions. Low bits here repeat the stored ones.
uint32_t LCDPanel::readData(){
 const unsigned k=readIndex++;
 switch(command){
 case 0x04:case 0x09:{
  const uint32_t v=command==4?identity<<8:state|(directions&0xfcu)<<23|pixelFormat<<20;
  return k>=1&&k<=4?v>>(32-8*k)&255:0;
 }
 case 0x2e:{
  if(!k)return 0;
  const auto at=place();unsigned p=at<pixels.size()?pixels[at]:0,r=p>>8&15,g=p>>4&15,b=p&15;
  unsigned wide=(r<<1|r>>3)<<11|(g<<2|g>>2)<<5|(b<<1|b>>3);
  if(k&1)return wide>>8;
  ++pixelsRead;advance();
  return wide&255;
 }
 default:throw std::runtime_error("QD LCD read for unqualified command "+std::to_string(command));
 }
}
PresentedFrame present(const Framebuffer& fb,const DisplaySettings& s){
 DisplayFilterMode mode;
 if(!DisplayFilter_Parse(s.mode.c_str(),&mode))throw std::invalid_argument("unknown LCD filter mode");
 if(s.zoom<1||s.zoom>8||s.grid>100||s.tone>100)throw std::invalid_argument("LCD options: zoom 1-8; grid and tone 0-100");
 PresentedFrame out{ScreenWidth*s.zoom,ScreenHeight*s.zoom,{}};
 out.argb.resize(size_t(out.width)*out.height);
 // Upstream C library uses shared static scratch; serialize every call.
 static std::mutex filterLock;
 std::lock_guard<std::mutex> guard(filterLock);
 DisplayFilter_Expand(fb.data(),out.argb.data(),ScreenWidth,ScreenHeight,s.zoom,mode);
 if(DisplayFilter_HasLCD(mode))DisplayFilter_ApplyLCD(out.argb.data(),ScreenWidth,ScreenHeight,s.zoom,s.grid,s.tone);
 return out;
}
void savePPM(const PresentedFrame& f,const std::string& path){
 if(f.argb.size()!=size_t(f.width)*f.height)throw std::invalid_argument("invalid presented frame");
 std::ofstream out(path,std::ios::binary);
 if(!out)throw std::runtime_error("cannot create LCD capture");
 out<<"P6\n"<<f.width<<" "<<f.height<<"\n255\n";
 std::string rgb(f.argb.size()*3,0);char* p=&rgb[0];
 for(auto c:f.argb){*p++=char(c>>16);*p++=char(c>>8);*p++=char(c);}
 out.write(rgb.data(),std::streamsize(rgb.size()));
 if(!out)throw std::runtime_error("LCD capture write failed");
}
}
