#pragma once
#include "firmware.hpp"
#include <deque>
#include <functional>
namespace iterum {
// IT CELL as the phone's radio DSP would report it: one simulated GSM cell on
// one carrier. No radio, no host network. It broadcasts, assigns a signalling
// channel, accepts a location update and reports a received level. No calls,
// messages or packet data.
struct TestCell {
 using Send=std::function<bool(uint8_t id,const Bytes& payload)>;
 static constexpr uint64_t frameTicks=480000; // 3/650 s at 104 MHz, exact
 static constexpr uint32_t hyperframe=2715648;
 static constexpr uint8_t colour=0x13;        // BSIC: network 2, base station 3
 static constexpr int8_t level=-60;           // dBm
 bool powered=false,announced=false,searching=false,camped=false,dedicated=false;
 bool burst=false,assign=false,registered=false,releasing=false;
 uint16_t wanted=0;
 uint16_t carrier=0; // ARFCN: 0 in GSM 900, 128 in GSM 850
 uint8_t band() const {return carrier==128?8:1;} // as in the scan requests
 uint32_t downlinkKHz() const {return carrier==128?869200:935000;}
 static constexpr uint64_t scanFrames=220; // nominal, about one second
 uint64_t scanDone=0;uint8_t scanBands=0;
 uint64_t origin=0,frame=0,sent=0,dropped=0,registrations=0;
 uint8_t reference=0,sendState=0,receiveState=0;
 uint32_t burstFrame=0;
 std::deque<Bytes> downlink;
 void powerOn(uint64_t now){const auto c=carrier;*this=TestCell();carrier=c;powered=true;origin=now;}
 bool active() const {return powered&&(searching||camped||burst||scanDone);}
 uint64_t due() const {return origin+(frame+1)*frameTicks;}
 void command(uint8_t id,const uint8_t* p,size_t n,uint64_t now,const Send&);
 void run(uint64_t now,const Send&);
 // The same cell on the air, for the cellular DSP's own program (radio_path):
 // the 23 octets of the block that starts in this frame and timeslot (asked
 // once for each), an access burst, which burst of an uplink block a frame
 // carries (-1: none is listened for), and that block once whole.
 static std::array<uint8_t,4> synchronization(uint32_t frame);
 bool airBlock(uint32_t frame,unsigned timeslot,Bytes& block);
 void airAccess(uint32_t frame,uint8_t value);
 int airUplinkBurst(uint32_t frame,unsigned timeslot) const {
  return timeslot==1&&frame%51>=15&&frame%51<19?int(frame%51)-15:-1;}
 void airUplink(const uint8_t* block){uplink(block);}
private:
 Bytes assignment();
 void frameEnds(uint32_t number,const Send&);
 void block(uint8_t kind,uint32_t number,const Bytes& air,const Send&);
 void uplink(const uint8_t* frame);
 void layer3(const uint8_t* message,size_t n);
 void acknowledged(uint8_t upTo);
 void queue(uint8_t address,uint8_t control,const Bytes& information={});
 void inform(const Bytes& message);
};
}
