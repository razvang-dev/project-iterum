#include "mmc_identity.hpp"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <mutex>
#include <thread>
#ifdef ITERUM_MMC_OPENSSL
#define OPENSSL_SUPPRESS_DEPRECATED
#include <openssl/sha.h>
#endif

#if defined(__aarch64__)&&(defined(__linux__)||defined(__ANDROID__))&&!defined(ITERUM_MMC_OPENSSL)
#define ITERUM_MMC_ARMV8
#include <arm_neon.h>
#include <sys/auxv.h>
#endif

namespace iterum::mmc {
namespace detail {const uint8_t* qualifiedTable(const Bytes&,size_t);}
namespace {
constexpr uint64_t suffixSpace=uint64_t(1)<<32,chunk=1<<16;
#if defined(ITERUM_MMC_OPENSSL)||defined(__aarch64__)
[[maybe_unused]] uint32_t be32(const uint8_t* p){return uint32_t(p[0])<<24|uint32_t(p[1])<<16|uint32_t(p[2])<<8|p[3];}
#endif
#ifdef ITERUM_MMC_ARMV8
bool armSha1(){return getauxval(AT_HWCAP)&(1ul<<5);} // HWCAP_SHA1
// The digest of the 16-byte block w (big endian words), with the SHA-1
// instructions of ARMv8. The end of the message never changes.
__attribute__((target("aes,sha2"))) inline void armHash(const uint32_t* w,uint32_t* out){
 constexpr uint32_t initial[]={0x67452301,0xefcdab89,0x98badcfe,0x10325476};
 const uint32x4_t first=vld1q_u32(initial);
 uint32x4_t state=first,m[4]={vld1q_u32(w),vsetq_lane_u32(0x80000000u,vdupq_n_u32(0),0),vdupq_n_u32(0),vsetq_lane_u32(128,vdupq_n_u32(0),3)};
 uint32_t e=0xc3d2e1f0;
 constexpr uint32_t constants[]={0x5a827999,0x6ed9eba1,0x8f1bbcdc,0xca62c1d6};
 for(unsigned i=0;i<20;i++){
  if(i>=4)m[i&3]=vsha1su1q_u32(vsha1su0q_u32(m[i&3],m[(i+1)&3],m[(i+2)&3]),m[(i+3)&3]);
  const uint32x4_t sum=vaddq_u32(m[i&3],vdupq_n_u32(constants[i/5]));const uint32_t next=vsha1h_u32(vgetq_lane_u32(state,0));
  state=i<5?vsha1cq_u32(state,e,sum):i>=10&&i<15?vsha1mq_u32(state,e,sum):vsha1pq_u32(state,e,sum);e=next;
 }
 vst1q_u32(out,vaddq_u32(state,first));out[4]=e+0xc3d2e1f0;
}
#endif
}
std::string recoveryEngine(){
#ifdef ITERUM_MMC_ARMV8
 if(armSha1())return "ARMv8 SHA-1 instructions";
#endif
#ifdef ITERUM_MMC_OPENSSL
 return "OpenSSL SHA-1 accelerator";
#else
 return "portable SHA-1";
#endif
}
std::optional<RecoveredProduct> recoverProduct(const Bytes& flash,size_t tableOffset,const Digest& digest,const RecoveryOptions& options){
 if(options.manufacturers.empty()||options.suffixLimit==0||options.suffixLimit>suffixSpace||options.workers>64)
  throw std::runtime_error("invalid MMC digest recovery options");
 auto mids=options.manufacturers;std::sort(mids.begin(),mids.end());
 if(std::adjacent_find(mids.begin(),mids.end())!=mids.end())throw std::runtime_error("duplicate MMC manufacturer");
 const auto* table=detail::qualifiedTable(flash,tableOffset);
 const unsigned workers=options.workers?options.workers:std::max(1u,std::min(16u,std::thread::hardware_concurrency()));
 const uint64_t total=options.suffixLimit*mids.size();
 std::atomic<uint64_t> next{0},tested{0};
 std::atomic<bool> stop{false};
 std::atomic<unsigned> active{workers};
 std::mutex progressLock;
 std::condition_variable finished;
 std::vector<std::thread> threads;
 std::optional<RecoveredProduct> hit;
 const auto start=std::chrono::steady_clock::now();
 auto elapsed=[&](){return std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();};
#if defined(ITERUM_MMC_OPENSSL)||defined(ITERUM_MMC_ARMV8)
 std::array<uint32_t,5> wanted{};
 for(unsigned i=0;i<wanted.size();++i)wanted[i]=be32(digest.data()+4*i);
#endif
#ifdef ITERUM_MMC_ARMV8
 const bool quick=armSha1();
#endif
 auto worker=[&](){
#ifdef ITERUM_MMC_OPENSSL
  std::array<uint8_t,64> block{};block[2]=0x0b;block[16]=0x80;block[63]=128;
  SHA_CTX ctx{};SHA1_Init(&ctx);
#else
  Block block{};block[2]=0x0b;
#endif
  while(!stop.load(std::memory_order_relaxed)){
   const auto begin=next.fetch_add(chunk);
   if(begin>=options.suffixLimit)break;
   const auto end=std::min(begin+chunk,options.suffixLimit);
   uint64_t count=0;
   for(uint64_t a=begin;a<end&&!stop.load(std::memory_order_relaxed);a++){
    const auto x=uint32_t(a);
    block[3]=uint8_t(x>>24);block[4]=uint8_t(x>>16);block[5]=uint8_t(x>>8);block[6]=uint8_t(x);
    std::memcpy(block.data()+7,table+12*(x&127),9);
    for(auto mid:mids){
     block[0]=mid;++count;
#ifdef ITERUM_MMC_OPENSSL
     ctx.h0=0x67452301;ctx.h1=0xefcdab89;ctx.h2=0x98badcfe;ctx.h3=0x10325476;ctx.h4=0xc3d2e1f0;
     SHA1_Transform(&ctx,block.data());
     const bool match=ctx.h0==wanted[0]&&ctx.h1==wanted[1]&&ctx.h2==wanted[2]&&ctx.h3==wanted[3]&&ctx.h4==wanted[4];
#else
#ifdef ITERUM_MMC_ARMV8
     bool match;
     if(quick){const uint32_t words[4]={be32(block.data()),be32(block.data()+4),be32(block.data()+8),be32(block.data()+12)};uint32_t out[5];armHash(words,out);match=out[4]==wanted[4]&&std::equal(out,out+4,wanted.begin());}
     else match=identityHash(block)==digest;
#else
     const bool match=identityHash(block)==digest;
#endif
#endif
     if(match){
      if(!stop.exchange(true)){
       ProductName p{};std::copy_n(block.begin()+1,p.size(),p.begin());
       hit=RecoveredProduct{mid,p,0,0}; // single winning worker, joined before read
      }
      break;
     }
    }
   }
   tested.fetch_add(count,std::memory_order_relaxed);
  }
  // Synchronize notification with the waiter to avoid a lost wakeup.
  {std::lock_guard<std::mutex> guard(progressLock);--active;}
  finished.notify_one();
 };
 try{
  if(options.progress)options.progress(0,total,0);
  for(unsigned i=0;i<workers;i++)threads.emplace_back(worker);
  if(options.progress){
   std::unique_lock<std::mutex> guard(progressLock);
   while(active.load()){
    if(finished.wait_for(guard,std::chrono::duration<double>(options.interval),[&]{return active.load()==0;}))break;
    guard.unlock();
    options.progress(tested.load(),total,elapsed());
    guard.lock();
   }
  }
 }catch(...){
  stop=true;
  for(auto& t:threads)t.join();
  throw;
 }
 for(auto& t:threads)t.join();
 if(options.progress)options.progress(tested.load(),total,elapsed());
 if(hit){
  // Independently validate accelerated output and all digest-relevant bytes.
  if(manufacturer(flash,tableOffset,hit->product,digest)!=hit->manufacturer)
   throw std::runtime_error("MMC digest recovery failed independent verification");
  hit->tested=tested.load();hit->seconds=elapsed();
 }
 return hit;
}
}
