#pragma once

#include <borealis/app_info.hpp>

namespace heroes {

// Application identity for borealis modules (data folders, update checks, logs).
// Adapted from Nookery's pc/include/acgc/app_info.hpp.
//
// orgName is empty: HeroesRecomp has no vendor org (data lives next to the
// executable on Windows, see heroes::data). githubOwner/githubRepo drive
// borealis::update checks and point at the *releases* repository — the same
// one the built-in updater checks (runtime/src/updater.cpp, kLatestApi).
// Verified 2026-12-01: projectarchangelrecomped/RecompHeroes has releases;
// Player124413/RecompHeroes (this working repo) has none.
inline constexpr borealis::AppInfo AppInfo{
    .orgName = {},
    .appName = "Sonic Heroes",
    .githubOwner = "projectarchangelrecomped",
    .githubRepo = "RecompHeroes",
    .discordApplicationId = {},
};

} // namespace heroes
