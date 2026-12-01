#include "heroes/disc.hpp"

#include <borealis/log.hpp>

#include <array>

namespace heroes::disc {
namespace {

constexpr borealis::Log Log{"heroes::disc"};

// Accepted discs: Sonic Heroes, GameCube NTSC-U (G9SE8P), disc 0, revision 0.
//
// TODO(disc-hash): fill expectedHash with the XXH3-128 of the reconstructed
// G9SE8P disc image. Until then every verify() reports HashMismatch (which
// the prelaunch still allows with a warning, like Nookery) and the SHA-1
// check of main.dol + RELs after export remains the authoritative gate.
//
// To compute it, build tools/disc_hash (see tools/disc_hash.cpp) and run:
//   disc_hash "path/to/Sonic Heroes (USA).rvz"
// It prints the 32-hex-digit value to paste below as
//   borealis::disc::parse_xxh3_128("<value>")
constexpr auto AcceptedDiscs = std::to_array<borealis::disc::AcceptedDisc>({
    {
        .gameId = "G9SE8P",
        .discNumber = 0,
        .revision = 0,
        // Placeholder: see TODO(disc-hash) above.
        .expectedHash = borealis::disc::parse_xxh3_128("00000000000000000000000000000000"),
    },
});

// Game IDs that report WrongVersion instead of WrongGame. PAL and other
// regional builds are different code and cannot run this recompilation.
// TODO: verify the PAL ID (G9SEP) against a real dump; add JP if needed.
constexpr auto RecognizedGameIds = std::to_array<std::string_view>({
    "G9SEP",
});

constexpr borealis::disc::Catalog DiscCatalog{
    .acceptedDiscs = AcceptedDiscs,
    .recognizedGameIds = RecognizedGameIds,
};

ValidationError validation_error(borealis::disc::Status status) noexcept
{
    switch (status) {
    case borealis::disc::Status::Success: return ValidationError::Success;
    case borealis::disc::Status::IOError: return ValidationError::IOError;
    case borealis::disc::Status::InvalidImage: return ValidationError::InvalidImage;
    case borealis::disc::Status::UnknownGame: return ValidationError::WrongGame;
    case borealis::disc::Status::UnsupportedVersion: return ValidationError::WrongVersion;
    case borealis::disc::Status::Canceled: return ValidationError::Canceled;
    case borealis::disc::Status::HashMismatch: return ValidationError::HashMismatch;
    case borealis::disc::Status::Failed:
    default: return ValidationError::Unknown;
    }
}

void update_info(const borealis::disc::Result& result, DiscInfo& info)
{
    info = {
        .gameId = result.metadata.gameId,
        .title = result.metadata.title,
        .discNumber = result.metadata.discNumber,
        .revision = result.metadata.revision,
    };
}

} // namespace

ValidationError inspect(std::string_view path, DiscInfo& info)
{
    const auto result = borealis::disc::inspect(path, DiscCatalog);
    update_info(result, info);
    return validation_error(result.status);
}

ValidationError verify(std::string_view path, VerificationStatus& status, DiscInfo& info)
{
    const auto result = borealis::disc::verify(path, DiscCatalog, &status);
    update_info(result, info);
    return validation_error(result.status);
}

void log_verification_state(std::string_view path, DiscVerificationState state)
{
    const char* label = state == DiscVerificationState::Success ? "verified"
        : state == DiscVerificationState::HashMismatch ? "hash mismatch"
                                                        : "unknown";
    Log.info("Disc verification status: {} (path: {})", label, path.empty() ? "<none>" : path);
}

bool verification_allows_launch(ValidationError validation) noexcept
{
    return validation == ValidationError::Success || validation == ValidationError::HashMismatch;
}

} // namespace heroes::disc
