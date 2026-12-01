#include "heroes/settings.hpp"

#include <borealis/config_codec.hpp>
#include <borealis/log.hpp>

#include "runtime.h"

#include <aurora/aurora.h>
#include <aurora/gfx.h>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <fstream>
#include <memory>
#include <set>
#include <string_view>

constexpr auto config_enum_values(AuroraBackend)
{
    return borealis::config::enum_table<AuroraBackend>({
        { BACKEND_AUTO, "auto" },
        { BACKEND_D3D11, "d3d11" },
        { BACKEND_D3D12, "d3d12" },
        { BACKEND_METAL, "metal" },
        { BACKEND_VULKAN, "vulkan" },
        { BACKEND_OPENGL, "opengl" },
        { BACKEND_OPENGLES, "opengles" },
        { BACKEND_WEBGPU, "webgpu" },
        { BACKEND_NULL, "null" },
    });
}

constexpr borealis::Log Log{"heroes::config"};

// aurora_set_fullscreen is a private export of the recomp's aurora fork
// (runtime/src/settings.cpp declares it the same way; no public header ships it).
extern "C" void aurora_set_fullscreen(bool enabled);

namespace heroes {
namespace {

std::unique_ptr<UserSettings> s_settings;
std::vector<borealis::config::Connection> s_runtimeConnections;
bool s_windowSizeChanged = false;

std::string_view trim(std::string_view value)
{
    const auto first = value.find_first_not_of(" \t\r\n");
    if (first == std::string_view::npos) {
        return {};
    }
    const auto last = value.find_last_not_of(" \t\r\n");
    return value.substr(first, last - first + 1);
}

std::optional<int> parse_integer(std::string_view value)
{
    value = trim(value);
    int result = 0;
    const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), result);
    if (error != std::errc{} || end != value.data() + value.size()) {
        return std::nullopt;
    }
    return result;
}

bool parse_bool_text(std::string_view value)
{
    value = trim(value);
    std::string lowered(value);
    for (char& c : lowered) {
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    const std::string_view loweredView(lowered);
    return loweredView == "true" || loweredView == "1" || loweredView == "yes" || loweredView == "on";
}

AuroraBackend sanitize_renderer(AuroraBackend value)
{
    const auto renderers = available_renderer_backends();
    return std::find(renderers.begin(), renderers.end(), value) != renderers.end() ? value : BACKEND_AUTO;
}

int sanitize_ui_scale(int value)
{
    return value == 0 ? 0 : std::clamp(value, 50, 200);
}

int sanitize_msaa(int value)
{
    return (value == 2 || value == 4 || value == 8) ? value : 1;
}

float sanitize_internal_scale(float value)
{
    if (!std::isfinite(value)) {
        return 0.f;
    }
    if (value < 0.f) {
        if (value == -1.f) {
            return 0.f;
        }
        return std::clamp(value, -1.f, -0.25f);
    }
    return std::clamp(value, 0.f, 8.f);
}

template <typename T> void migrate_enum(nlohmann::json& root, const char* key)
{
    const auto value = root.find(key);
    if (value == root.end() || !value->is_number()) {
        return;
    }
    try {
        *value = borealis::config::Codec<T>::encode(borealis::config::Codec<T>::decode(*value));
    } catch (const std::exception&) {
        // The registry reports invalid values and preserves them for a future correction.
    }
}

void migrate_settings(nlohmann::json& root, int)
{
    migrate_enum<DiscVerificationState>(root, "backend.discVerification");
    migrate_enum<InterfaceTheme>(root, "video.theme");
    migrate_enum<Aspect>(root, "video.aspect");
    migrate_enum<AuroraBackend>(root, "video.renderer");
}

// --- Legacy SonicHeroes.ini import (one-time, when config.json is missing) ---

bool set_legacy_value(std::string_view key, std::string_view raw)
{
    auto& current = settings();
    const auto value = parse_integer(raw);
    if (key == "aspect") {
        if (raw == "16:9") {
            current.video.aspect.set(Aspect::Wide16x9);
        } else if (raw == "auto") {
            current.video.aspect.set(Aspect::Auto);
        } else {
            current.video.aspect.set(Aspect::Standard4x3);
        }
    } else if (key == "internal_resolution") {
        std::string v(raw);
        if (v == "native") {
            current.video.internalScale.set(0.f);
        } else if (!v.empty() && v.back() == '%') {
            current.video.internalScale.set(-std::clamp(std::stof(v), 25.f, 100.f) / 100.f);
        } else {
            current.video.internalScale.set(std::stof(v));
        }
    } else if (key == "window_width" && value && *value >= 320) {
        current.video.windowWidth.set(*value);
    } else if (key == "window_height" && value && *value >= 240) {
        current.video.windowHeight.set(*value);
    } else if (key == "fullscreen") {
        current.video.windowMode.set(parse_bool_text(raw) ? 1 : 0);
    } else if (key == "vsync") {
        current.video.vsync.set(parse_bool_text(raw));
    } else if (key == "frame_rate" && value && *value >= 60 && *value <= 360) {
        current.video.frameRate.set(*value);
    } else if (key == "texture_filter") {
        current.video.textureSmooth.set(raw != "original");
    } else if (key == "anisotropy" && value) {
        current.video.anisotropy.set(std::clamp(*value, 1, 16));
    } else if (key == "hud_filter") {
        current.video.hudFilter.set(raw == "original" || raw == "nearest" ? 0 : raw == "scale2x" ? 2 : 1);
    } else if (key == "model_shine") {
        current.gameplay.modelShine.set(parse_bool_text(raw));
    } else if (key == "hud_16_9") {
        current.video.hudWide.set(parse_bool_text(raw));
    } else if (key == "pillarbox_2d") {
        current.video.pillarbox2d.set(parse_bool_text(raw));
    } else if (key == "hd_font") {
        current.gameplay.hdFont.set(parse_bool_text(raw));
    } else if (key == "subtitle_bg") {
        current.gameplay.subtitleBg.set(raw == "black" ? 2 : raw == "translucent" ? 1 : 0);
    } else if (key == "subtitle_size" && value) {
        current.gameplay.subtitleSize.set(std::clamp(*value, 50, 100));
    } else if (key == "nitpick_team_select") {
        current.gameplay.nitpickTeamSelect.set(parse_bool_text(raw));
    } else if (key == "nitpick_ring_lod") {
        current.gameplay.nitpickRingLod.set(parse_bool_text(raw));
    } else if (key == "skip_intro") {
        current.gameplay.skipIntro.set(parse_bool_text(raw));
    } else if (key == "pad_led") {
        current.gameplay.padLed.set(parse_bool_text(raw));
    } else if (key == "clear_cache_on_exit") {
        current.gameplay.clearCacheOnExit.set(parse_bool_text(raw));
    } else if (key == "directinput") {
        current.gameplay.directinput.set(std::string(raw));
    } else if (key == "update_check") {
        current.backend.checkForUpdates.set(parse_bool_text(raw));
    } else if (key == "volume" && value) {
        current.audio.masterVolume.set(std::clamp(*value, 0, 100));
    } else if (key == "music_volume" && value) {
        current.audio.musicVolume.set(std::clamp(*value, 0, 100));
    } else if (key == "sfx_volume" && value) {
        current.audio.sfxVolume.set(std::clamp(*value, 0, 100));
    } else if (key == "voice_volume" && value) {
        current.audio.voiceVolume.set(std::clamp(*value, 0, 100));
    } else if (key == "mods") {
        current.gameplay.mods.set(parse_bool_text(raw));
    } else if (key == "mods_disabled") {
        current.gameplay.modsDisabled.set(std::string(raw));
    } else if (key == "buttons") {
        if (raw == "gamecube") {
            current.gameplay.buttonStyle.set(1);
        } else if (raw == "xbox") {
            current.gameplay.buttonStyle.set(2);
        } else if (raw == "playstation") {
            current.gameplay.buttonStyle.set(3);
        } else {
            current.gameplay.buttonStyle.set(0);
        }
    } else if (key == "language") {
        const char* const codes[] = {"en", "de", "fr", "es", "it"};
        for (int i = 0; i < 5; i++) {
            if (raw == codes[i]) {
                current.gameplay.language.set(i);
            }
        }
    } else if (key == "renderer") {
        if (raw == "d3d12") {
            current.video.renderer.set(BACKEND_D3D12);
        } else if (raw == "d3d11") {
            current.video.renderer.set(BACKEND_D3D11);
        } else if (raw == "vulkan") {
            current.video.renderer.set(BACKEND_VULKAN);
        } else {
            current.video.renderer.set(BACKEND_AUTO);
        }
    } else if (key == "msaa" && value) {
        current.video.msaa.set(*value);
    } else if (key == "show_fps") {
        current.video.showFps.set(parse_bool_text(raw));
    } else {
        return false;
    }
    return true;
}

bool import_legacy_file(const std::filesystem::path& path)
{
    std::ifstream stream(path);
    if (!stream) {
        return false;
    }

    int imported = 0;
    std::string line;
    while (std::getline(stream, line)) {
        const std::string_view stripped = trim(line);
        if (stripped.empty() || stripped.front() == '#' || stripped.front() == ';' || stripped.front() == '[') {
            continue;
        }
        const auto equals = stripped.find('=');
        if (equals == std::string_view::npos) {
            continue;
        }
        std::string_view key = trim(stripped.substr(0, equals));
        std::string_view raw = trim(stripped.substr(equals + 1));
        // INI values are case-insensitive in the legacy loader.
        std::string key_lower(key);
        std::transform(key_lower.begin(), key_lower.end(), key_lower.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        std::string raw_lower(raw);
        // mods_disabled keeps its case (folder names); everything else lowercases.
        if (key_lower != "mods_disabled") {
            std::transform(raw_lower.begin(), raw_lower.end(), raw_lower.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            raw = raw_lower;
        }
        if (set_legacy_value(key_lower, raw)) {
            ++imported;
        }
    }

    if (imported == 0) {
        Log.warn("Legacy settings file '{}' contained no recognized values", path.string());
        return false;
    }
    Log.info("Imported {} settings from legacy file {}", imported, path.string());
    return true;
}

} // namespace

UserSettings::Backend::Backend(borealis::config::Registry& registry)
    : discPath(registry, "backend.discPath", std::string("")),
      discVerification(registry, "backend.discVerification", DiscVerificationState::Unknown),
      skipPrelaunch(registry, "backend.skipPrelaunch", false),
      checkForUpdates(registry, "backend.checkForUpdates", true)
{
}

UserSettings::Video::Video(borealis::config::Registry& registry)
    : renderer(registry, "video.renderer", BACKEND_AUTO, { .sanitize = sanitize_renderer }),
      windowWidth(registry, "video.windowWidth", 1280, { .min = 320, .max = 16384 }),
      windowHeight(registry, "video.windowHeight", 960, { .min = 240, .max = 16384 }),
      windowMode(registry, "video.windowMode", 0, { .min = 0, .max = 1 }),
      uiScale(registry, "video.uiScale", 0, { .sanitize = sanitize_ui_scale }),
      theme(registry, "video.theme", InterfaceTheme::Dynamic),
      vsync(registry, "video.vsync", false),
      maxFrameRate(registry, "video.maxFrameRate", 0, { .min = 0, .max = 1000 }),
      aspect(registry, "video.aspect", Aspect::Standard4x3),
      internalScale(registry, "video.internalScale", 0.f, { .sanitize = sanitize_internal_scale }),
      hudWide(registry, "video.hudWide", false),
      pillarbox2d(registry, "video.pillarbox2d", true),
      showFps(registry, "video.showFps", true),
      frameRate(registry, "video.frameRate", 60, { .min = 60, .max = 360 }),
      textureSmooth(registry, "video.textureSmooth", true),
      anisotropy(registry, "video.anisotropy", 8, { .min = 1, .max = 16 }),
      msaa(registry, "video.msaa", 1, { .sanitize = sanitize_msaa }),
      hudFilter(registry, "video.hudFilter", 1, { .min = 0, .max = 2 })
{
}

UserSettings::Audio::Audio(borealis::config::Registry& registry)
    : masterVolume(registry, "audio.masterVolume", 100, { .min = 0, .max = 100 }),
      musicVolume(registry, "audio.musicVolume", 100, { .min = 0, .max = 100 }),
      sfxVolume(registry, "audio.sfxVolume", 100, { .min = 0, .max = 100 }),
      voiceVolume(registry, "audio.voiceVolume", 100, { .min = 0, .max = 100 })
{
}

UserSettings::Gameplay::Gameplay(borealis::config::Registry& registry)
    : hdFont(registry, "gameplay.hdFont", false),
      subtitleBg(registry, "gameplay.subtitleBg", 0, { .min = 0, .max = 2 }),
      subtitleSize(registry, "gameplay.subtitleSize", 100, { .min = 50, .max = 100 }),
      modelShine(registry, "gameplay.modelShine", true),
      nitpickTeamSelect(registry, "gameplay.nitpickTeamSelect", false),
      nitpickRingLod(registry, "gameplay.nitpickRingLod", false),
      skipIntro(registry, "gameplay.skipIntro", false),
      padLed(registry, "gameplay.padLed", true),
      language(registry, "gameplay.language", 0, { .min = 0, .max = 4 }),
      buttonStyle(registry, "gameplay.buttonStyle", 0, { .min = 0, .max = 3 }),
      mods(registry, "gameplay.mods", true),
      modsDisabled(registry, "gameplay.modsDisabled", std::string("")),
      directinput(registry, "gameplay.directinput", std::string("auto")),
      clearCacheOnExit(registry, "gameplay.clearCacheOnExit", false)
{
}

UserSettings::Input::Input(borealis::config::Registry& registry)
    : stickDeadzone(registry, "input.stickDeadzone", 12, { .min = 0, .max = 40 }),
      cstickDeadzone(registry, "input.cstickDeadzone", 12, { .min = 0, .max = 40 }),
      allowBackgroundInput(registry, "input.allowBackgroundInput", true)
{
}

UserSettings::UserSettings()
    : backend(registry), video(registry), audio(registry), gameplay(registry), input(registry)
{
}

UserSettings& settings()
{
    if (!s_settings) {
        s_settings = std::make_unique<UserSettings>();
    }
    return *s_settings;
}

std::vector<AuroraBackend> available_renderer_backends()
{
    std::vector<AuroraBackend> result{ BACKEND_AUTO };
    size_t count = 0;
    const AuroraBackend* backends = aurora_get_available_backends(&count);
    for (size_t i = 0; i < count; ++i) {
        const AuroraBackend backend = backends[i];
        if (backend != BACKEND_AUTO && backend != BACKEND_NULL &&
            std::find(result.begin(), result.end(), backend) == result.end()) {
            result.push_back(backend);
        }
    }
    return result;
}

SettingsLoadResult load_settings(
    const std::filesystem::path& userDirectory, const std::vector<std::filesystem::path>& legacyCandidates)
{
    s_runtimeConnections.clear();
    s_windowSizeChanged = false;
    s_settings = std::make_unique<UserSettings>();
    SettingsLoadResult result{
        .canonicalResult = settings().registry.load({
            .path = userDirectory / "config.json",
            .version = 1,
            .migrate = migrate_settings,
        }),
    };
    if (result.canonicalResult.code == borealis::config::ErrorCode::FileMissing) {
        std::set<std::filesystem::path> visited;
        for (const auto& candidate : legacyCandidates) {
            std::error_code error;
            const auto normalized = std::filesystem::weakly_canonical(candidate, error);
            const auto key = error ? candidate.lexically_normal() : normalized;
            if (!visited.insert(key).second) {
                continue;
            }
            if (import_legacy_file(candidate)) {
                result.importedLegacy = true;
                result.legacyPath = candidate;
                break;
            }
        }
    }

    apply_settings_bridge();
    if (result.canonicalResult.code == borealis::config::ErrorCode::FileMissing) {
        settings().registry.save();
    }
    return result;
}

void apply_settings_bridge()
{
    const auto& current = settings();
    sh::Settings& s = sh::g_settings;
    s.aspect = current.video.aspect.get() == Aspect::Wide16x9 ? sh::Aspect::Wide16x9
        : current.video.aspect.get() == Aspect::Auto ? sh::Aspect::Auto : sh::Aspect::Standard4x3;
    s.internal_scale = current.video.internalScale.get();
    s.window_width = static_cast<unsigned>(current.video.windowWidth.get());
    s.window_height = static_cast<unsigned>(current.video.windowHeight.get());
    s.fullscreen = current.video.windowMode.get() != 0;
    s.vsync = current.video.vsync.get();
    s.hud_wide = current.video.hudWide.get();
    s.pillarbox_2d = current.video.pillarbox2d.get();
    s.show_fps = current.video.showFps.get();
    s.frame_rate = current.video.frameRate.get();
    s.texture_smooth = current.video.textureSmooth.get();
    s.anisotropy = static_cast<unsigned>(current.video.anisotropy.get());
    s.msaa = static_cast<unsigned>(current.video.msaa.get());
    s.hud_filter = current.video.hudFilter.get();
    s.renderer = static_cast<int>(current.video.renderer.get());
    s.volume = current.audio.masterVolume.get();
    s.music_volume = current.audio.musicVolume.get();
    s.sfx_volume = current.audio.sfxVolume.get();
    s.voice_volume = current.audio.voiceVolume.get();
    s.hd_font = current.gameplay.hdFont.get();
    s.subtitle_bg = current.gameplay.subtitleBg.get();
    s.subtitle_size = current.gameplay.subtitleSize.get();
    s.model_shine = current.gameplay.modelShine.get();
    s.nitpick_team_select = current.gameplay.nitpickTeamSelect.get();
    s.nitpick_ring_lod = current.gameplay.nitpickRingLod.get();
    s.skip_intro = current.gameplay.skipIntro.get();
    s.pad_led = current.gameplay.padLed.get();
    s.language = current.gameplay.language.get();
    s.button_style = current.gameplay.buttonStyle.get();
    s.mods = current.gameplay.mods.get();
    s.mods_disabled = current.gameplay.modsDisabled.get();
    s.directinput = current.gameplay.directinput.get();
    s.clear_cache_on_exit = current.gameplay.clearCacheOnExit.get();
    s.update_check = current.backend.checkForUpdates.get();
#ifdef _WIN32
    _putenv_s("SH_DIRECTINPUT", s.directinput.c_str());
#endif
}

// Reverse bridge: sh::g_settings (edited by the in-game pause menu) back into
// the typed config and flush config.json. With SH_BOREALIS the JSON file is
// authoritative, so SettingsSave() calls this to keep it in step; without it,
// edits made in-game would be lost on the next launch.
void commit_runtime_settings()
{
    auto& current = settings();
    const auto& s = sh::g_settings;
    current.video.aspect.set(s.aspect == sh::Aspect::Wide16x9 ? Aspect::Wide16x9
        : s.aspect == sh::Aspect::Auto ? Aspect::Auto : Aspect::Standard4x3);
    current.video.internalScale.set(s.internal_scale);
    current.video.windowWidth.set(static_cast<int>(s.window_width));
    current.video.windowHeight.set(static_cast<int>(s.window_height));
    current.video.windowMode.set(s.fullscreen ? 1 : 0);
    current.video.vsync.set(s.vsync);
    current.video.hudWide.set(s.hud_wide);
    current.video.pillarbox2d.set(s.pillarbox_2d);
    current.video.showFps.set(s.show_fps);
    current.video.frameRate.set(s.frame_rate);
    current.video.textureSmooth.set(s.texture_smooth);
    current.video.anisotropy.set(static_cast<int>(s.anisotropy));
    current.video.msaa.set(static_cast<int>(s.msaa));
    current.video.hudFilter.set(s.hud_filter);
    current.video.renderer.set(static_cast<AuroraBackend>(s.renderer));
    current.audio.masterVolume.set(s.volume);
    current.audio.musicVolume.set(s.music_volume);
    current.audio.sfxVolume.set(s.sfx_volume);
    current.audio.voiceVolume.set(s.voice_volume);
    current.gameplay.hdFont.set(s.hd_font);
    current.gameplay.subtitleBg.set(s.subtitle_bg);
    current.gameplay.subtitleSize.set(s.subtitle_size);
    current.gameplay.modelShine.set(s.model_shine);
    current.gameplay.nitpickTeamSelect.set(s.nitpick_team_select);
    current.gameplay.nitpickRingLod.set(s.nitpick_ring_lod);
    current.gameplay.skipIntro.set(s.skip_intro);
    current.gameplay.padLed.set(s.pad_led);
    current.gameplay.language.set(s.language);
    current.gameplay.buttonStyle.set(s.button_style);
    current.gameplay.mods.set(s.mods);
    current.gameplay.modsDisabled.set(s.mods_disabled);
    current.gameplay.directinput.set(s.directinput);
    current.gameplay.clearCacheOnExit.set(s.clear_cache_on_exit);
    current.backend.checkForUpdates.set(s.update_check);
    save_settings();
}

void apply_runtime_settings()
{
    apply_settings_bridge();
    sh::SettingsApplyRenderer();
}

void observe_runtime_settings()
{
    s_runtimeConnections.clear();
    auto& current = settings();
    current.registry.for_each([](borealis::config::VarBase& var) {
        s_runtimeConnections.push_back(var.on_change([] {
            apply_settings_bridge();
        }));
    });
    s_runtimeConnections.push_back(current.video.windowMode.on_change([](int mode) {
        aurora_set_fullscreen(mode != 0);
    }));
    s_runtimeConnections.push_back(current.video.windowWidth.on_change([] {
        s_windowSizeChanged = true;
    }));
    s_runtimeConnections.push_back(current.video.windowHeight.on_change([] {
        s_windowSizeChanged = true;
    }));
    s_runtimeConnections.push_back(current.video.vsync.on_change([](bool value) {
        aurora_enable_vsync(value);
    }));
    apply_runtime_settings();
}

void set_window_size(int width, int height)
{
    auto& video = settings().video;
    video.windowWidth.set(width);
    video.windowHeight.set(height);
    s_windowSizeChanged = true;
}

void set_frame_limit(int value)
{
    settings().video.maxFrameRate.set(value);
}

void update_settings()
{
    if (s_windowSizeChanged) {
        s_windowSizeChanged = false;
        const auto& video = settings().video;
        // aurora::window::set_window_size needs the new aurora; the recomp
        // fork resizes via SettingsApplyRenderer on the next frame instead.
        sh::SettingsApplyRenderer();
        (void)video;
    }
    settings().registry.update();
}

bool save_settings()
{
    const auto status = settings().registry.flush();
    if (!status) {
        Log.warn("Could not save settings: {}", status.message);
    }
    return static_cast<bool>(status);
}

void shutdown_settings()
{
    s_runtimeConnections.clear();
    s_windowSizeChanged = false;
    if (s_settings) {
        save_settings();
        s_settings.reset();
    }
}

} // namespace heroes
