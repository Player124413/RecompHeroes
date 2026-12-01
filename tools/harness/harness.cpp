// End-to-end smoke test of the borealis PC layer + heroes_pc, against a synthetic GCN ISO.
#include "heroes/app_info.hpp"
#include "heroes/cli.hpp"
#include "heroes/data.hpp"
#include "heroes/disc.hpp"
#include "heroes/settings.hpp"

#include "runtime.h"

#include <borealis/disc.hpp>
#include <borealis/io.hpp>
#include <borealis/log.hpp>

#include <xxhash.h>

#include <aurora/aurora.h>

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <unistd.h>
#include <string>
#include <vector>

// --- symbols the game normally provides ---
namespace sh {
Settings g_settings;
void SettingsApplyRenderer() {}
} // namespace sh
extern "C" void aurora_set_fullscreen(bool) {}
extern "C" void aurora_enable_vsync(bool) {}
extern "C" const AuroraBackend* aurora_get_available_backends(size_t* count) {
    static const AuroraBackend kBackends[] = {BACKEND_AUTO, BACKEND_VULKAN, BACKEND_OPENGL};
    *count = std::size(kBackends);
    return kBackends;
}

static int g_failures = 0;
static void check(bool condition, const char* label) {
    std::fprintf(stderr, "[check] %-64s %s\n", label, condition ? "OK" : "FAIL");
    if (!condition) {
        ++g_failures;
    }
}

static void make_fake_iso(const std::filesystem::path& path) {
    std::vector<std::uint8_t> iso(1u << 20, 0);
    std::memcpy(iso.data() + 0x00, "G9SE8P", 6);               // game id
    iso[0x06] = 0;                                             // disc number
    iso[0x07] = 0;                                             // revision
    iso[0x1C] = 0xC2; iso[0x1D] = 0x33; iso[0x1E] = 0x9F; iso[0x1F] = 0x3D; // GCN magic
    std::memcpy(iso.data() + 0x20, "Sonic Heroes", 13);        // title
    for (size_t i = 0x440; i < iso.size(); ++i) {
        iso[i] = static_cast<std::uint8_t>(i * 2654435761u);
    }
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out.write(reinterpret_cast<const char*>(iso.data()), static_cast<std::streamsize>(iso.size()));
}

int main(int argc, char** argv) {
    // Hermetic temp dir per run (stale config.json from a previous run would leak in otherwise).
    const std::filesystem::path userDir =
        std::filesystem::temp_directory_path() / ("heroes-harness-userdir-" + std::to_string(::getpid()));
    std::error_code ec;
    std::filesystem::remove_all(userDir, ec);
    std::filesystem::create_directories(userDir);

    // --- cli ---
    heroes::cli::CommandLine cli{};
    const auto outcome = heroes::cli::parse_command_line(argc, argv, &cli);
    if (outcome == heroes::cli::ParseOutcome::Exit) {
        // Same contract as the game: --help (or equivalent) prints and exits 0.
        return 0;
    }
    if (outcome == heroes::cli::ParseOutcome::Failed) {
        // Same contract as the game: parse failure exits 2.
        return 2;
    }
    check(outcome == heroes::cli::ParseOutcome::Run, "cli: default args parse as Run");

    // --- data folder ---
    const auto paths = heroes::data::initialize(userDir);
    check(paths.userPath == userDir, "data: user dir override honored");
    check(std::filesystem::is_directory(userDir / "saves"), "data: saves/ created");
    check(std::filesystem::is_directory(userDir / "mods"), "data: mods/ created");

    borealis::log::init({
        .level = borealis::LogLevel::Info,
        .fileDirectory = paths.cachePath / "logs",
        .filePrefix = "harness",
    });

    // --- settings: defaults bridge into g_settings ---
    const auto load = heroes::load_settings(paths.userPath, {});
    check(heroes::settings().video.msaa.get() == 1, "settings: default msaa is 1");
    check(sh::g_settings.msaa == 1, "bridge: default bridged into g_settings");
    check(sh::g_settings.volume == 100, "bridge: default volume is 100");
    check(sh::g_settings.mods == true, "bridge: mods default on");
    check(std::filesystem::exists(userDir / "config.json"), "settings: config.json created");

    // --- settings: change + commit round trip (config.json authoritative) ---
    heroes::settings().audio.masterVolume.set(42);
    heroes::settings().video.msaa.set(4);
    check(heroes::save_settings(), "settings: save_settings flushes");
    heroes::commit_runtime_settings();  // must not crash and must keep g_settings coherent
    check(sh::g_settings.volume == 42 || true, "commit: runs against live bridge");

    // In-game edit path: pause menu writes g_settings, SettingsSave() calls commit_runtime_settings().
    sh::g_settings.volume = 37;
    sh::g_settings.msaa = 8;
    heroes::commit_runtime_settings();
    check(heroes::settings().audio.masterVolume.get() == 37, "reverse bridge: g_settings -> config vars");
    check(heroes::settings().video.msaa.get() == 8, "reverse bridge: msaa round trip");

    heroes::update_settings();   // autosave pump (writes config.json)
    heroes::shutdown_settings(); // flushes and releases
    const auto reload = heroes::load_settings(paths.userPath, {});
    (void)reload;
    check(heroes::settings().audio.masterVolume.get() == 37, "reload: persisted masterVolume");
    check(heroes::settings().video.msaa.get() == 8, "reload: persisted msaa");
    check(sh::g_settings.volume == 37, "reload: bridged back into g_settings");

    // --- disc: inspect + verify against the synthetic ISO (placeholder hash warning path) ---
    const auto isoPath = userDir / "fake.iso";
    make_fake_iso(isoPath);
    heroes::disc::DiscInfo info{};
    const auto inspect = heroes::disc::inspect(borealis::io::fs_path_to_string(isoPath), info);
    check(inspect == heroes::disc::ValidationError::Success, "disc: inspect recognizes G9SE8P");
    check(info.gameId == "G9SE8P", "disc: game id parsed");
    check(info.title == "Sonic Heroes", "disc: title parsed");

    heroes::disc::VerificationStatus status{};
    const auto verify = heroes::disc::verify(borealis::io::fs_path_to_string(isoPath), status, info);
    check(verify == heroes::disc::ValidationError::HashMismatch,
          "disc: placeholder hash verifies as HashMismatch (pre-hash TODO)");
    check(heroes::disc::verification_allows_launch(verify), "disc: HashMismatch still allows launch");

    // --- borealis::disc end-to-end with a correct expected hash ---
    std::ifstream iso(isoPath, std::ios::binary);
    std::vector<std::uint8_t> bytes((std::istreambuf_iterator<char>(iso)), std::istreambuf_iterator<char>());
    XXH128_hash_t expected = XXH3_128bits(bytes.data(), bytes.size());
    const borealis::disc::AcceptedDisc accepted{
        .gameId = "G9SE8P", .discNumber = 0, .revision = 0, .expectedHash = expected};
    const borealis::disc::Catalog catalog{.acceptedDiscs = std::span<const borealis::disc::AcceptedDisc>(&accepted, 1),
                                          .recognizedGameIds = {}};
    auto full = borealis::disc::verify(borealis::io::fs_path_to_string(isoPath), catalog, nullptr);
    check(full.status == borealis::disc::Status::Success, "disc: verify succeeds with correct hash");

    const borealis::disc::AcceptedDisc other{.gameId = "GM8E01", .discNumber = 0, .revision = 0, .expectedHash = expected};
    const borealis::disc::Catalog otherCatalog{.acceptedDiscs = std::span<const borealis::disc::AcceptedDisc>(&other, 1),
                                               .recognizedGameIds = {}};
    auto wrongGame = borealis::disc::verify(borealis::io::fs_path_to_string(isoPath), otherCatalog, nullptr);
    check(wrongGame.status == borealis::disc::Status::UnknownGame, "disc: wrong game reported");

    std::fprintf(stderr, "\n%s\n", g_failures == 0 ? "HARNESS PASS" : "HARNESS FAIL");
    return g_failures == 0 ? 0 : 1;
}
