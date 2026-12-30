#pragma once
#include "firmware.hpp"
#include <optional>
#include <functional>
#include <vector>

namespace iterum::mmc {
using Cid = std::array<uint8_t,16>;
using ProductName = std::array<uint8_t,6>;
using Block = std::array<uint8_t,16>;
using Digest = std::array<uint8_t,20>;
Digest identityHash(const Block& message);
size_t cardKeyOffset(const std::string& boardName);
// Finds the same table where another firmware version has it: by structure,
// then by the digest of its contents. Falls back to the location above.
size_t findCardKeyTable(const Bytes& flash,const std::string& boardName);
uint8_t manufacturer(const Bytes& flash,size_t tableOffset,const ProductName&,const Digest&);
ProductName productName(const Cid&);
struct RecoveryOptions {
 std::vector<uint8_t> manufacturers{0x07,0x16};
 unsigned workers=0; // zero selects a bounded hardware-concurrency default
 uint64_t suffixLimit=uint64_t(1)<<32; // exclusive, smaller limits for test/diagnostic use
 std::function<void(uint64_t tested,uint64_t total,double seconds)> progress; // may throw to give up
 double interval=5; // seconds between its calls
};
struct RecoveredProduct {
 uint8_t manufacturer;
 ProductName product;
 uint64_t tested;
 double seconds;
};
struct CachedRecovery {
 Digest digest;
 Cid cid;
};
// Search only the observed 00 0B product prefix and explicitly selected
// manufacturers. Verify any returned hit again with the portable SHA-1.
std::optional<RecoveredProduct> recoverProduct(const Bytes& flash,size_t tableOffset,const Digest&,const RecoveryOptions&);
std::string recoveryEngine();
Cid recoveredCid(uint8_t manufacturer,const ProductName&);
// The nokia.dat that belongs to a card with this maker and product name.
Digest nokiaDat(const Bytes& flash,size_t tableOffset,uint8_t manufacturer,const ProductName&);
std::string hexDigest(const Digest&);
std::optional<CachedRecovery> parseRecoveryCache(const std::string& text);
std::string recoveryCacheText(const CachedRecovery&);
uint8_t crc7(const uint8_t*,size_t);
bool validCid(const Cid&);
Cid syntheticCid(const Bytes& image);
bool isSyntheticCid(const Cid&);
std::optional<Cid> candidateFromFilename(const std::string& basename);
std::string hexCid(const Cid&,bool spaced=false);
}
