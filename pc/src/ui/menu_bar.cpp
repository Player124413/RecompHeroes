#include "heroes/ui/menu_bar.hpp"

#include "heroes/ui/settings.hpp"
#include <borealis/ui/modal.hpp>
#include "heroes/ui/localization.hpp"
#include "heroes/ui/ui.hpp"

#include <SDL3/SDL_events.h>

extern "C" int g_pc_running;

namespace heroes::ui {
using namespace borealis::ui;

MenuBar::MenuBar() {
    build_tabs();
}

void MenuBar::build_tabs() {
    mTabBar->add_tab(localization::get("common.settings"), [this] { push(std::make_unique<SettingsWindow>()); });
    mTabBar->add_tab(localization::get("menu.controls"), [this] { push(std::make_unique<SettingsWindow>()); }); // TODO(controller-config)
    mTabBar->add_tab(localization::get("common.quit"), [this] {
        mTabBar->set_active_tab(-1);
        push(std::make_unique<Modal>(Modal::Props{
            .title = escape(localization::get("menu.quit.title")),
            .bodyRml = escape(localization::get("menu.quit.warning")),
            .actions = {
                {localization::get("common.cancel"), [](Modal& modal) { modal.pop(); }},
                {localization::get("common.quit"), [](Modal& modal) {
                    modal.pop();
                    g_pc_running = 0;
                    // Quit like the window close button: aurora maps SDL_EVENT_QUIT to AURORA_EXIT;
                    // the render thread notices, DevicesUpdate flushes the memory card and exits.
                    SDL_Event quit{};
                    quit.type = SDL_EVENT_QUIT;
                    SDL_PushEvent(&quit);
                },},
            },
            .onDismiss = [](Modal& modal) { modal.pop(); },
            .variant = "light",
            .icon = "warning",
        }));
    });
}
} // namespace heroes::ui
