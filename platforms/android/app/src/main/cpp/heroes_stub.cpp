// Native stub for the Android APK pipeline.
//
// The recompiled game (ppc/, generated from the user's own disc) is NOT in the
// repository, so the APK cannot ship the engine yet. This stub implements the
// same native entry points the APK expects, so the packaging workflow can be
// built, tested and audited before the real engine lands. Swap these sources
// for the real runtime when porting to Android (see platforms/android/README.md).
#include <string>

namespace heroes::stub {

constexpr const char* kGameId = "G9SE8P";      // GameCube NTSC-U
constexpr const char* kBuildTag = "0.1.0-stub";

std::string game_id() {
    return kGameId;
}

std::string description() {
    return "Sonic Heroes Recomp - Android stub build (native game not linked yet)";
}

std::string build_tag() {
    return kBuildTag;
}

// One-line status shown on screen and used by the APK smoke checks.
std::string status_line() {
    return description() + " | game_id=" + std::string(kGameId) +
           " | build=" + std::string(kBuildTag);
}

} // namespace heroes::stub
