#pragma once

#include <borealis/data.hpp>

#include <filesystem>
#include <string>

#if defined(__APPLE__)
#include <TargetConditionals.h>
#endif

#if defined(_WIN32) || (defined(__APPLE__) && !TARGET_OS_IOS && !TARGET_OS_TV && !TARGET_OS_MACCATALYST) || \
    (defined(__linux__) && !defined(__ANDROID__))
#define HEROES_CAN_OPEN_DATA_FOLDER 1
#else
#define HEROES_CAN_OPEN_DATA_FOLDER 0
#endif

#if (defined(__APPLE__) && TARGET_OS_IOS && !TARGET_OS_MACCATALYST) || defined(__ANDROID__)
#define HEROES_CAN_CHANGE_DATA_FOLDER 0
#else
#define HEROES_CAN_CHANGE_DATA_FOLDER 1
#endif

namespace heroes::data {

// Data folder for Sonic Heroes, adapted from Nookery's pc/include/acgc/data.hpp.
//
// Layout (relative to the active data folder):
//   config.json          typed settings (borealis::config)
//   SonicHeroes.ini      legacy settings (imported once, then kept for reference)
//   saves/               memory cards (MemoryCardA.raw, ...)
//   mods/                Dolphin texture packs + disc file replacements
//   texture_pack/        legacy alias of mods/ (kept for Dolphin pack compat)
//   game/                exported disc (sys/main.dol, files/...) — only in
//                        portable/exe-relative mode; on other platforms the
//                        export still goes next to the executable (see
//                        docs/nookery_port.md, "Data folder").
//   logs/                borealis::log files (cache folder)
//   initial_pipeline_cache.db, SonicHeroes.pak (shader seed + PC art)
//
// On Windows the default is the executable's folder (portable, like Nookery);
// elsewhere it is the SDL preference path (~/.local/share/Sonic Heroes on
// Linux, ~/Library/Application Support/Sonic Heroes on macOS).

using Paths = borealis::data::Paths;

borealis::data::MigrationRules migration_rules();
borealis::data::Manager& manager();
Paths initialize(const std::filesystem::path& userDirectoryOverride = {});
std::filesystem::path cache_path();
std::filesystem::path base_path_relative(const std::filesystem::path& path);
std::filesystem::path configured_data_path();
bool open_data_path();
borealis::data::Status set_custom_data_path(const std::filesystem::path& path);
bool reset_data_path();
bool is_default_data_path();
bool is_data_path_restart_pending();
std::string abbreviated_path_string(const std::filesystem::path& path);

} // namespace heroes::data
