// Runs the core inside the Android app, on the thread that calls run(). The
// frontend talks to it over two pipes exactly as it would to a program.
#include <jni.h>
#include <unistd.h>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <streambuf>
#include <string>
#include <vector>
#include "debuglog.hpp"
int iterumMain(int,char**);
extern "C" char** environ;
namespace {
struct FdBuffer : std::streambuf {
 int fd;std::vector<char> in,out;
 FdBuffer(int f):fd(f),in(4096),out(1<<17){setg(in.data(),in.data(),in.data());setp(out.data(),out.data()+out.size());}
 int underflow() override {ssize_t n;do n=::read(fd,in.data(),in.size());while(n<0&&errno==EINTR);if(n<=0)return traits_type::eof();setg(in.data(),in.data(),in.data()+n);return traits_type::to_int_type(*gptr());}
 int sync() override {const char* p=pbase();while(p<pptr()){ssize_t n=::write(fd,p,size_t(pptr()-p));if(n<0&&errno==EINTR)continue;if(n<=0){setp(out.data(),out.data()+out.size());return -1;}p+=n;}setp(out.data(),out.data()+out.size());return 0;}
 int overflow(int c) override {if(sync()<0)return traits_type::eof();if(c!=traits_type::eof()){*pptr()=char(c);pbump(1);}return traits_type::not_eof(c);}
};
// What the core has to say: into the debug log while that is on, else into a file for this run.
struct Messages : std::streambuf {
 std::filebuf file;std::string line;
 explicit Messages(const char* path){file.open(path,std::ios::out|std::ios::trunc);}
 void end(){if(debugLog().on())debugLog().line(line);else{line+='\n';file.sputn(line.data(),std::streamsize(line.size()));file.pubsync();}line.clear();}
 int overflow(int c) override {if(c=='\n')end();else if(c!=traits_type::eof())line+=char(c);return traits_type::not_eof(c);}
 ~Messages() override {if(!line.empty())end();}
};
std::vector<std::string> strings(JNIEnv* e,jobjectArray a){
 std::vector<std::string> v;for(jsize i=0,n=e->GetArrayLength(a);i<n;i++){auto s=jstring(e->GetObjectArrayElement(a,i));const char* c=e->GetStringUTFChars(s,nullptr);v.emplace_back(c);e->ReleaseStringUTFChars(s,c);e->DeleteLocalRef(s);}return v;
}
}
extern "C" JNIEXPORT jint JNICALL Java_org_iterum_ngage_Core_run(JNIEnv* e,jclass,jobjectArray args,jobjectArray settings,jint input,jint output,jstring log){
 auto arg=strings(e,args),set=strings(e,settings);
 // Settings of an earlier run must not reach this one.
 std::vector<std::string> old;for(char** p=environ;p&&*p;p++){std::string s=*p;if(s.rfind("ITERUM_",0)==0)old.push_back(s.substr(0,s.find('=')));}
 for(auto& s:old)unsetenv(s.c_str());
 for(auto& s:set){const auto k=s.find('=');setenv(s.substr(0,k).c_str(),s.c_str()+k+1,1);}
 const char* path=e->GetStringUTFChars(log,nullptr);Messages messages(path);e->ReleaseStringUTFChars(log,path);
 int code=3;{
  FdBuffer in(input),out(output);const std::ios plain(nullptr);
  auto *a=std::cin.rdbuf(&in),*b=std::cout.rdbuf(&out),*c=std::cerr.rdbuf(&messages);
  for(std::ios* s:{static_cast<std::ios*>(&std::cin),static_cast<std::ios*>(&std::cout),static_cast<std::ios*>(&std::cerr)}){s->clear();s->flags(plain.flags());s->fill(' ');s->precision(6);}
  std::vector<char*> v;for(auto& s:arg)v.push_back(s.data());v.push_back(nullptr);
  try{code=iterumMain(int(arg.size()),v.data());}catch(...){code=4;}
  std::cout.flush();std::cin.rdbuf(a);std::cout.rdbuf(b);std::cerr.rdbuf(c);
 }
 ::close(input);::close(output);return code;
}
