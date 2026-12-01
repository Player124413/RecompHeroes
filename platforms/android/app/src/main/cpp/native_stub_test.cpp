// Self-test for the native stub. Built and run on desktop in CI (job "smoke-stub")
// and locally:
//   cmake -S platforms/android/app/src/main/cpp -B build-smoke && cmake --build build-smoke
//   ./build-smoke/heroes_stub_test
#include <iostream>
#include <string>

namespace heroes::stub {
std::string game_id();
std::string description();
std::string build_tag();
std::string status_line();
}

static int g_failures = 0;
static void check(bool condition, const char* label) {
    std::cerr << "[stub-check] " << label << ": " << (condition ? "OK" : "FAIL") << '\n';
    if (!condition) {
        ++g_failures;
    }
}

int main() {
    check(heroes::stub::game_id() == "G9SE8P", "game id is the NTSC-U dump");
    check(heroes::stub::description().find("stub") != std::string::npos, "description marks itself as stub");
    check(heroes::stub::build_tag() == "0.1.0-stub", "build tag matches versionName");
    check(heroes::stub::status_line().find(heroes::stub::game_id()) != std::string::npos,
          "status line carries the game id");
    check(!heroes::stub::status_line().empty(), "status line is non-empty");
    if (g_failures != 0) {
        std::cerr << "heroes_stub_test: " << g_failures << " failure(s)\n";
        return 1;
    }
    std::cerr << "heroes_stub_test OK\n";
    return 0;
}
