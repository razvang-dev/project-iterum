#pragma once
#include <algorithm>
#include <cstdint>
#include <deque>
#include <vector>
namespace iterum {
// Mixes the phone's sound sources into one 48 kHz mono stream whose length
// follows guest time. Each source runs from a clock of its own, so any two
// deliver a sample more or less than each other at a given moment: a short
// lead is kept for each, and only a source that really ends gives silence.
struct AudioMixer {
 static constexpr uint64_t rate=48000,mcuHz=104000000;
 static constexpr size_t lead=480; // 10 ms
 struct Source {std::deque<int16_t> queue;bool playing=false;};
 std::vector<Source> sources;
 std::vector<int16_t> pcm;  // finished samples, for the frontend to take
 uint64_t made=0;
 explicit AudioMixer(size_t n):sources(n){}
 void add(size_t source,const int16_t* v,int n){auto& q=sources[source].queue;q.insert(q.end(),v,v+n);}
 void run(uint64_t tick){
  // Time in whole seconds and the rest, so that no run is long enough to overflow.
  const uint64_t end=tick/mcuHz*rate+tick%mcuHz*rate/mcuHz;
  const uint64_t due=end>made?end-made:0;
  // A source that starts is put behind enough silence for the lead to be left
  // when this run is over, wherever in it the source began.
  for(auto& s:sources)if(!s.playing&&!s.queue.empty()){
   if(s.queue.size()<due+lead)s.queue.insert(s.queue.begin(),size_t(due+lead)-s.queue.size(),0);
   s.playing=true;
  }
  for(;made<end;made++){
   int sum=0;
   for(auto& s:sources){
    if(!s.playing)continue;
    if(s.queue.empty()){s.playing=false;continue;}
    sum+=s.queue.front();s.queue.pop_front();
   }
   pcm.push_back(int16_t(std::clamp(sum,-32768,32767)));
  }
 }
};
}
