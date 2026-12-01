#include "heroes/ui/theme.hpp"

#include "heroes/settings.hpp"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/StyleTypes.h>
#include <RmlUi/Core/TypeConverter.h>

#include <array>
#include <ctime>
#include <string_view>
#include <vector>

namespace heroes::ui::theme {
namespace {

struct Token {
    const char* name;
    Rml::String day;
    Rml::String night;
};

constexpr int kNightStartMinutes = 20 * 60;
constexpr int kDayStartMinutes = 6 * 60;

// Palette tokens mirrored from pc/res/rml/theme.rcss. Keep in sync when the
// stylesheet changes (same rule as Nookery's pc/src/ui/theme.cpp).
std::array kPalette = {
    Token{"--color-background", {}, {}},
    Token{"--color-surface", {}, {}},
    Token{"--color-surface-border", {}, {}},
    Token{"--color-surface-raised", {}, {}},
    Token{"--color-surface-sunken", {}, {}},
    Token{"--color-divider", {}, {}},
    Token{"--color-text", {}, {}},
    Token{"--color-text-muted", {}, {}},
    Token{"--color-text-faint", {}, {}},
    Token{"--color-text-strong", {}, {}},
    Token{"--color-text-on-accent", {}, {}},
    Token{"--color-heading", {}, {}},
    Token{"--color-warning", {}, {}},
    Token{"--color-control", {}, {}},
    Token{"--color-control-strong", {}, {}},
    Token{"--color-highlight", {}, {}},
    Token{"--color-selected", {}, {}},
    Token{"--color-pressed", {}, {}},
    Token{"--color-accent", {}, {}},
    Token{"--color-accent-bright", {}, {}},
    Token{"--color-shadow", {}, {}},
    Token{"--color-shadow-soft", {}, {}},
    Token{"--color-scroll-track", {}, {}},
    Token{"--color-scroll-thumb", {}, {}},
    Token{"--color-positive", {}, {}},
    Token{"--color-positive-soft", {}, {}},
    Token{"--color-modified", {}, {}},
    Token{"--color-status-bad", {}, {}},
    Token{"--color-status-info", {}, {}},
    Token{"--color-modal-button", {}, {}},
    Token{"--color-modal-button-text", {}, {}},
    Token{"--color-modal-button-text-strong", {}, {}},
    Token{"--color-modal-button-hover", {}, {}},
    Token{"--color-modal-button-active", {}, {}},
    Token{"--color-pattern-tint", {}, {}},
};

bool sStarted = false;
bool sNight = false;
Rml::Context* sContext = nullptr;
std::array<Rml::Colourb, 2> sBackground{};

void load_palette(Rml::Context& context)
{
    // RmlUi resolves the stylesheet so the RCSS remains the sole source of
    // theme values. This hidden probe never joins the interactive stack.
    auto* probe = context.LoadDocumentFromMemory(R"(<rml><head>
        <link type="text/rcss" href="res/rml/theme.rcss" />
        </head><body /></rml>)");
    if (!probe) {
        return;
    }
    probe->SetProperty("background-color", "var(--color-background)");
    for (int night = 0; night < 2; ++night) {
        probe->SetClassNames(night ? "theme-night" : "theme-day");
        probe->UpdateDocument();
        for (auto& token : kPalette) {
            if (const auto* property = probe->GetProperty(token.name)) {
                (night ? token.night : token.day) = property->Get<Rml::String>();
            }
        }
        sBackground[night] = probe->GetProperty<Rml::Colourb>("background-color");
    }
    probe->Close();
}

bool night_at(int minutes)
{
    return minutes >= kNightStartMinutes || minutes < kDayStartMinutes;
}

int local_minutes()
{
    const std::time_t now = std::time(nullptr);
    std::tm tm{};
#if defined(_WIN32)
    localtime_s(&tm, &now);
#else
    localtime_r(&now, &tm);
#endif
    return tm.tm_hour * 60 + tm.tm_min;
}

void apply_palette(Rml::Element& element, bool night)
{
    for (const Token& token : kPalette) {
        element.SetProperty(token.name, night ? token.night : token.day);
    }
}

void switch_palette(bool night)
{
    const bool changed = night != sNight;
    sNight = night;
    if (changed && sContext != nullptr) {
        apply_palette(*sContext->GetRootElement(), sNight);
    }
}

} // namespace

void attach(Rml::Context* context) noexcept
{
    if (context == nullptr || context == sContext) {
        return;
    }
    sContext = context;
    load_palette(*sContext);
    sContext->GetRootElement()->SetProperty("color", "var(--color-text)");
    if (!sStarted) {
        update();
    }
    apply_palette(*sContext->GetRootElement(), sNight);
}

void detach() noexcept
{
    sContext = nullptr;
}

void update() noexcept
{
    const InterfaceTheme theme = settings().video.theme.get();
    const bool dynamic = theme == InterfaceTheme::Dynamic;
    const bool night = dynamic ? night_at(local_minutes()) : theme == InterfaceTheme::Night;
    if (!sStarted) {
        sStarted = true;
        switch_palette(night);
        return;
    }
    switch_palette(night);
}

Rml::Colourb background() noexcept
{
    if (!sStarted) {
        update();
    }
    return sBackground[sNight ? 1 : 0];
}

} // namespace heroes::ui::theme
