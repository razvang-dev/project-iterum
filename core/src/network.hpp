#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <stdexcept>
#include <string>
namespace iterum {
// A network code: three country digits, two or three network digits.
struct NetworkCode {
 std::string mcc="001",mnc="01";
 NetworkCode()=default;
 explicit NetworkCode(const std::string& text){ // "22601", "226-01" or "226 01"
  std::string d;for(char c:text)if(c!='-'&&c!=' ')d.push_back(c);
  if((d.size()!=5&&d.size()!=6)||d.find_first_not_of("0123456789")!=std::string::npos)
   throw std::invalid_argument("network code is three country digits and two or three network digits, such as 226-01");
  mcc=d.substr(0,3);mnc=d.substr(3);
 }
 std::string digits() const {return mcc+mnc;}
 bool operator==(const NetworkCode& o) const {return digits()==o.digits();}
 std::array<uint8_t,3> plmn() const {
  auto d=[](char c){return unsigned(c-'0');};
  unsigned third=mnc.size()==3?d(mnc[2]):15;
  return {uint8_t(d(mcc[1])<<4|d(mcc[0])),uint8_t(third<<4|d(mcc[2])),uint8_t(d(mnc[1])<<4|d(mnc[0]))};
 }
 std::array<uint8_t,5> lai() const {auto p=plmn();return {p[0],p[1],p[2],0,1};}
};
// The SIM/home identity defaults to ITERUM, Project ITERUM's test network
// (001 01). It can be set with identity(), but the supplied firmware is a
// field-test build that accepts a SIM only when MCC = 001 (the reserved test
// MCC) and MNC = 00..09; any other identity makes the phone show "SIM card
// rejected" (verified: 001-00/01/02/09 register; 001-10, 002-01, 226-10 are
// rejected). So real-operator SIMs cannot be made to attach without retail
// firmware. The visited cell can still be set to make the phone roam and show
// another operator's name from its own firmware list. Nothing reaches a real
// network. isTestAccepted() reports whether an identity is within the gate.
struct NetworkProfile {
 NetworkCode home,cell;                 // home is always 001 01; cell is where it camps
 std::string name="ITERUM";
 static NetworkProfile& current(){static NetworkProfile p;return p;}
 void roam(const std::string& code){cell=NetworkCode(code);} // visit another network
 void identity(const std::string& code){home=NetworkCode(code);cell=home;} // set the SIM's home network and camp there
 // Whether the firmware's test-SIM gate accepts this identity: MCC 001, MNC 00..09.
 bool isTestAccepted() const {return home.mcc=="001"&&home.mnc.size()==2&&home.mnc[0]=='0';}
 bool roaming() const {return !(cell==home);}
 std::string label() const {return name+" "+home.mcc+" "+home.mnc+(roaming()?", roaming on "+cell.mcc+" "+cell.mnc:"");}
 std::string imsi() const {return (home.digits()+"0123456789").substr(0,15);}
 // EF_SPN: display condition, then up to 16 characters padded with FF.
 std::array<uint8_t,17> serviceProvider() const {
  std::array<uint8_t,17> r;r.fill(0xff);
  r[0]=0;std::copy(name.begin(),name.end(),r.begin()+1);
  return r;
 }
};
}
