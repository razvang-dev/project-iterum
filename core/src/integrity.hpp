#pragma once
#include "firmware.hpp"
namespace iterum {
using Md5=std::array<uint8_t,16>;
Md5 md5(const uint8_t* data,size_t size);
// The bootstrap's own ROM check: two {first,last,MD5} entries at 0x8F00
// (language pack) and 0x8F18 (main image), over the ROM as it is mapped at
// 0x50000000. The guest halts on a mismatch, so it is the firmware itself,
// not a list of known versions, that qualifies an image here.
struct RomRange { bool present=false,valid=false; uint32_t first=0,last=0; Md5 expected{},actual{}; };
struct Integrity { RomRange language,main;
 // A combined image carries its language files inside the main range.
 bool combined() const {return main.last>=0x51200000;}
 bool verified() const {return main.valid&&(language.present?language.valid:combined());}
};
Bytes romView(const Image&);
Integrity checkIntegrity(const Image&);
using Sha256=std::array<uint8_t,32>;
Sha256 sha256(const uint8_t* data,size_t size);
// Where the files come from, as far as can be told. A valid MD5 table only
// says the image is consistent, and anyone can recompute it, so "genuine"
// needs both files to be known Nokia files, byte for byte.
enum class Origin { Genuine, Prototype, Mismatched, Custom };
struct Firmware { Image image; std::string board; Integrity integrity; Origin origin=Origin::Custom;
 std::string version,detail; bool bootable=false; // the stock bootstrap's ROM check passes
 const char* label() const;
};
// Accepts any MCU/PPM that can be laid out in flash and reports what it is.
// An empty or "-" ppm means none (combined images). The board follows the
// firmware's own header when it names one.
Firmware loadFirmware(const std::string& boardId,const std::string& mcu,const std::string& ppm);
}
