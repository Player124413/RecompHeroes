#include "heroes/ui/ui.hpp"
#include "heroes/ui/menu_bar.hpp"
#include "heroes/ui/localization.hpp"
#include "heroes/ui/theme.hpp"
#include <borealis/ui/input.hpp>
#include <borealis/io.hpp>
#include <borealis/log.hpp>
#include <aurora/aurora.h>
#include <aurora/input.hpp>
#include <aurora/rmlui.hpp>

constexpr borealis::Log Log{"heroes::ui"};

// Set to 0 by the MenuBar Quit action; the host main loop (runtime/src/main.cpp)
// polls this to shut down. Defined here so the UI layer links standalone;
// main.cpp declares it extern and owns the shutdown sequence.
extern "C" int g_pc_running = 1;

namespace heroes::ui {
using namespace borealis::ui;

namespace {
bool sInitialized = false;
bool sWasPausingGame = false;
float sDisplayScale = 0.0f;
bool sControllerInput = false;
aurora::input::LayerId sMenuLayer = aurora::input::kInvalidLayerId;

bool load_ui_fonts() {
    // Heroes ships Nunito (same family as the in-game HD font) plus Material
    // Symbols for icons. Nookery uses OpenSans; the family name is the only
    // difference (see pc/res/rml/theme.rcss).
    const std::string bodyPath = borealis::io::fs_path_to_string(resource_path("fonts/Nunito.ttf"));
    const std::string bodyBoldPath = borealis::io::fs_path_to_string(resource_path("fonts/Nunito-Bold.ttf"));
    const std::string headingPath = bodyBoldPath;
    const std::string symbolsPath =
        borealis::io::fs_path_to_string(resource_path("fonts/MaterialSymbolsRounded-Regular.ttf"));

    const bool bodyLoaded =
        Rml::LoadFontFace(bodyPath, "Heroes Body", Rml::Style::FontStyle::Normal, Rml::Style::FontWeight::Normal, true);
    const bool bodyBoldLoaded = Rml::LoadFontFace(bodyBoldPath, "Heroes Body", Rml::Style::FontStyle::Normal,
                                                  Rml::Style::FontWeight::Bold, false);
    const bool headingLoaded = Rml::LoadFontFace(headingPath, "Heroes Heading", Rml::Style::FontStyle::Normal,
                                                 Rml::Style::FontWeight::Bold, false);
    const bool symbolsLoaded = Rml::LoadFontFace(symbolsPath, "Material Symbols Rounded", Rml::Style::FontStyle::Normal,
                                                 Rml::Style::FontWeight::Normal, false);
    if (!bodyLoaded || !bodyBoldLoaded || !headingLoaded || !symbolsLoaded) {
        Log.error("Could not load the bundled Sonic Heroes UI fonts");
        return false;
    }

    Log.info("Loaded bundled Sonic Heroes UI fonts");
    return true;
}

void sync_pause_state() {
    // The recompiled game has no g_pc_paused flag (Nookery pauses the decomp
    // loop). The host menu simply obscures the game; the game thread keeps
    // running. Kept for API parity with Nookery's ui.cpp.
    const bool shouldPause = any_document_visible();
    if (sWasPausingGame != shouldPause) {
        Log.info("Host menu {}; gameplay {}", shouldPause ? "opened" : "closed", shouldPause ? "paused" : "resumed");
    }
    sWasPausingGame = shouldPause;
}

aurora::input::EventResult menu_event(const aurora::input::InputEvent& event, void*) {
    sControllerInput = event.source.kind == aurora::input::InputSource::Kind::Controller;
    const auto* key = event.payload.get_if<aurora::input::InputEvent::KeyChanged>();
    if (key && key->scancode == SDL_SCANCODE_ESCAPE && key->pressed && !key->repeat && !any_document_visible() &&
        !sWasPausingGame) {
        if (auto* document = top_document()) {
            document->element()->DispatchEvent(kNavCommandEvent,
                                               { { "command", Rml::Variant{ static_cast<int>(NavCommand::Menu) } } });
            return aurora::input::EventResult::Consume;
        }
    }
    return aurora::input::EventResult::Pass;
}
} // namespace

bool initialize() noexcept {
    if (sInitialized) {
        return true;
    }
    if (!aurora::rmlui::is_initialized() || !load_ui_fonts()) {
        return false;
    }
    localization::load();
    if (!borealis::ui::initialize()) {
        return false;
    }
    input::apply_settings({ .menuChord = true, .menuTap = true });
    theme::attach(aurora::rmlui::get_context());
    sMenuLayer = aurora::input::register_layer(
        { .label = "heroes.menu", .priority = aurora::input::kRmlUiLayerPriority + 1, .onEvent = menu_event });
    sInitialized = true;
    push_document(std::make_unique<MenuBar>(), false);
    return true;
}

bool initialized() noexcept {
    return sInitialized && aurora::rmlui::is_initialized() && aurora::rmlui::get_context();
}

void shutdown() noexcept {
    theme::detach();
    aurora::input::unregister_layer(sMenuLayer);
    sMenuLayer = aurora::input::kInvalidLayerId;
    borealis::ui::shutdown();
    localization::shutdown();
    sWasPausingGame = false;
    sDisplayScale = 0.0f;
    sInitialized = false;
}

void handle_event(const SDL_Event& event) noexcept {
    if (!initialized()) {
        return;
    }
    borealis::ui::handle_event(event);
    sync_pause_state();
}

void update() noexcept {
    if (!initialized()) {
        return;
    }
    const float displayScale = aurora_get_window_size().scale;
    if (displayScale != sDisplayScale) {
        sDisplayScale = displayScale;
        borealis::ui::apply_scale();
    }
    borealis::ui::update();
    theme::update();
    sync_pause_state();
}

bool dispatching_controller_input() noexcept {
    return sControllerInput;
}
} // namespace heroes::ui
