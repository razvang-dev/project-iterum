#include "audio.hpp"
namespace iterum {
namespace {
// DevSound (resource 0xE8) message ids, as ENOS issues them.
enum : uint8_t {
 StreamOpen=0x20, StreamStart=0x23, SampleRequest=0x26,
 StreamData=0x27, StreamStop=0x28, StreamClose=0x2A,
};
constexpr uint8_t ResourceDevSound=0xE8, DeviceDsp=0x7C;
// The stream's gain, Q15, for each 3 dB step below full scale.
constexpr uint16_t gainStep[PhoneAudio::volumeLevels]={
 32767,23197,16423,11627,8231,5827,4125,2920,2067,1464};
}

// Volume sub-block: a level 0..9 and a "fine" flag; clear fine means mute.
void PhoneAudio::setVolume(uint8_t level,uint8_t fine){
 attenuation = !fine ? muted
  : level>=volumeLevels-1u ? 0
  : uint8_t(volumeLevels-1u-level);
}

// Builds a two-byte-payload DevSound reply to the stream's owner.
void PhoneAudio::reply(uint8_t transaction,uint8_t id,const SendFrame& send) const {
 Bytes f={0x12,0,DeviceDsp,ResourceDevSound,0,6,ownerObject,dspObject,transaction,id,0,0};
 send(f);
}

void PhoneAudio::requestSamples(const SendFrame& send){
 sampleAsked=true;
 reply(0,SampleRequest,send);
}

void PhoneAudio::devSound(uint64_t now,const Bytes& b,const ReadSample& readSample,const SendFrame& send){
 if(b.size()<10)return;
 const uint8_t id=b[9];
 dspObject=b[6];
 ownerObject=b[7];
 switch(id){
 case StreamOpen:
  if(b.size()>=18)playBuffer=uint32_t(b[14])<<24|uint32_t(b[15])<<16|uint32_t(b[16])<<8|b[17];
  streamOpen=true;
  break;
 case StreamStart:
  if(b.size()>=14)requestLen=uint32_t(b[12]<<8|b[13]);
  if(requestLen>maxStreamLen)requestLen=maxStreamLen;
  streamRunning=streamOpen&&requestLen;
  break;
 case StreamData:
  if(b.size()>=14&&streamRunning){
   int16_t v[maxStreamLen];
   uint32_t len=uint32_t(b[12]<<8|b[13]);
   if(len>maxStreamLen)len=maxStreamLen;
   for(uint32_t k=0;k<len;k++){
    int16_t x=int16_t(readSample(playBuffer+2*k));
    v[k]=attenuation==muted?0:int16_t((int32_t(x)*gainStep[attenuation])>>15);
   }
   run(now);
   synth_stream(&synth,v,int(len),streamHz);
   sampleAsked=false;
   nextCheck=now;
  }
  return; // the data frame is not acknowledged
 case StreamStop:
 case StreamClose:
  streamRunning=sampleAsked=false;
  streamOpen=(id==StreamStop)&&streamOpen;
  break;
 default:
  break;
 }
 reply(b[8],uint8_t(id+1u),send);
 if(id==StreamStart&&streamRunning)requestSamples(send);
}

void PhoneAudio::serviceStream(uint64_t now,const SendFrame& send){
 if(!streamRunning||sampleAsked||now<nextCheck)return;
 run(now);
 uint32_t level=synth_stream_level(&synth);
 if(level<=requestLen)requestSamples(send);
 else nextCheck=now+uint64_t(level-requestLen)*mcuHz/streamHz;
}
}
