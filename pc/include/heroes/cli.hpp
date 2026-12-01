#pragma once

#include <borealis/cli.hpp>

#include <filesystem>
#include <string>

namespace heroes::cli {

// Command line for Sonic Heroes, adapted from Nookery's aurora_main.cpp
// (borealis::cli standard options + Heroes flags).
//
// Standard (borealis): --log-level, --log-dir, --user-dir, --console, --cvar.
// Heroes: --disc <image> (open without the launcher), --launcher (preview the
// launcher even when game/ exists), --precompile (build the shader cache and
// exit), --update-preview (update modal only), --team/--stage (debugHeroes
// picker bypass), --framelimit, --verbose, --profile.
// A positional argument is the exported game/ directory (legacy, like the
// current runtime/src/main.cpp).

struct CommandLine {
    borealis::cli::StandardOptions standard;
    std::string discPath;
    bool discPathExplicit = false;
    std::string gameDir; // positional, empty = <exe>/game
    bool launcher = false;
    bool precompile = false;
    bool updatePreview = false;
    bool verbose = false;
    bool profile = false;
    int framelimit = -1; // -1 = from settings, 0 = uncapped
    int team = -1;       // debugHeroes only
    int stage = -1;      // debugHeroes only
    int lang = -1;       // debugHeroes only (0 en 1 de 2 fr 3 es 4 it, this run only)
};

enum class ParseOutcome { Run, Exit, Failed };

ParseOutcome parse_command_line(int argc, char* argv[], CommandLine* out);

} // namespace heroes::cli
