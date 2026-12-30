#pragma once
#include <array>
#include <cstdint>
#include <cstring>
namespace iterum {
// Functional cache lines, distinct from the timing model. A write-back line
// remembers its physical backing address across aliases/translation changes.
// Only directly backed memory is cached; peripheral reads never fill a line.
template<unsigned Sets> struct DataCache {
 struct Line {uint32_t tag=0,pa=0;bool valid=false,dirty=false;std::array<uint8_t,16> bytes{};};
 std::array<std::array<Line,2>,Sets> lines{};
 std::array<uint8_t,Sets> next{};
 Line* find(uint32_t mva){auto& set=lines[(mva>>4)&(Sets-1)];for(auto& l:set)if(l.valid&&l.tag==(mva&~15u))return &l;return nullptr;}
 template<class Backing> static void clean(Line& l,Backing backing){if(l.valid&&l.dirty){if(auto* p=backing(l.pa,true)){std::memcpy(p,l.bytes.data(),16);l.dirty=false;}}}
 template<class Backing> Line* fill(uint32_t mva,uint32_t pa,Backing backing){if(auto* l=find(mva))return l;auto* p=backing(pa&~15u,false);if(!p)return nullptr;unsigned s=(mva>>4)&(Sets-1),w=next[s];auto& l=lines[s][w];clean(l,backing);l={};l.tag=mva&~15u;l.pa=pa&~15u;l.valid=true;std::memcpy(l.bytes.data(),p,16);next[s]^=1;return &l;}
 static uint32_t get(const Line& l,uint32_t mva,unsigned width){uint32_t v=0;for(unsigned i=0;i<width;++i)v|=uint32_t(l.bytes[(mva&15)+i])<<(8*i);return v;}
 static void put(Line& l,uint32_t mva,unsigned width,uint32_t v){for(unsigned i=0;i<width;++i)l.bytes[(mva&15)+i]=uint8_t(v>>(8*i));}
 template<class Backing> void maintain(unsigned op,uint32_t value,bool writeBack,bool invalidate,Backing backing){
  auto apply=[&](Line& l){if(writeBack)clean(l,backing);if(invalidate)l={};};
  if(op==1){if(auto* l=find(value))apply(*l);}
  else if(op==2)apply(lines[(value>>4)&(Sets-1)][value>>31]);
  else if(op==0)for(auto& s:lines)for(auto& l:s)apply(l);
 }
 void reset(){lines={};next={};}
};
}
