// The optional debug log of the app: lines of the core and of the app itself in
// one file, each with the time of day. Two files of a limited size take turns.
#pragma once
#include <jni.h>
#include <ctime>
#include <cstdio>
#include <mutex>
#include <string>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
struct DebugLog {
 std::mutex m;std::string path;int fd=-1;long long size=0,limit=0;
 void begin(){
  fd=::open(path.c_str(),O_WRONLY|O_CREAT|O_APPEND|O_CLOEXEC,0600);struct stat s{};size=fd>=0&&!fstat(fd,&s)?s.st_size:0;
 }
 void set(const char* p,long long most){
  std::lock_guard<std::mutex> l(m);if(fd>=0)::close(fd);fd=-1;path=p?p:"";limit=most;if(p)begin();
 }
 bool on(){std::lock_guard<std::mutex> l(m);return fd>=0;}
 void line(const std::string& said){
  std::lock_guard<std::mutex> l(m);if(fd<0||said.empty())return;
  const time_t t=time(nullptr);tm d{};localtime_r(&t,&d);char at[32];strftime(at,sizeof at,"%Y-%m-%d %H:%M:%S ",&d);
  // "MMC CMD0 ..." and "GUEST: ..." become "[MMC] CMD0 ..." and "[GUEST] ...".
  size_t k=0;while(k<said.size()&&said[k]>='A'&&said[k]<='Z')k++;
  const bool known=k>1&&k<said.size()&&(said[k]==' '||said[k]==':');std::string text=said;
  if(known){text=said.substr(k+(said[k]==':'));if(!text.empty()&&text[0]==' ')text.erase(0,1);}
  const std::string all=at+("["+(known?said.substr(0,k):std::string("CORE"))+"] ")+text+"\n";
  if(size+(long long)all.size()>limit){::close(fd);::rename(path.c_str(),(path+".old").c_str());begin();if(fd<0)return;}
  const char* p=all.data();size_t n=all.size();
  while(n){const auto k=::write(fd,p,n);if(k<=0)return;p+=k;n-=size_t(k);size+=k;}
 }
};
inline DebugLog& debugLog(){static DebugLog* log=new DebugLog;return *log;}
extern "C" JNIEXPORT void JNICALL Java_org_iterum_ngage_DebugLog_open(JNIEnv* e,jclass,jstring path,jlong limit){
 const char* p=path?e->GetStringUTFChars(path,nullptr):nullptr;debugLog().set(p,limit);if(p)e->ReleaseStringUTFChars(path,p);
}
extern "C" JNIEXPORT void JNICALL Java_org_iterum_ngage_DebugLog_line(JNIEnv* e,jclass,jstring text){
 const char* p=e->GetStringUTFChars(text,nullptr);const std::string s=p;e->ReleaseStringUTFChars(text,p);debugLog().line(s);
}
