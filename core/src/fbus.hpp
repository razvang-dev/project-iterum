#pragma once
#include "firmware.hpp"
#include <deque>
#include <algorithm>
namespace iterum {
// Optional isolated FBUS UART. No socket or physical-device access.
// The host can feed or drain raw service bytes through live control.
struct FBus {
 bool enabled=false,wake=false;uint8_t rx=0;uint16_t div=0;
 uint64_t txAt=0,rxAt=0,dropped=0;
 std::deque<uint8_t> incoming,outgoing;
 uint64_t duration(unsigned n)const{
  // 1.625 MHz nominal clock; divisor has three fractional bits.
  uint64_t eighths=(div&8191u)*8+(div>>13);
  return std::max<uint64_t>(1,104000000ull*10*n*eighths/(1625000ull*8));
 }
 uint64_t next()const{return enabled?std::min(txAt?txAt:~0ull,rxAt?rxAt:~0ull):~0ull;}
 bool feed(const Bytes& b,uint64_t now,uint16_t& pending){
  if(!enabled||b.size()>4096-incoming.size())return false;
  incoming.insert(incoming.end(),b.begin(),b.end());if(!incoming.empty()&&!rxAt){rxAt=now+duration(1);if(wake)pending|=4;}return true;
 }
 void send(uint16_t v,uint64_t now){
  if(outgoing.size()+2<=65536){outgoing.push_back(uint8_t(v>>8));outgoing.push_back(uint8_t(v));}else dropped+=2;
  txAt=now+duration(2);
 }
 void advance(uint64_t now,uint16_t& pending){
  if(txAt&&now>=txAt){txAt=0;pending|=2;}
  if(rxAt&&now>=rxAt&&!incoming.empty()){rx=incoming.front();incoming.pop_front();pending|=1;rxAt=incoming.empty()?0:now+duration(1);if(rxAt&&wake)pending|=4;}
 }
 void reset(){bool keep=enabled;*this=FBus{};enabled=keep;}
};
}
