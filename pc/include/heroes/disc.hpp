#pragma once

#include "heroes/settings.hpp"

#include <borealis/disc.hpp>

#include <cstdint>
#include <string>
#include <string_view>

namespace heroes::disc {

// Disc verification for Sonic Heroes (GameCube NTSC-U G9SE8P).
// Adapted from Nookery's pc/include/acgc/disc.hpp.
//
// Flow (same as Nookery's prelaunch):
//   1. inspect() reads the header only (fast, no hashing).
//   2. verify() hashes the reconstructed disc (XXH3-128) with progress and
//      cancellation. Run it on a worker thread; poll Progress from the UI.
//   3. The recompiled game additionally checks SHA-1 of main.dol and every
//      REL after export (runtime/src/installer*.cpp). That check stays
//      authoritative: it proves the exported code matches this build.

enum class ValidationError : std::uint8_t {
    Unknown = 0,
    IOError,
    InvalidImage,
    WrongGame,
    WrongVersion,
    Canceled,
    HashMismatch,
    Success,
};

using VerificationStatus = borealis::disc::Progress;

struct DiscInfo {
    std::string gameId;
    std::string title;
    std::uint8_t discNumber = 0;
    std::uint8_t revision = 0;
};

ValidationError inspect(std::string_view path, DiscInfo& info);
ValidationError verify(std::string_view path, VerificationStatus& status, DiscInfo& info);
void log_verification_state(std::string_view path, DiscVerificationState state);

// True when the prelaunch may offer Play (Success, or HashMismatch with a
// warning, exactly like Nookery).
bool verification_allows_launch(ValidationError validation) noexcept;

} // namespace heroes::disc
