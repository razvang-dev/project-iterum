#pragma once
#include "cpu.hpp"
#include <string>
namespace iterum {
// A running phone written to a file whole, and read back into one that was just
// made from the same firmware and settings: memory, flash, every chip and the
// processor together, so that it goes on as if it had never stopped. For a quick
// start (ITERUM_THAW). The file is for the build that wrote it.
struct Snapshot {
 // What a phone must have in common with the frozen one. settings: whatever else
 // its owner chose for it that cannot change while it runs.
 static std::string kind(const Bus&,const std::string& settings);
 static void freeze(CPU&,const std::string& settings,const std::string& path);
 // Empty when done, else why not; the phone is untouched then. flash: what the
 // phone's own flash file held. It has to be what the frozen phone had, so that
 // an old file can never undo what the phone has kept since. The clock goes on
 // by the time that has passed, unless elapse is false.
 static std::string thaw(CPU&,const std::string& settings,const std::string& path,const std::array<Bytes,3>& flash,bool elapse);
private:
 template<class A> static void parts(A&,CPU&);
 template<class A> static void parts(A&,Bus&);
 template<class A> static void parts(A&,MDI&);
 template<class A> static void parts(A&,Bluetooth&);
 template<class A> static void parts(A&,SIMUART&);
 template<class A> static void parts(A&,AudioDSP&);
 template<class A> static void parts(A&,FBus&);
 template<class A> static void parts(A&,Keypad&);
 template<class A> static void parts(A&,MemoryCard&);
};
}
