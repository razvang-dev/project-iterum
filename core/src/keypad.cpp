#include "keypad.hpp"
#include <algorithm>
#include <sstream>
#include <stdexcept>
namespace iterum {
namespace {
using K=Key;
constexpr K o=K::None;
constexpr K classic[6][6]={
 {K::LeftSoft,K::Menu,o,o,o,o},{K::Clear,o,o,o,o,o},
 {o,o,K::RightSoft,K::Star,K::Hash,K::Edit},{o,o,K::N1,K::N2,K::N3,K::N0},
 {o,o,K::N4,K::N5,K::N6,K::Send},{o,o,K::N7,K::N8,K::N9,K::End}};
constexpr K quick[6][6]={
 {K::Up,K::Left,K::RightSoft,K::Clear,K::Menu,o},{K::Down,K::Right,K::End,K::Edit,K::Select,o},
 {K::LeftSoft,o,K::N1,K::N6,K::N8,o},{K::Send,o,K::N5,K::N7,K::Hash,o},
 {o,o,K::N9,K::N0,K::N3,o},{o,o,K::Star,K::N2,K::N4,o}};
struct Rocker {Key key;uint16_t pin,event;};
constexpr Rocker rocker[]={{K::Up,1u<<1,0x20},{K::Right,1u<<2,0x80},{K::Down,1u<<10,2},{K::Select,1u<<11,4},{K::Left,1u<<13,8}};
constexpr const char* names[]={"up","down","left","right","select","lsk","rsk","send","end","menu","clear","edit","power",
 "0","1","2","3","4","5","6","7","8","9","star","hash"};
}
uint32_t Keypad::settle(uint32_t low) const{
 const auto& map=qd?quick:classic;
 for(uint32_t before=~0u;before!=low;){
  before=low;
  for(unsigned r=0;r<6;r++)for(unsigned c=0;c<6;c++)if(held&keyBit(map[r][c])){
   uint32_t pair=1u<<(8+r)|1u<<c;if(low&pair)low|=pair;
  }
 }
 return low;
}
uint16_t Keypad::rockerLow() const{uint16_t v=0;if(!qd)for(auto& r:rocker)if(held&keyBit(r.key))v|=r.pin;return v;}
uint16_t Keypad::rockerEvents(uint32_t pressed){uint16_t v=0;for(auto& r:rocker)if(pressed&keyBit(r.key))v|=r.event;return v;}
void Keypad::press(Key k,uint64_t at,uint64_t ticks){
 script.push_back({at,k,true});script.push_back({at+ticks,k,false});
 std::stable_sort(script.begin()+scriptAt,script.end(),[](auto& a,auto& b){return a.at<b.at;});
}
Key keyNamed(const std::string& s){
 for(unsigned i=0;i<unsigned(Key::None);i++)if(s==names[i])return Key(i);
 throw std::invalid_argument("unknown key "+s);
}
// "tick:key[:ticks held]", separated by commas; default hold 150 ms nominal.
void Keypad::parse(const std::string& text){
 std::istringstream all(text);std::string item;
 while(std::getline(all,item,',')){
  auto a=item.find(':');if(a==std::string::npos)throw std::invalid_argument("key script: tick:key[:ticks]");
  auto b=item.find(':',a+1);
  press(keyNamed(item.substr(a+1,b==std::string::npos?b:b-a-1)),std::stoull(item.substr(0,a)),b==std::string::npos?15600000ull:std::stoull(item.substr(b+1)));
 }
}
}
