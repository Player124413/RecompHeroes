#include "heroes/data.hpp"

#include "heroes/app_info.hpp"

#include <borealis/io.hpp>
#include <borealis/log.hpp>

#include <cstddef>
#include <cstring>
#include <string>

namespace heroes::data {
namespace {

constexpr borealis::Log Log{"heroes::data"};

std::string status_message(const borealis::data::Status& status) {
    using enum borealis::data::ErrorCode;

    std::string message;
    switch (status.code) {
        case None:
            return {};
        case NotInitialized:
            message = "Data folders have not been initialized.";
            break;
        case PreferencePathUnavailable:
            message = "The system data folder is unavailable.";
            break;
        case EmptyPath:
            message = "Choose a folder.";
            break;
        case CreateDirectoryFailed:
            message = "The selected folder could not be created.";
            break;
        case NotDirectory:
            message = "The selected path is not a folder.";
            break;
        case WriteProbeFailed:
            message = "The selected folder is not writable.";
            break;
        case WriteProbeCleanupFailed:
            message = "The selected folder could not be validated.";
            break;
        case DescriptorWriteFailed:
            message = "The data folder setting could not be saved.";
            break;
        case MigrationIncomplete:
            message = "Data migration could not be completed.";
            break;
        case OverrideActive:
            message = "The data folder is fixed by --user-dir for this session.";
            break;
        case Unsupported:
            message = "Changing the data folder is not supported on this platform.";
            break;
        case OpenFolderFailed:
            message = "The data folder could not be opened.";
            break;
    }

    if (!status.path.empty()) {
        message += " (" + borealis::io::fs_path_to_string(status.path) + ")";
    }
    if (status.systemError) {
        message += ": " + status.systemError.message();
    }
    return message;
}

bool operation_succeeded(const borealis::data::Status& status) {
    if (status) {
        return true;
    }
    const auto message = status_message(status);
    Log.warn("{}", message);
    return false;
}

void ensure_folder(const std::filesystem::path& path) {
    std::error_code ec;
    if (path.empty() || std::filesystem::is_directory(path, ec)) {
        return;
    }
    std::filesystem::create_directories(path, ec);
    if (ec) {
        Log.warn("Could not create folder {}: {}", borealis::io::fs_path_to_string(path), ec.message());
    }
}

bool legacy_folder_exists(const std::filesystem::path& name, const std::filesystem::path& primary) {
    std::error_code ec;
    const auto target = std::filesystem::weakly_canonical(primary, ec);
    for (const auto& candidate : { std::filesystem::current_path(ec) / name, base_path_relative(name) }) {
        ec.clear();
        if (candidate.empty() || !std::filesystem::is_directory(candidate, ec)) {
            continue;
        }
        if (std::filesystem::weakly_canonical(candidate, ec) != target) {
            return true;
        }
    }
    return false;
}

void ensure_folders() {
    const auto root = manager().active_data_path();
    ensure_folder(root / "saves");
    ensure_folder(root / "mods");
    // Dolphin texture packs also live in texture_pack/ for compat; only create
    // it when no legacy folder already shadows it (same rule as Nookery).
    if (!legacy_folder_exists("texture_pack", root / "texture_pack")) {
        ensure_folder(root / "texture_pack");
    }
    ensure_folder(manager().paths().cachePath);
    ensure_folder(manager().paths().cachePath / "logs");
}

} // namespace

borealis::data::MigrationRules migration_rules() {
    return {
        .directories = { "saves", "mods", "texture_pack", "game" },
        .files = {
            "config.json",
            "config.json.bad",
            "SonicHeroes.ini",
            "SonicHeroes.log",
            "perf.log",
            "renderer_errors.log",
        },
        .extensions = { ".gci" },
    };
}

borealis::data::Manager& manager() {
    static borealis::data::Manager instance{
        AppInfo,
        {
            .defaultPath =
                {
                    .useDocumentsOnIOS = true,
                    .useExecutableDirectoryOnWindows = true,
                },
            .legacyApps = {{.orgName = {}, .appName = "Sonic Heroes"}},
            .migration = migration_rules(),
        },
    };
    return instance;
}

Paths initialize(const std::filesystem::path& userDirectoryOverride) {
    const auto status = manager().initialize(userDirectoryOverride);
    if (!status && status.code != borealis::data::ErrorCode::MigrationIncomplete) {
        Log.fatal("Failed to initialize data folders: {}", status_message(status));
    }
    if (!status) {
        Log.warn("{} Migration will be retried on the next launch.", status_message(status));
    }
    Log.info("Data directory: {}", borealis::io::fs_path_to_string(manager().active_data_path()));
    ensure_folders();
    return manager().paths();
}

std::filesystem::path cache_path() {
    return manager().paths().cachePath;
}

std::filesystem::path base_path_relative(const std::filesystem::path& path) {
    return manager().base_path_relative(path);
}

std::filesystem::path configured_data_path() {
    return manager().configured_data_path();
}

bool open_data_path() {
    return operation_succeeded(manager().open_active_data_path());
}

borealis::data::Status set_custom_data_path(const std::filesystem::path& path) {
    auto status = manager().set_custom_data_path(path);
    operation_succeeded(status);
    return status;
}

bool reset_data_path() {
    return operation_succeeded(manager().reset_data_path());
}

bool is_default_data_path() {
    return manager().is_default_data_path();
}

bool is_data_path_restart_pending() {
    return manager().is_data_path_restart_pending();
}

std::string abbreviated_path_string(const std::filesystem::path& path) {
    return manager().abbreviated_path_string(path);
}

} // namespace heroes::data
