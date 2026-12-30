#pragma once
#include <array>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>

namespace iterum {
// A display IMEI is 14 identity digits plus one ISO/IEC 7812 Luhn check digit.
// The input's final digit (if supplied) is replaced with the computed value.
// Allow common visual separators, but do not silently strip other characters.
inline std::string normalizeImei(std::string_view input){
 std::string digits;digits.reserve(15);
 for(char c:input){
  if(c>='0'&&c<='9')digits.push_back(c);
  else if(c!=' '&&c!='-'&&c!='\t')throw std::invalid_argument("IMEI must contain decimal digits (spaces and hyphens allowed)");
  if(digits.size()>15)throw std::invalid_argument("IMEI needs exactly 14 identity digits or 15 digits including the checksum");
 }
 if(digits.size()!=14&&digits.size()!=15)throw std::invalid_argument("IMEI needs exactly 14 identity digits or 15 digits including the checksum");
 digits.resize(14);
 unsigned sum=0;
 for(unsigned i=0;i<14;++i){
  unsigned d=unsigned(digits[i]-'0');
  if(i&1){d*=2;if(d>9)d-=9;}
  sum+=d;
 }
 digits.push_back(char('0'+(10-sum%10)%10));
 return digits;
}

// NEM-4/RH-29 security record: A + the 14 identity digits + F, packed
// nibble-swapped. The computed display check digit is intentionally absent
// from this guest hardware format. Keep the original security ABI intact.
inline std::array<uint8_t,8> imeiSecurityRecord(std::string_view input){
 const std::string normalized=normalizeImei(input);
 const std::string seq="A"+normalized.substr(0,14)+"F";
 std::array<uint8_t,8> record{};
 auto nib=[](char c)->unsigned{return c<='9'?unsigned(c-'0'):unsigned(10+c-'A');};
 for(unsigned i=0;i<record.size();++i)record[i]=uint8_t((nib(seq[2*i+1])<<4)|nib(seq[2*i]));
 return record;
}
}
