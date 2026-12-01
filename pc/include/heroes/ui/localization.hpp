#pragma once

#include <RmlUi/Core/Types.h>
#include <fmt/format.h>

#include <string_view>

namespace heroes::ui::localization {

// Loads res/lang/en.json plus the preferred OS locale (ru, de, fr, es, it).
// Adapted from Nookery's pc/include/acgc/ui/localization.hpp; unlike Nookery
// (English only), Heroes enables locale detection because the launcher ships
// in five game languages plus Russian UI.
void load() noexcept;
void shutdown() noexcept;

[[nodiscard]] Rml::String get(std::string_view key) noexcept;

template <typename... Args>
[[nodiscard]] Rml::String format(std::string_view key, Args&&... args) noexcept
{
    try {
        return fmt::vformat(get(key), fmt::make_format_args(args...));
    } catch (const fmt::format_error&) {
        return get(key);
    }
}

} // namespace heroes::ui::localization
