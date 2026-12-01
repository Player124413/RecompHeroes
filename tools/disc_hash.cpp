// disc_hash: print the XXH3-128 of a disc image's reconstructed bytes.
// Used to fill heroes::disc::AcceptedDiscs[].expectedHash (pc/src/heroes_disc.cpp).
//
// Usage: disc_hash "path/to/Sonic Heroes (USA).rvz"
// Output: 32 hex digits (high bits first), ready for
//   borealis::disc::parse_xxh3_128("<value>")
//
// The hash covers the reconstructed disc (nod_disc_size bytes read via
// nod_read), exactly like borealis::disc::verify().
#include <nod.h>
#include <xxhash.h>

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

namespace {

struct NodDeleter {
    void operator()(NodHandle* h) const { nod_free(h); }
};
using NodPtr = std::unique_ptr<NodHandle, NodDeleter>;

void PrintHash(const XXH128_hash_t& hash) {
    std::printf("%016llx%016llx\n", (unsigned long long)hash.high64, (unsigned long long)hash.low64);
}

} // namespace

int main(int argc, char** argv) {
    if (argc != 2) {
        std::fprintf(stderr, "usage: %s <disc image>\n", argv[0]);
        return 2;
    }

    NodDiscOptions options{};
    options.preloader_threads = 2;
    NodHandle* raw = nullptr;
    if (nod_disc_open(argv[1], &options, &raw) != NOD_RESULT_OK || !raw) {
        std::fprintf(stderr, "can't open disc image: %s\n", nod_error_message() ? nod_error_message() : "?");
        return 1;
    }
    NodPtr disc(raw);

    NodDiscHeader header{};
    if (nod_disc_header(disc.get(), &header) != NOD_RESULT_OK) {
        std::fprintf(stderr, "can't read disc header: %s\n",
                     nod_error_message() ? nod_error_message() : "?");
        return 1;
    }
    char game_id[7] = {};
    std::memcpy(game_id, header.game_id, 6);
    std::fprintf(stderr, "game_id=%s disc=%u rev=%u\n", game_id, header.disc_num, header.disc_version);

    const uint64_t total = nod_disc_size(disc.get());
    std::fprintf(stderr, "logical size=%llu\n", (unsigned long long)total);

    XXH3_state_t* state = XXH3_createState();
    if (!state || XXH3_128bits_reset(state) == XXH_ERROR) {
        std::fprintf(stderr, "can't init XXH3\n");
        return 1;
    }
    std::vector<uint8_t> buffer(1 << 20);
    uint64_t read_total = 0;
    for (;;) {
        const int64_t got = nod_read(disc.get(), buffer.data(), buffer.size());
        if (got < 0) {
            std::fprintf(stderr, "read error: %s\n", nod_error_message() ? nod_error_message() : "?");
            XXH3_freeState(state);
            return 1;
        }
        if (got == 0) {
            break;
        }
        if (XXH3_128bits_update(state, buffer.data(), static_cast<size_t>(got)) == XXH_ERROR) {
            std::fprintf(stderr, "hash update failed\n");
            XXH3_freeState(state);
            return 1;
        }
        read_total += static_cast<uint64_t>(got);
    }
    if (read_total != total) {
        std::fprintf(stderr, "short read: %llu of %llu\n", (unsigned long long)read_total,
                     (unsigned long long)total);
        XXH3_freeState(state);
        return 1;
    }
    PrintHash(XXH3_128bits_digest(state));
    XXH3_freeState(state);
    return 0;
}
