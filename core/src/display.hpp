#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace iterum {
constexpr unsigned ScreenWidth=176, ScreenHeight=208;
using Framebuffer=std::array<uint16_t,ScreenWidth*ScreenHeight>;
struct LCDPanel {
 bool qd;
 Framebuffer pixels{};
 unsigned command=0, parameter=0, readIndex=0;
 unsigned x0=0,x1=ScreenWidth-1,y0=0,y1=ScreenHeight-1,x=0,y=0;
 // The QD's panel [read on a QD: identity 29h]; its commands are those that
 // became MIPI's display command set.
 static constexpr uint32_t identity=0x290000,Booster=0x80000000,Idle=0x80000,Partial=0x40000,Awake=0x20000,Normal=0x10000,Inverted=0x2000,Shown=0x400;
 uint32_t state=Normal;
 unsigned directions=0,pixelFormat=5;
 std::array<uint8_t,8> arguments{};
 void argument(uint8_t);uint32_t newState();void advance();size_t place() const;
 uint64_t pixelsWritten=0;
 // Frames drawn by the phone: a new one begins when a pixel is written that the
 // current one has written already. For display only; not part of the state.
 uint64_t frames=0;
 std::array<uint64_t,ScreenWidth*ScreenHeight> drawnIn{};
 explicit LCDPanel(bool isQD):qd(isQD){}
 void transfer(uint32_t config,uint32_t word);
 uint32_t readData();
 uint64_t pixelsRead=0;
};
struct DisplaySettings {
 std::string mode="lcd";
 unsigned zoom=3,grid=60,tone=40;
};
struct PresentedFrame {
 unsigned width,height;
 std::vector<uint32_t> argb;
};
PresentedFrame present(const Framebuffer&,const DisplaySettings&);
void savePPM(const PresentedFrame&,const std::string&);
}
