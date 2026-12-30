#pragma once
#include "firmware.hpp"
#include <array>
#include <deque>
#include <memory>
namespace iterum {
// Functional LRB companion link with an isolated test HCI controller.
// Default functional peer; optional original companion firmware CPU. No radio or host bridge.
struct Bluetooth {
 struct Firmware;
 std::unique_ptr<Firmware> fw;
 Bluetooth(); ~Bluetooth();
 bool enableFirmware(const Bytes&,bool jit);
 bool firmwareEnabled() const {return bool(fw);}
 void reset();
 uint64_t nextEvent() const;
 static constexpr uint16_t message=0x10,header=0x40,resetDone=0x80,irq=0x10;
 uint16_t control=0,status=0,grant=0,reason=0;
 uint64_t inquiryAt=0; // when a search for devices ends; there are none to find
 uint64_t resetAt=0,wakeAt=0,commands=0,unsupported=0,tests=0,dropped=0;
 Bytes input,output;
 std::deque<Bytes> queued;
 size_t position=0;
 bool lengthRead=false;
 // In room that the record had: frozen phones depend on its size. They do not keep
 // these two; Nokia's software sets both and reads neither back.
 uint8_t scan=0;std::array<uint8_t,3> deviceClass{0x04,0x02,0x50};
 Bytes name=Bytes(248); // the module's friendly name, which the phone gives it
 bool due(uint64_t now) const {return now>=nextEvent();}
 void advance(uint64_t tick,uint16_t& pending);
 uint16_t read(unsigned reg,uint64_t tick,uint16_t& pending);
 void write(unsigned reg,uint16_t value,uint64_t tick,uint16_t& pending);
 void submit(size_t length,uint64_t tick,uint16_t& pending);
 void enqueue(Bytes bytes,uint16_t& pending);
 void next(uint16_t& pending);
};
}
