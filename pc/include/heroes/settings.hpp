#pragma once

#include <borealis/config.hpp>

#include <aurora/aurora.h>

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

#if (defined(__APPLE__) && TARGET_OS_IOS && !TARGET_OS_MACCATALYST) || defined(__ANDROID__)
#define HEROES_HAS_WINDOW_CONTROLS 0
#else
#define HEROES_HAS_WINDOW_CONTROLS 1
#endif

namespace heroes {

enum class DiscVerificationState : std::uint8_t {
    Unknown = 0,
    Success,
    HashMismatch,
};

enum class InterfaceTheme : std::uint8_t {
    Dynamic = 0,
    Day,
    Night,
};

enum class Aspect : std::uint8_t {
    Standard4x3 = 0,
    Wide16x9 = 1,
    Auto = 2,
};

constexpr auto config_enum_values(DiscVerificationState)
{
    using enum DiscVerificationState;
    return borealis::config::enum_table<DiscVerificationState>({
        { Unknown, "unknown" },
        { Success, "success" },
        { HashMismatch, "hash_mismatch" },
    });
}

constexpr auto config_enum_values(InterfaceTheme)
{
    using enum InterfaceTheme;
    return borealis::config::enum_table<InterfaceTheme>({
        { Dynamic, "dynamic" },
        { Day, "day" },
        { Night, "night" },
    });
}

constexpr auto config_enum_values(Aspect)
{
    using enum Aspect;
    return borealis::config::enum_table<Aspect>({
        { Standard4x3, "4:3" },
        { Wide16x9, "16:9" },
        { Auto, "auto" },
    });
}

// Typed settings stored as config.json in the data folder (borealis::config).
// Adapted from Nookery's pc/include/acgc/settings.hpp and mapped 1:1 onto
// sh::Settings (runtime/src/runtime.h) so the recompiled game keeps its
// existing INI semantics while new installs use JSON.
//
// SonicHeroes.ini stays supported: when config.json is missing, known keys
// are imported from it once (see load_settings) and the JSON file is created.
struct UserSettings {
    borealis::config::Registry registry;

    struct Backend {
        borealis::config::Var<std::string> discPath;
        borealis::config::Var<DiscVerificationState> discVerification;
        borealis::config::Var<bool> skipPrelaunch;
        borealis::config::Var<bool> checkForUpdates;

        explicit Backend(borealis::config::Registry& registry);
    } backend;

    struct Video {
        borealis::config::Var<AuroraBackend> renderer;
        borealis::config::Var<int> windowWidth;
        borealis::config::Var<int> windowHeight;
        borealis::config::Var<int> windowMode; // 0 windowed, 1 fullscreen
        borealis::config::Var<int> uiScale;    // RmlUi scale %, 0 = automatic
        borealis::config::Var<InterfaceTheme> theme;
        borealis::config::Var<bool> vsync;
        borealis::config::Var<int> maxFrameRate; // 0 = uncapped (Nookery semantics)
        borealis::config::Var<Aspect> aspect;
        borealis::config::Var<float> internalScale; // 0 native, <0 fraction, >0 multiple
        borealis::config::Var<bool> hudWide;        // HUD at screen edges in 16:9
        borealis::config::Var<bool> pillarbox2d;    // 2D/FMV in 4:3 on wide screens
        borealis::config::Var<bool> showFps;
        borealis::config::Var<int> frameRate; // interpolation Hz (60 = original)
        borealis::config::Var<bool> textureSmooth;
        borealis::config::Var<int> anisotropy;
        borealis::config::Var<int> msaa;
        borealis::config::Var<int> hudFilter; // 0 original, 1 bilinear, 2 scale2x

        explicit Video(borealis::config::Registry& registry);
    } video;

    struct Audio {
        borealis::config::Var<int> masterVolume;
        borealis::config::Var<int> musicVolume;
        borealis::config::Var<int> sfxVolume;
        borealis::config::Var<int> voiceVolume;

        explicit Audio(borealis::config::Registry& registry);
    } audio;

    struct Gameplay {
        borealis::config::Var<bool> hdFont;
        borealis::config::Var<int> subtitleBg;   // 0 none, 1 translucent, 2 black
        borealis::config::Var<int> subtitleSize; // 50..100
        borealis::config::Var<bool> modelShine;
        borealis::config::Var<bool> nitpickTeamSelect;
        borealis::config::Var<bool> nitpickRingLod;
        borealis::config::Var<bool> skipIntro;
        borealis::config::Var<bool> padLed;
        borealis::config::Var<int> language;     // 0 en, 1 de, 2 fr, 3 es, 4 it
        borealis::config::Var<int> buttonStyle;  // 0 auto, 1 GC, 2 Xbox, 3 PS
        borealis::config::Var<bool> mods;
        borealis::config::Var<std::string> modsDisabled;
        borealis::config::Var<std::string> directinput; // auto/on/off
        borealis::config::Var<bool> clearCacheOnExit;

        explicit Gameplay(borealis::config::Registry& registry);
    } gameplay;

    struct Input {
        borealis::config::Var<int> stickDeadzone;  // 0..40 (%)
        borealis::config::Var<int> cstickDeadzone; // 0..40 (%)
        borealis::config::Var<bool> allowBackgroundInput;

        explicit Input(borealis::config::Registry& registry);
    } input;

    UserSettings();
};

struct SettingsLoadResult {
    borealis::config::Status canonicalResult;
    bool importedLegacy = false;
    std::filesystem::path legacyPath;
};

struct WindowResolution {
    int width;
    int height;
};

inline constexpr std::array kWindowResolutions = {
    WindowResolution{ 640, 480 },   WindowResolution{ 800, 600 },   WindowResolution{ 960, 720 },
    WindowResolution{ 1024, 768 },  WindowResolution{ 1152, 864 },  WindowResolution{ 1280, 960 },
    WindowResolution{ 1400, 1050 }, WindowResolution{ 1600, 1200 }, WindowResolution{ 1280, 720 },
    WindowResolution{ 1366, 768 },  WindowResolution{ 1600, 900 },  WindowResolution{ 1920, 1080 },
    WindowResolution{ 2560, 1440 }, WindowResolution{ 3840, 2160 },
};

UserSettings& settings();
std::vector<AuroraBackend> available_renderer_backends();
void observe_runtime_settings();
void update_settings();
void set_window_size(int width, int height);
void set_frame_limit(int value);
void commit_runtime_settings();
SettingsLoadResult load_settings(
    const std::filesystem::path& userDirectory, const std::vector<std::filesystem::path>& legacyCandidates);
void apply_settings_bridge();
void apply_runtime_settings();
bool save_settings();
void shutdown_settings();

} // namespace heroes
