#include "heroes/cli.hpp"

#include <borealis/log.hpp>
#include <cxxopts.hpp>

#include <cstdio>

namespace heroes::cli {
namespace {

constexpr borealis::Log Log{"heroes::cli"};

} // namespace

ParseOutcome parse_command_line(int argc, char* argv[], CommandLine* out)
{
    cxxopts::Options options{"Sonic Heroes", "Native PC recompilation of Sonic Heroes (GameCube)"};
    borealis::cli::add_standard_options(options);
    options.add_options()
        ("h,help", "Show this help")
        ("v,verbose", "Enable additional diagnostics",
            cxxopts::value<bool>()->default_value("false")->implicit_value("true"))
        ("disc", "Open an RVZ, ISO, GCM, CISO, GCZ, WIA or nkit image without the launcher",
            cxxopts::value<std::string>())
        ("launcher", "Preview the launcher even when game/ is installed",
            cxxopts::value<bool>()->default_value("false")->implicit_value("true"))
        ("precompile", "Build the shader cache and exit (used by the launcher)",
            cxxopts::value<bool>()->default_value("false")->implicit_value("true"))
        ("update-preview", "Show the update modal only (debug)",
            cxxopts::value<bool>()->default_value("false")->implicit_value("true"))
        ("profile", "Show performance diagnostics",
            cxxopts::value<bool>()->default_value("false")->implicit_value("true"))
        ("framelimit", "Software frame limit (0 = uncapped)", cxxopts::value<int>())
        ("team", "debugHeroes: start with team N (0..2)", cxxopts::value<int>())
        ("stage", "debugHeroes: start at stage N", cxxopts::value<int>())
        ("lang", "debugHeroes: language for this run (0 en 1 de 2 fr 3 es 4 it)",
            cxxopts::value<int>())
        ("game", "Exported game directory (positional, default <exe>/game)",
            cxxopts::value<std::string>());

    cxxopts::ParseResult parsed;
    try {
        parsed = options.parse(argc, argv);
    } catch (const cxxopts::exceptions::exception& e) {
        Log.error("Command line: {}", e.what());
        std::fprintf(stderr, "%s\n", options.help().c_str());
        return ParseOutcome::Failed;
    }

    if (parsed.count("help")) {
        std::fprintf(stderr, "%s\n", options.help().c_str());
        return ParseOutcome::Exit;
    }

    out->standard = borealis::cli::StandardOptions{};
    try {
        out->standard = borealis::cli::parse(parsed);
    } catch (const cxxopts::exceptions::exception& e) {
        Log.error("Command line: {}", e.what());
        return ParseOutcome::Failed;
    }
    out->verbose = parsed["verbose"].as<bool>();
    out->profile = parsed["profile"].as<bool>();
    out->launcher = parsed["launcher"].as<bool>();
    out->precompile = parsed["precompile"].as<bool>();
    out->updatePreview = parsed["update-preview"].as<bool>();
    if (parsed.count("disc")) {
        out->discPath = parsed["disc"].as<std::string>();
        out->discPathExplicit = true;
    }
    if (parsed.count("framelimit")) {
        out->framelimit = parsed["framelimit"].as<int>();
    }
    if (parsed.count("team")) {
        out->team = parsed["team"].as<int>();
    }
    if (parsed.count("stage")) {
        out->stage = parsed["stage"].as<int>();
    }
    if (parsed.count("lang")) {
        out->lang = parsed["lang"].as<int>();
    }
    if (parsed.count("game")) {
        out->gameDir = parsed["game"].as<std::string>();
    } else if (parsed.unmatched().size() == 1) {
        // Legacy positional game/ path (runtime/src/main.cpp).
        out->gameDir = parsed.unmatched().front();
    } else if (parsed.unmatched().size() > 1) {
        Log.error("Command line: unexpected arguments");
        std::fprintf(stderr, "%s\n", options.help().c_str());
        return ParseOutcome::Failed;
    }

    return ParseOutcome::Run;
}

} // namespace heroes::cli
