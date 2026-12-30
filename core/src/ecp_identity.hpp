#pragma once
#include "mmc_identity.hpp"
#include <optional>

namespace iterum::ecp {
using Token = std::array<uint8_t,8>;
using Block = mmc::Block;
using Digest = mmc::Digest;
enum class Result { NotFound, Recovered, Unsupported };
struct Recovery {
 Result result=Result::NotFound;
 Token token{};
 std::string detail;
 bool hasNokiaDat=false;
 std::optional<Digest> nokiaDat;
};
// Mount-time inspection only. The card image is never altered.
Recovery recover(const Bytes& image);
// Independent stages, exposed for regression tests.
Block decrypt(const Bytes& container,const Bytes& encrypted);
Token recoverToken(const Block& plaintext);
// Qualified locations in the supplied decoded firmware, not hardcoded keys.
using mmc::cardKeyOffset;
// Resolve the manufacturer from the firmware's table and the on-card digest.
// Throws if the qualified table is not present or the digest has no unique match.
uint8_t manufacturer(const Bytes& flash,size_t tableOffset,const Token&,const Digest&);
using mmc::identityHash;
}
