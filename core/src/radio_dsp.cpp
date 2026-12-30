#include "radio_dsp.hpp"
#include "dsp_log.h"
#include <iostream>
namespace iterum {
bool RadioDSP::start(const Bytes& memory,const Bytes& flash,Bytes& sdram,TestCell& cell,uint64_t now){
 running=false;stopped=false;
 if(!radio_dsp_start(&core,memory.data(),uint32_t(memory.size()),flash.data(),uint32_t(flash.size()),dspHz))return false;
 cell.powerOn(now);path.start(cell,dspHz);path.trace=traceAir;
 core.sdram=sdram.data();core.sdram_size=uint32_t(sdram.size());
 core.air=&path;core.rx=RadioPath::receive;core.tx=RadioPath::transmit;
 mcuAt=now;fraction=0;running=true;
 std::cerr<<"RADIO DSP: started (its own program) at "<<now<<"\n";
 return true;
}
void RadioDSP::follow(uint64_t now,uint16_t& pending){
 if(!running||now<=mcuAt)return;
 uint64_t n=(now-mcuAt)*dspHz+fraction;fraction=n%mcuHz;mcuAt=now;
 auto why=radio_dsp_run(&core,n/mcuHz);
 if(core.to_mcu&RADIO_DSP_SENT)pending|=sentEvent;
 if(core.to_mcu&RADIO_DSP_TOOK)pending|=takenEvent;
 core.to_mcu=0;
 if(why==DSP_CPU_STOP_BUDGET)return;
 running=false;stopped=true;
 std::cerr<<"RADIO DSP: stopped after "<<core.cpu.cycles<<" cycles: "<<core.cpu.why<<"\n";
 dsp_cpu_log_jumps(&core.cpu);
}
}
