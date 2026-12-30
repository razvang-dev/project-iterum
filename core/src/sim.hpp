#pragma once
#include "firmware.hpp"
#include <deque>
#include <map>
namespace iterum {
struct VirtualSIM {
 struct File {uint16_t parent;uint8_t type,structure,recordSize;Bytes bytes;};
 std::map<uint16_t,File> files;
 uint16_t dir=0x3f00,selected=0;
 unsigned record=0;
 Bytes command,data,response;
 unsigned waiting=0;
 uint64_t transactions=0,unsupported=0;
 VirtualSIM();
 Bytes reset();
 Bytes exchange(uint8_t byte);
 Bytes directoryResponse(uint16_t id) const;
 Bytes fileResponse(uint16_t id) const;
 void traceApdu(uint8_t ins,uint8_t p1,uint8_t p2,const Bytes& reply) const; // ITERUM_TRACE_SIM
 Bytes hostData();
 Bytes cardData();
};
struct SIMUART {
 static constexpr uint64_t charTicks=142848;
 static constexpr uint16_t txMore=4,txDone=8,rxReady=16,irq=4;
 VirtualSIM card;
 bool powered=false;
 uint16_t status=0;
 std::array<uint16_t,16> regs{};
 std::deque<uint8_t> tx,rx,out;
 unsigned want=0,got=0;
 uint64_t nextAt=0,powerUps=0,txBytes=0,rxBytes=0,overflows=0;
 void power(uint32_t value,uint64_t now,uint16_t& pending);
 void advance(uint64_t now,uint16_t& pending);
 uint16_t read(unsigned reg,uint64_t now,uint16_t& pending);
 void write(unsigned reg,uint16_t v,uint64_t now,uint16_t& pending);
 void checkRX(uint16_t& pending);
 void schedule(uint64_t now);
 void updateIRQ(uint16_t& pending) const;
};
}
