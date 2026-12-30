#pragma once
#include <cstdint>
#include <string>
#include <vector>
namespace iterum {
enum class Key:uint8_t{Up,Down,Left,Right,Select,LeftSoft,RightSoft,Send,End,Menu,Clear,Edit,Power,
 N0,N1,N2,N3,N4,N5,N6,N7,N8,N9,Star,Hash,None};
constexpr uint32_t keyBit(Key k){return k==Key::None?0u:1u<<unsigned(k);}
// Switch matrix between port E (rows) and port D plus GPIO 19 (columns).
// Lines: bits 0-4 columns D0-D4, bit 5 the GPIO 19 column, bits 8-13 rows.
struct Keypad {
 bool qd;
 uint32_t held=0;      // keys down, including the power key
 uint32_t lowLines=0;  // matrix lines low at the last evaluation
 struct Event {uint64_t at;Key key;bool down;};
 std::vector<Event> script;size_t scriptAt=0;
 explicit Keypad(bool isQD):qd(isQD){}
 uint32_t settle(uint32_t drivenLow) const; // spread lows through closed switches
 uint16_t rockerLow() const;                // NEM-4 GENIO pins pulled down
 static uint16_t rockerEvents(uint32_t pressed);
 uint64_t next() const {return scriptAt<script.size()?script[scriptAt].at:~0ull;}
 void press(Key,uint64_t at,uint64_t ticks);
 void parse(const std::string& text);
};
Key keyNamed(const std::string&);
}
