#include <borealis/ui/component.hpp>
#include <borealis/ui/button.hpp>
#include "heroes/ui/settings.hpp"
#include "heroes/ui/scrolling_background.hpp"

#include "heroes/data.hpp"
#include "heroes/settings.hpp"
// Heroes texture packs live in mods/ (Dolphin DDS/PNG + disc file replacements).
// The game loads them via sh::ModsMenuInit/LoadTextures; the Settings UI
// exposes the mods folder path instead of a Nookery-style texture_replacements API.
#include "heroes/ui/bool_button.hpp"
#include <borealis/ui/config.hpp>
#include <borealis/ui/dropdown_button.hpp>
#include <borealis/ui/modal.hpp>
#include "heroes/ui/number_button.hpp"
#include <borealis/ui/pane.hpp>
#include "heroes/ui/localization.hpp"

#include "borealis/io.hpp"

#include <aurora/gfx.h>
#include "lib/GXRuntime/graphics/aurora/lib/window.hpp" // aurora::window::get_sdl_window

#include <SDL3/SDL_dialog.h>
#include <SDL3/SDL_init.h>
#include <SDL3/SDL_misc.h>
#include <SDL3/SDL_video.h>

#include <algorithm>
#include <array>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace heroes::ui {
using namespace borealis::ui;

namespace {

void add_bool(Pane& left, Pane& right, borealis::config::Var<bool>& variable, Rml::String label, Rml::String help) {
    left.register_control(left.add_child<BoolButton>(bind(variable,
                                                          {
                                                              .key = std::move(label),
                                                          })),
                          right, [help = std::move(help)](Pane& pane) { pane.add_text(help); });
}

constexpr std::array kUiScales = { 50, 75, 0, 125, 150, 175, 200 };

Rml::String ui_scale_label(int percent) {
    return percent == 0 ? localization::get("settings.video.ui_scale.automatic") : std::to_string(percent) + "%";
}

Rml::String renderer_label(AuroraBackend renderer) {
    switch (renderer) {
        case BACKEND_AUTO:
            return localization::get("settings.video.renderer.automatic");
        case BACKEND_D3D11:
            return "Direct3D 11";
        case BACKEND_D3D12:
            return "Direct3D 12";
        case BACKEND_METAL:
            return "Metal";
        case BACKEND_VULKAN:
            return "Vulkan";
        case BACKEND_OPENGL:
            return "OpenGL";
        case BACKEND_OPENGLES:
            return "OpenGL ES";
        case BACKEND_WEBGPU:
            return "WebGPU";
        case BACKEND_NULL:
            break;
    }
    return localization::get("settings.video.renderer.automatic");
}

#if HEROES_HAS_WINDOW_CONTROLS
struct ResolutionPreset {
    int width;
    int height;
    bool desktop = false;
};

bool same_resolution(const ResolutionPreset& preset, int width, int height) {
    return preset.width == width && preset.height == height;
}

std::vector<ResolutionPreset> available_resolution_presets() {
    SDL_DisplayID display = SDL_GetDisplayForWindow(aurora::window::get_sdl_window());
    if (display == 0) {
        display = SDL_GetPrimaryDisplay();
    }
    const SDL_DisplayMode* mode = SDL_GetDesktopDisplayMode(display);

    /* Presets larger than the desktop would persist an off-screen window. */
    std::vector<ResolutionPreset> presets;
    for (const WindowResolution& resolution : kWindowResolutions) {
        if (mode == nullptr || (resolution.width <= mode->w && resolution.height <= mode->h)) {
            presets.push_back({ resolution.width, resolution.height });
        }
    }
    if (mode != nullptr) {
        const auto match = std::find_if(presets.begin(), presets.end(), [mode](const ResolutionPreset& preset) {
            return same_resolution(preset, mode->w, mode->h);
        });
        if (match != presets.end()) {
            match->desktop = true;
        } else {
            presets.push_back({ mode->w, mode->h, true });
        }
    }

    std::sort(presets.begin(), presets.end(), [](const ResolutionPreset& lhs, const ResolutionPreset& rhs) {
        return lhs.width < rhs.width || (lhs.width == rhs.width && lhs.height < rhs.height);
    });
    return presets;
}

Rml::String resolution_label(const ResolutionPreset& preset) {
    Rml::String label = std::to_string(preset.width) + " x " + std::to_string(preset.height);
    if (preset.desktop) {
        label += localization::get("settings.video.resolution.desktop_suffix");
    }
    return label;
}

struct ResolutionEditorState {
    int width;
    int height;
    bool custom;
};

class ResolutionDropdown final : public DropdownButton {
  public:
    ResolutionDropdown(Rml::Element* parent, std::vector<ResolutionPreset> presets,
                       std::shared_ptr<ResolutionEditorState> state)
        : DropdownButton(parent, make_props(std::move(presets), std::move(state))) {
    }

  private:
    static Props make_props(std::vector<ResolutionPreset> presets, std::shared_ptr<ResolutionEditorState> state) {
        Props props;
        for (const auto& preset : presets) {
            props.options.push_back({ resolution_label(preset) });
        }
        props.options.push_back({ localization::get("settings.video.resolution.custom") });
        props.getValue = [presets, state] {
            if (!state->custom) {
                for (int i = 0; i < static_cast<int>(presets.size()); ++i) {
                    if (same_resolution(presets[i], state->width, state->height)) {
                        return i;
                    }
                }
            }
            return static_cast<int>(presets.size());
        };
        props.setValue = [presets = std::move(presets), state = std::move(state)](int selected) {
            if (selected >= 0 && selected < static_cast<int>(presets.size())) {
                state->width = presets[selected].width;
                state->height = presets[selected].height;
                state->custom = false;
            } else if (selected == static_cast<int>(presets.size())) {
                // Keep width/height so Custom starts from the last selection.
                state->custom = true;
            }
        };
        return props;
    }
};

class ConditionalNumberButton final : public NumberButton {
  public:
    ConditionalNumberButton(Rml::Element* parent, NumberButton::Props props, std::function<bool()> isVisible)
        : NumberButton(parent, std::move(props)), mIsVisible(std::move(isVisible)) {
        update_visibility();
    }

    void update() override {
        update_visibility();
        NumberButton::update();
    }

    void commit_pending_edit() {
        update();
    }

  private:
    void update_visibility() {
        const bool visible = !mIsVisible || mIsVisible();
        if (visible == mVisible) {
            return;
        }
        mVisible = visible;
        if (visible) {
            mRoot->RemoveProperty(Rml::PropertyId::Display);
        } else {
            mRoot->SetProperty(Rml::PropertyId::Display, Rml::Style::Display::None);
        }
    }

    std::function<bool()> mIsVisible;
    bool mVisible = true;
};
#endif // HEROES_HAS_WINDOW_CONTROLS

#if HEROES_CAN_CHANGE_DATA_FOLDER

Rml::String data_folder_error_message(const borealis::data::Status& status) {
    using enum borealis::data::ErrorCode;
    Rml::String message;
    switch (status.code) {
        case NotInitialized:
            message = localization::get("settings.data.error.not_initialized");
            break;
        case PreferencePathUnavailable:
            message = localization::get("settings.data.error.system_path_unavailable");
            break;
        case EmptyPath:
            message = localization::get("settings.data.error.empty_path");
            break;
        case CreateDirectoryFailed:
            message = localization::get("settings.data.error.create_failed");
            break;
        case NotDirectory:
            message = localization::get("settings.data.error.not_directory");
            break;
        case WriteProbeFailed:
            message = localization::get("settings.data.error.not_writable");
            break;
        case WriteProbeCleanupFailed:
            message = localization::get("settings.data.error.validation_failed");
            break;
        case DescriptorWriteFailed:
            message = localization::get("settings.data.error.save_failed");
            break;
        case MigrationIncomplete:
            message = localization::get("settings.data.error.migration_incomplete");
            break;
        case OverrideActive:
            message = localization::get("settings.data.error.override_active");
            break;
        case Unsupported:
            message = localization::get("settings.data.error.unsupported");
            break;
        case OpenFolderFailed:
            message = localization::get("settings.data.error.open_failed");
            break;
        case None:
            message = localization::get("settings.data.error_fallback");
            break;
    }

    if (!status.path.empty()) {
        message = localization::format("settings.data.error.with_path", message,
                                       borealis::io::fs_path_to_string(status.path));
    }
    if (status.systemError) {
        message = localization::format("settings.data.error.with_system_error", message, status.systemError.message());
    }
    return message;
}

/* Live view of the configured data folder plus the pending-restart notice. */
class DataFolderPathText : public Component {
  public:
    explicit DataFolderPathText(Rml::Element* parent) : Component(append(parent, "div")) {
    }

    void update() override {
        Rml::String rml = escape(localization::get("settings.data.current_folder")) + "<br/>" +
                          escape(data::abbreviated_path_string(data::configured_data_path()));
        if (data::is_data_path_restart_pending()) {
            rml += "<br/><br/>" + escape(localization::get("settings.data.restart_pending"));
        }
        if (rml != mCurrentRml) {
            mRoot->SetInnerRML(rml);
            mCurrentRml = rml;
        }
        Component::update();
    }

  private:
    Rml::String mCurrentRml;
};

void show_data_folder_error_modal(std::string_view message) {
    auto dismiss = [](Modal& modal) { modal.pop(); };
    push_document(std::make_unique<Modal>(Modal::Props{
        .title = escape(localization::get("settings.data.error_title")),
        .bodyRml = escape(message),
        .actions = {
            ModalAction{
                .label = localization::get("common.ok"),
                .onPressed = dismiss,
            },
        },
        .onDismiss = dismiss,
        .icon = "warning",
    }));
    if (auto* doc = top_document()) {
        doc->focus();
    }
}
#endif // HEROES_CAN_CHANGE_DATA_FOLDER

constexpr const char* kTexturePackUrl =
    "https://github.com/Player124413/RecompHeroes"; // TODO: link to Heroes texture-pack docs

void show_open_url_modal(const char* url) {
    auto dismiss = [](Modal& modal) { modal.pop(); };
    push_document(std::make_unique<Modal>(Modal::Props{
        .title = escape(localization::get("settings.open_url.title")),
        .bodyRml = escape(localization::get("settings.open_url.body")) + "<div class=\"modal-url\">" +
                   escape(url) + "</div>",
        .actions = {
            ModalAction{
                .label = localization::get("common.cancel"),
                .onPressed = dismiss,
            },
            ModalAction{
                .label = localization::get("settings.open_url.open"),
                .onPressed = [url](Modal& modal) {
                    modal.pop();
                    SDL_OpenURL(url);
                },
            },
        },
        .onDismiss = dismiss,
        .variant = "light",
    }));
    if (auto* doc = top_document()) {
        doc->focus();
    }
}

#if HEROES_CAN_CHANGE_DATA_FOLDER
void apply_data_folder_selection(void* userdata) {
    std::unique_ptr<std::string> selection(static_cast<std::string*>(userdata));

    const auto status = data::set_custom_data_path(borealis::io::fs_path_from_utf8(*selection));
    if (status) {
        return;
    }
    show_data_folder_error_modal(data_folder_error_message(status));
}

/* SDL may invoke dialog callbacks off the main thread; the UI (and the
 * descriptor write it triggers) must run on it. */
void data_folder_dialog_callback(void*, const char* const* filelist, int) {
    if (filelist == nullptr || filelist[0] == nullptr) {
        return; /* Canceled or failed; nothing to apply. */
    }

    auto selection = std::make_unique<std::string>(filelist[0]);
    if (SDL_RunOnMainThread(&apply_data_folder_selection, selection.get(), false)) {
        selection.release();
    }
}

#endif // HEROES_CAN_CHANGE_DATA_FOLDER

} // namespace

SettingsWindow::SettingsWindow()
    : Window({ .styleSheets = { "res/rml/scrolling_background.rcss" }, .background = scrolling_background }) {
    add_tab(localization::get("settings.tabs.general"), [this](Rml::Element* content) {
        auto& current = settings();
        auto& left = add_child<Pane>(content, Pane::Type::Controlled);
        auto& right = add_child<Pane>(content, Pane::Type::Uncontrolled);

#if HEROES_CAN_CHANGE_DATA_FOLDER
        left.add_section(localization::get("settings.data.section"));
        left.register_control(
            left.add_select_button({
                .key = localization::get("settings.data.folder"),
                .getValue = [] { return Rml::String(data::abbreviated_path_string(data::configured_data_path())); },
                .isModified = [] { return data::is_data_path_restart_pending(); },
            }),
            right, [](Pane& pane) {
                pane.add_text(localization::get("settings.data.help"));
                pane.add_child<DataFolderPathText>();
#if HEROES_CAN_OPEN_DATA_FOLDER
                pane.add_button(localization::get("settings.data.open")).on_pressed([] { data::open_data_path(); });
#endif
                pane.add_button(localization::get("settings.data.change")).on_pressed([] {
                    const std::string current = borealis::io::fs_path_to_string(data::configured_data_path());
                    SDL_ShowOpenFolderDialog(&data_folder_dialog_callback, nullptr, aurora::window::get_sdl_window(),
                                             current.empty() ? nullptr : current.c_str(), false);
                });
                pane.add_button(ControlledButton::Props{
                                    .text = localization::get("settings.data.reset"),
                                    .isDisabled = [] { return data::is_default_data_path(); },
                                })
                    .on_pressed([] { data::reset_data_path(); });
                pane.add_text(localization::get("settings.data.change_help"));
            });
#endif

        left.add_section(localization::get("settings.startup.section"));
        add_bool(left, right, current.backend.skipPrelaunch, localization::get("settings.startup.skip_prelaunch"),
                 localization::get("settings.startup.skip_prelaunch_help"));
        add_bool(left, right, current.backend.checkForUpdates, localization::get("settings.startup.check_updates"),
                 localization::get("settings.startup.check_updates_help"));
    });

#if HEROES_HAS_WINDOW_CONTROLS
    /* Created once per window, outside the tab builder, so rebuilding the tab
     * on activation does not discard staged, un-applied resolution edits. */
    const auto resolutionPresets = available_resolution_presets();
    auto& video = settings().video;
    const bool currentIsPreset =
        std::any_of(resolutionPresets.begin(), resolutionPresets.end(), [&video](const ResolutionPreset& preset) {
            return same_resolution(preset, video.windowWidth.get(), video.windowHeight.get());
        });
    auto resolutionState = std::make_shared<ResolutionEditorState>(ResolutionEditorState{
        .width = video.windowWidth.get(),
        .height = video.windowHeight.get(),
        .custom = !currentIsPreset,
    });
#endif
    const auto rendererBackends = available_renderer_backends();

    add_tab(localization::get("settings.tabs.video"), [this,
#if HEROES_HAS_WINDOW_CONTROLS
                                                       resolutionPresets, resolutionState,
#endif
                                                       rendererBackends](Rml::Element* content) {
        auto& current = settings();
        auto& left = add_child<Pane>(content, Pane::Type::Controlled);
        auto& right = add_child<Pane>(content, Pane::Type::Uncontrolled);

        left.add_section(localization::get("settings.video.display_section"));
        left.register_control(
            left.add_select_button({
                .key = localization::get("settings.video.renderer"),
                .getValue = [&current] { return renderer_label(current.video.renderer.get()); },
                .isModified = [&current] { return current.video.renderer.modified(); },
            }),
            right, [&current, rendererBackends](Pane& pane) {
                for (const AuroraBackend renderer : rendererBackends) {
                    pane
                        .add_button(ControlledButton::Props{
                            .text = renderer_label(renderer),
                            .isSelected = [&current, renderer] { return current.video.renderer.get() == renderer; },
                        })
                        .on_pressed([&current, renderer] { current.video.renderer.set(renderer); });
                }
                pane.add_text(localization::get("settings.video.renderer_help"));
            });

#if HEROES_HAS_WINDOW_CONTROLS
        left.register_control(left.add_child<BoolButton>(BoolButton::Props{
                                  .key = localization::get("settings.video.fullscreen"),
                                  .getValue = [&current] { return current.video.windowMode.get() != 0; },
                                  .setValue = [&current](bool value) { current.video.windowMode.set(value ? 1 : 0); },
                                  .isModified = [&current] { return current.video.windowMode.modified(); },
                              }),
                              right,
                              [](Pane& pane) { pane.add_text(localization::get("settings.video.fullscreen_help")); });
#endif

#if HEROES_HAS_WINDOW_CONTROLS
        add_bool(left, right, current.video.vsync, localization::get("settings.video.vsync"),
                 localization::get("settings.video.vsync_help"));
#endif
        add_bool(left, right, current.video.hudWide, localization::get("settings.video.hud_at_edges"),
                 localization::get("settings.video.hud_at_edges_help"));

#if HEROES_HAS_WINDOW_CONTROLS
        left.register_control(left.add_select_button({
                                  .key = localization::get("settings.video.window_size"),
                                  .getValue =
                                      [&current, resolutionState] {
                                          Rml::String value = std::to_string(resolutionState->width) + " x " +
                                                              std::to_string(resolutionState->height);
                                          if (resolutionState->width != current.video.windowWidth.get() ||
                                              resolutionState->height != current.video.windowHeight.get()) {
                                              value += localization::get("settings.video.resolution.pending_suffix");
                                          }
                                          return value;
                                      },
                                  .isDisabled = [&current] { return current.video.windowMode.get() != 0; },
                                  .isModified =
                                      [&current] {
                                          return current.video.windowWidth.modified() ||
                                                 current.video.windowHeight.modified();
                                      },
                              }),
                              right, [&current, resolutionPresets, resolutionState](Pane& pane) {
                                  pane.add_section(localization::get("settings.video.resolution.section"));
                                  pane.add_child<ResolutionDropdown>(resolutionPresets, resolutionState);
                                  auto& widthField = pane.add_child<ConditionalNumberButton>(
                                      NumberButton::Props{
                                          .key = localization::get("settings.video.resolution.width"),
                                          .getValue = [resolutionState] { return resolutionState->width; },
                                          .setValue = [resolutionState](int value) { resolutionState->width = value; },
                                          .isDisabled = [resolutionState] { return !resolutionState->custom; },
                                          .isModified =
                                              [&current, resolutionState] {
                                                  return resolutionState->custom &&
                                                         resolutionState->width != current.video.windowWidth.get();
                                              },
                                          .min = 320,
                                          .max = 7680,
                                          .step = 16,
                                          .suffix = " px",
                                      },
                                      [resolutionState] { return resolutionState->custom; });
                                  auto& heightField = pane.add_child<ConditionalNumberButton>(
                                      NumberButton::Props{
                                          .key = localization::get("settings.video.resolution.height"),
                                          .getValue = [resolutionState] { return resolutionState->height; },
                                          .setValue = [resolutionState](int value) { resolutionState->height = value; },
                                          .isDisabled = [resolutionState] { return !resolutionState->custom; },
                                          .isModified =
                                              [&current, resolutionState] {
                                                  return resolutionState->custom &&
                                                         resolutionState->height != current.video.windowHeight.get();
                                              },
                                          .min = 240,
                                          .max = 4320,
                                          .step = 16,
                                          .suffix = " px",
                                      },
                                      [resolutionState] { return resolutionState->custom; });
                                  pane.add_button(localization::get("common.apply"))
                                      .on_pressed([resolutionState, &widthField, &heightField] {
                                          widthField.commit_pending_edit();
                                          heightField.commit_pending_edit();
                                          set_window_size(resolutionState->width, resolutionState->height);
                                      });
                                  pane.add_text(localization::get("settings.video.resolution.help"));
                              });
#endif

        left.register_control(
            left.add_select_button({
                .key = localization::get("settings.video.ui_scale.label"),
                .getValue = [&current] { return ui_scale_label(current.video.uiScale.get()); },
                .isModified = [&current] { return current.video.uiScale.modified(); },
            }),
            right, [&current](Pane& pane) {
                pane.add_text(localization::get("settings.video.ui_scale.help"));
                for (const int percent : kUiScales) {
                    pane
                        .add_button(ControlledButton::Props{
                            .text = ui_scale_label(percent),
                            .isSelected = [&current, percent] { return current.video.uiScale.get() == percent; },
                        })
                        .on_pressed([&current, percent] { current.video.uiScale.set(percent); });
                }
            });

        left.register_control(
            left.add_child<DropdownButton>(bind_dropdown(current.video.theme, {
                .key = localization::get("settings.video.theme.label"),
                .options = {
                    { localization::get("settings.video.theme.dynamic") },
                    { localization::get("settings.video.theme.day") },
                    { localization::get("settings.video.theme.night") },
                },
            })),
            right, [](Pane& pane) {
                pane.add_text(localization::get("settings.video.theme.help"));
            });

        left.add_section(localization::get("settings.video.performance_section"));
        left.register_control(
            left.add_child<NumberButton>(bind(current.video.maxFrameRate,
                                              {
                                                  .key = localization::get("settings.video.frame_limit"),
                                                  .setValue = set_frame_limit,
                                                  .step = 5,
                                                  .suffix = " FPS",
                                              })),
            right, [](Pane& pane) { pane.add_text(localization::get("settings.video.frame_limit_help")); });
        left.register_control(
            left.add_child<NumberButton>(bind(current.video.frameRate,
                                              {
                                                  .key = localization::get("settings.video.frame_rate"),
                                                  .step = 5,
                                                  .suffix = " Hz",
                                              })),
            right, [](Pane& pane) { pane.add_text(localization::get("settings.video.frame_rate_help")); });
        add_bool(left, right, current.video.showFps, localization::get("settings.video.show_fps"),
                 localization::get("settings.video.show_fps_help"));

        left.register_control(
            left.add_child<DropdownButton>(bind_dropdown(current.video.aspect, {
                .key = localization::get("settings.video.aspect"),
                .options = {
                    { "4:3" },
                    { "16:9" },
                    { "Auto" },
                },
            })),
            right, [](Pane& pane) {
                pane.add_text(localization::get("settings.video.aspect_help"));
            });
        // internalScale is a float (0 native, <0 fraction, >0 multiple), so it
        // cannot use bind_dropdown (which stores the option index). Map the
        // dropdown index to the float explicitly.
        left.register_control(
            left.add_child<DropdownButton>(DropdownButton::Props{
                .key = localization::get("settings.video.internal_resolution"),
                .options = {
                    { "Native" },
                    { "75%" },
                    { "50%" },
                    { "2x" },
                    { "3x" },
                    { "4x" },
                },
                .getValue = [&current] {
                    const float value = current.video.internalScale.get();
                    if (value == 0.f) return 0;
                    if (value < 0.f) return value <= -0.75f ? 1 : 2;
                    if (value < 2.5f) return 3;
                    if (value < 3.5f) return 4;
                    return 5;
                },
                .setValue = [&current](int index) {
                    const float values[] = { 0.f, -0.75f, -0.5f, 2.f, 3.f, 4.f };
                    if (index >= 0 && index < 6) {
                        current.video.internalScale.set(values[index]);
                    }
                },
                .isModified = [&current] { return current.video.internalScale.modified(); },
            }),
            right, [](Pane& pane) {
                pane.add_text(localization::get("settings.video.internal_resolution_help"));
            });
        add_bool(left, right, current.video.pillarbox2d, localization::get("settings.video.pillarbox_2d"),
                 localization::get("settings.video.pillarbox_2d_help"));

        left.add_section(localization::get("settings.video.textures_section"));
        add_bool(left, right, current.video.textureSmooth, localization::get("settings.video.texture_smooth"),
                 localization::get("settings.video.texture_smooth_help"));
        // anisotropy stores the raw level (1..16), not the option index.
        left.register_control(
            left.add_child<DropdownButton>(DropdownButton::Props{
                .key = localization::get("settings.video.anisotropy"),
                .options = {
                    { "Off" },
                    { "2x" },
                    { "4x" },
                    { "8x" },
                    { "16x" },
                },
                .getValue = [&current] {
                    const int value = current.video.anisotropy.get();
                    if (value <= 1) return 0;
                    if (value <= 2) return 1;
                    if (value <= 4) return 2;
                    if (value <= 8) return 3;
                    return 4;
                },
                .setValue = [&current](int index) {
                    const int values[] = { 1, 2, 4, 8, 16 };
                    if (index >= 0 && index < 5) {
                        current.video.anisotropy.set(values[index]);
                    }
                },
                .isModified = [&current] { return current.video.anisotropy.modified(); },
            }),
            right, [](Pane& pane) {
                pane.add_text(localization::get("settings.video.anisotropy_help"));
            });
        // msaa stores the raw level (1/2/4/8), not the option index.
        left.register_control(
            left.add_child<DropdownButton>(DropdownButton::Props{
                .key = localization::get("settings.video.msaa"),
                .options = {
                    { "Off" },
                    { "2x" },
                    { "4x" },
                    { "8x" },
                },
                .getValue = [&current] {
                    const int value = current.video.msaa.get();
                    if (value <= 1) return 0;
                    if (value <= 2) return 1;
                    if (value <= 4) return 2;
                    return 3;
                },
                .setValue = [&current](int index) {
                    const int values[] = { 1, 2, 4, 8 };
                    if (index >= 0 && index < 4) {
                        current.video.msaa.set(values[index]);
                    }
                },
                .isModified = [&current] { return current.video.msaa.modified(); },
            }),
            right, [](Pane& pane) {
                pane.add_text(localization::get("settings.video.msaa_help"));
            });
        left.register_control(
            left.add_child<DropdownButton>(bind_dropdown(current.video.hudFilter, {
                .key = localization::get("settings.video.hud_filter"),
                .options = {
                    { "Original" },
                    { "Bilinear" },
                    { "Scale2x" },
                },
            })),
            right, [](Pane& pane) {
                pane.add_text(localization::get("settings.video.hud_filter_help"));
            });
        left.register_control(
            left.add_select_button({
                .key = localization::get("settings.video.texture_pack"),
                .getValue =
                    [] {
                        return localization::format("settings.video.texture_pack_loaded",
                                                    0 // TODO(mods): report loaded mod count once sh::Mods exposes it);
                    },
            }),
            right, [](Pane& pane) {
                pane.add_button(localization::get("settings.video.texture_pack_reload")).on_pressed([] {
                    // TODO(mods): reload mods via sh::ModsReload() when exposed;
                });
#if defined(__ANDROID__)
                pane.add_text(localization::get("settings.video.texture_pack_help_android"));
#elif defined(__APPLE__) && TARGET_OS_IOS
                pane.add_text(localization::get("settings.video.texture_pack_help_ios"));
#else
                pane.add_text(localization::format("settings.video.texture_pack_help",
                                                   borealis::io::fs_path_to_string(data::configured_data_path() / "mods")));
#endif
                pane.add_button(localization::get("settings.video.texture_pack_get")).on_pressed([] {
                    show_open_url_modal(kTexturePackUrl);
                });
            });
    });

    add_tab(localization::get("settings.tabs.audio"), [this](Rml::Element* content) {
        auto& current = settings();
        auto& left = add_child<Pane>(content, Pane::Type::Controlled);
        auto& right = add_child<Pane>(content, Pane::Type::Uncontrolled);
        left.add_section(localization::get("settings.audio.volume_section"));
        left.register_control(
            left.add_child<NumberButton>(bind(current.audio.masterVolume,
                                              {
                                                  .key = localization::get("settings.audio.master_volume"),
                                                  .step = 5,
                                                  .suffix = "%",
                                              })),
            right, [](Pane& pane) { pane.add_text(localization::get("settings.audio.master_volume_help")); });
        left.register_control(
            left.add_child<NumberButton>(bind(current.audio.musicVolume,
                                              {
                                                  .key = localization::get("settings.audio.music_volume"),
                                                  .step = 5,
                                                  .suffix = "%",
                                              })),
            right, [](Pane& pane) { pane.add_text(localization::get("settings.audio.music_volume_help")); });
        left.register_control(
            left.add_child<NumberButton>(bind(current.audio.sfxVolume,
                                              {
                                                  .key = localization::get("settings.audio.sfx_volume"),
                                                  .step = 5,
                                                  .suffix = "%",
                                              })),
            right, [](Pane& pane) { pane.add_text(localization::get("settings.audio.sfx_volume_help")); });
        left.register_control(
            left.add_child<NumberButton>(bind(current.audio.voiceVolume,
                                              {
                                                  .key = localization::get("settings.audio.voice_volume"),
                                                  .step = 5,
                                                  .suffix = "%",
                                              })),
            right, [](Pane& pane) { pane.add_text(localization::get("settings.audio.voice_volume_help")); });
    });

    add_tab(localization::get("settings.tabs.gameplay"), [this](Rml::Element* content) {
        auto& current = settings();
        auto& left = add_child<Pane>(content, Pane::Type::Controlled);
        auto& right = add_child<Pane>(content, Pane::Type::Uncontrolled);

        left.add_section(localization::get("settings.gameplay.original_section"));
        add_bool(left, right, current.gameplay.hdFont, localization::get("settings.gameplay.hd_font"),
                 localization::get("settings.gameplay.hd_font_help"));
        add_bool(left, right, current.gameplay.modelShine, localization::get("settings.gameplay.model_shine"),
                 localization::get("settings.gameplay.model_shine_help"));
        add_bool(left, right, current.gameplay.skipIntro, localization::get("settings.gameplay.skip_intro"),
                 localization::get("settings.gameplay.skip_intro_help"));
        add_bool(left, right, current.gameplay.padLed, localization::get("settings.gameplay.pad_led"),
                 localization::get("settings.gameplay.pad_led_help"));

        left.add_section(localization::get("settings.gameplay.qol_section"));
        add_bool(left, right, current.gameplay.nitpickTeamSelect,
                 localization::get("settings.gameplay.nitpick_team_select"),
                 localization::get("settings.gameplay.nitpick_team_select_help"));
        add_bool(left, right, current.gameplay.nitpickRingLod,
                 localization::get("settings.gameplay.nitpick_ring_lod"),
                 localization::get("settings.gameplay.nitpick_ring_lod_help"));
        add_bool(left, right, current.gameplay.mods, localization::get("settings.gameplay.mods"),
                 localization::get("settings.gameplay.mods_help"));
        add_bool(left, right, current.gameplay.clearCacheOnExit,
                 localization::get("settings.gameplay.clear_cache"),
                 localization::get("settings.gameplay.clear_cache_help"));

        left.register_control(
            left.add_child<DropdownButton>(bind_dropdown(current.gameplay.subtitleBg, {
                .key = localization::get("settings.gameplay.subtitle_bg"),
                .options = {
                    { "None" },
                    { "Translucent" },
                    { "Black" },
                },
            })),
            right, [](Pane& pane) {
                pane.add_text(localization::get("settings.gameplay.subtitle_bg_help"));
            });
        left.register_control(
            left.add_child<NumberButton>(bind(current.gameplay.subtitleSize,
                                              {
                                                  .key = localization::get("settings.gameplay.subtitle_size"),
                                                  .step = 5,
                                                  .suffix = "%",
                                              })),
            right, [](Pane& pane) { pane.add_text(localization::get("settings.gameplay.subtitle_size_help")); });

        left.register_control(
            left.add_child<DropdownButton>(bind_dropdown(current.gameplay.language, {
                .key = localization::get("settings.gameplay.language"),
                .options = {
                    { "English" },
                    { "Deutsch" },
                    { "Français" },
                    { "Español" },
                    { "Italiano" },
                },
            })),
            right, [](Pane& pane) {
                pane.add_text(localization::get("settings.gameplay.language_help"));
            });
        left.register_control(
            left.add_child<DropdownButton>(bind_dropdown(current.gameplay.buttonStyle, {
                .key = localization::get("settings.gameplay.button_style"),
                .options = {
                    { "Automatic" },
                    { "GameCube" },
                    { "Xbox" },
                    { "PlayStation" },
                },
            })),
            right, [](Pane& pane) {
                pane.add_text(localization::get("settings.gameplay.button_style_help"));
            });
    });

    add_tab(localization::get("settings.tabs.input"), [this](Rml::Element* content) {
        auto& current = settings();
        auto& left = add_child<Pane>(content, Pane::Type::Controlled);
        auto& right = add_child<Pane>(content, Pane::Type::Uncontrolled);

        left.add_section(localization::get("settings.input.section"));
        left.register_control(
            left.add_child<NumberButton>(bind(current.input.stickDeadzone,
                                              {
                                                  .key = localization::get("settings.input.stick_deadzone"),
                                                  .step = 1,
                                                  .suffix = "%",
                                              })),
            right, [](Pane& pane) { pane.add_text(localization::get("settings.input.stick_deadzone_help")); });
        left.register_control(
            left.add_child<NumberButton>(bind(current.input.cstickDeadzone,
                                              {
                                                  .key = localization::get("settings.input.cstick_deadzone"),
                                                  .step = 1,
                                                  .suffix = "%",
                                              })),
            right, [](Pane& pane) { pane.add_text(localization::get("settings.input.cstick_deadzone_help")); });
        add_bool(left, right, current.input.allowBackgroundInput,
                 localization::get("settings.input.background_input"),
                 localization::get("settings.input.background_input_help"));
        // TODO(controller-config): full per-device binding editor (Nookery's
        // pc/src/ui/controller_config.cpp) needs the new aurora pad API.
    });
}

void SettingsWindow::hide(bool close) {
    save_settings();
    Window::hide(close);
}

} // namespace heroes::ui
