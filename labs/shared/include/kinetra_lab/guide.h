#pragma once

#include "kinetra_lab/gif_button.h"
#include "kinetra_lab/input.h"
#include "kinetra_lab/saved_settings.h"
#include "kinetra_lab/storage.h"

#include <kinetra/runtime/debug_menu.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/sound.h>
#include <kinetra/runtime/ui/explain_mode.h>
#include <kinetra/runtime/ui/frame.h>
#include <kinetra/view/accessibility.h>
#include <kinetra/view/actions.h>
#include <kinetra/view/camera.h>
#include <kinetra/view/gestures.h>
#include <kinetra/view/input.h>
#include <kinetra/view/scene_camera.h>
#include <kinetra/view/ui/explain.h>
#include <kinetra/view/ui/layout.h>
#include <kinetra/view/ui/theme.h>
#include <kinetra/view/ui/touch_target.h>
#include <kinetra/view/view_mode.h>
#include <kinetra/view/view_switch.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace kinetra_lab {

class RunSettings;

struct GuideMemory {
    std::shared_ptr<kinetra::Accessibility> accessibility{std::make_shared<kinetra::Accessibility>()};
    std::shared_ptr<kinetra::SoundSettings> sound{std::make_shared<kinetra::SoundSettings>()};
    std::shared_ptr<Store> store{std::make_shared<MemoryStore>()};
    std::shared_ptr<RunSettings> settings{};
    std::string lab{};
    bool silent{};
    std::function<std::vector<kinetra::ActionRow>()> data_rows{};
    std::shared_ptr<PageFiles> files{};
    std::shared_ptr<GifPress> gif{};
    std::shared_ptr<kinetra::ViewSettings> chosen_view{std::make_shared<kinetra::ViewSettings>()};
    kinetra::ViewSwitch view_switch{chosen_view->mode};
    kinetra::SceneView view{view_switch.view()};

    void follow_chosen_view(double elapsed, const kinetra::ui::Motion &motion) {
        view_switch.follow(chosen_view->mode);
        if (view_switch.settled())
            return;
        view_switch.advance(elapsed, motion);
        view = view_switch.view();
    }

    kinetra::SceneView settled_view() const {
        const bool settled = view_switch.settled() && view_switch.mode() == chosen_view->mode;
        return settled ? view : kinetra::ViewSwitch{chosen_view->mode}.view();
    }
};

class RunSettings {
  public:
    explicit RunSettings(std::shared_ptr<Store> store, SavedSet which = saved_settings)
        : store_(store ? std::move(store) : std::make_shared<MemoryStore>()), which_(which) {
        const kinetra::SoundSettings sound;
        const Settings defaults{
            .calm = kinetra::Accessibility{}.calm, .sound_on = sound.on, .volume = sound.volume};
        auto loaded = load_settings(*store_, defaults, which_);
        kept_ = loaded.settings;
        status_ = loaded.status;
        accessibility_->calm = kept_.calm;
        *sound_ = kinetra::SoundSettings{.on = kept_.sound_on, .volume = kept_.volume};
    }

    const std::shared_ptr<kinetra::Accessibility> &accessibility() const { return accessibility_; }
    const std::shared_ptr<kinetra::SoundSettings> &sound() const { return sound_; }
    const std::shared_ptr<kinetra::ViewSettings> &view(const std::string &lab) {
        auto &chosen = views_[lab];
        if (!chosen)
            chosen = std::make_shared<kinetra::ViewSettings>(kept_view(lab));
        return chosen;
    }
    const std::shared_ptr<Store> &store() const { return store_; }
    SavedSet which() const { return which_; }
    Document::Read status() const { return status_; }
    int writes() const { return writes_; }

    bool keep() {
        const bool changed =
            (which_.has(SavedSetting::calm_mode) && accessibility_->calm != kept_.calm) ||
            (which_.has(SavedSetting::sound) &&
             (sound_->on != kept_.sound_on || sound_->volume != kept_.volume)) ||
            (which_.has(SavedSetting::view) && std::ranges::any_of(views_, [this](const auto &chosen) {
                 return chosen.second->mode != kept_view(chosen.first).mode;
             }));
        if (!changed)
            return false;
        kept_.calm = accessibility_->calm;
        kept_.sound_on = sound_->on;
        kept_.volume = sound_->volume;
        for (const auto &[lab, chosen] : views_)
            if (chosen->mode != kept_view(lab).mode)
                kept_.views[lab] = chosen->mode;
        if (!save_settings(*store_, kept_, which_))
            return false;
        ++writes_;
        return true;
    }

  private:
    kinetra::ViewSettings kept_view(const std::string &lab) const {
        const auto kept = kept_.views.find(lab);
        return kept == kept_.views.end() ? kinetra::ViewSettings{} : kinetra::ViewSettings{kept->second};
    }

    std::shared_ptr<Store> store_;
    SavedSet which_;
    std::map<std::string, std::shared_ptr<kinetra::ViewSettings>> views_;
    std::shared_ptr<kinetra::Accessibility> accessibility_{std::make_shared<kinetra::Accessibility>()};
    std::shared_ptr<kinetra::SoundSettings> sound_{std::make_shared<kinetra::SoundSettings>()};
    Settings kept_{};
    Document::Read status_{Document::Read::fresh};
    int writes_{};
};

inline std::shared_ptr<GuideMemory> lab_memory(const std::shared_ptr<RunSettings> &settings,
                                               std::string lab) {
    auto memory = std::make_shared<GuideMemory>();
    memory->accessibility = settings->accessibility();
    memory->sound = settings->sound();
    memory->store = settings->store();
    memory->settings = settings;
    memory->chosen_view = settings->view(lab);
    memory->view_switch = kinetra::ViewSwitch{memory->chosen_view->mode};
    memory->view = memory->view_switch.view();
    memory->lab = std::move(lab);
    return memory;
}

inline std::shared_ptr<kinetra::Accessibility> accessibility_of(const std::shared_ptr<GuideMemory> &memory) {
    return memory ? memory->accessibility : std::make_shared<kinetra::Accessibility>();
}

inline std::shared_ptr<kinetra::SoundSettings> sound_of(const std::shared_ptr<GuideMemory> &memory) {
    return memory ? memory->sound : std::make_shared<kinetra::SoundSettings>();
}

inline std::shared_ptr<kinetra::ViewSettings> chosen_view_of(const std::shared_ptr<GuideMemory> &memory) {
    return memory ? memory->chosen_view : std::make_shared<kinetra::ViewSettings>();
}

inline std::shared_ptr<GifPress> gif_press_of(const std::shared_ptr<GuideMemory> &memory) {
    return memory ? memory->gif : nullptr;
}

inline std::vector<kinetra::ActionRow> data_rows_of(const std::shared_ptr<GuideMemory> &memory) {
    return memory && memory->data_rows ? memory->data_rows() : std::vector<kinetra::ActionRow>{};
}

class DataRows {
  public:
    explicit DataRows(const std::shared_ptr<GuideMemory> &memory)
        : ask_(memory ? memory->data_rows : nullptr), rows_(data_rows_of(memory)) {}

    [[nodiscard]] const std::vector<kinetra::ActionRow> &rows() const { return rows_; }

    [[nodiscard]] bool renewed(const kinetra::SettingsOverlay &settings, const kinetra::Input &input) {
        if (!ask_ || !opens(settings, input))
            return false;
        auto now = ask_();
        const bool changed = !std::ranges::equal(now, rows_, [](const auto &one, const auto &other) {
            return one.label == other.label && one.info == other.info;
        });
        if (changed)
            rows_ = std::move(now);
        return changed;
    }

  private:
    [[nodiscard]] static bool opens(const kinetra::SettingsOverlay &settings, const kinetra::Input &input) {
        if (settings.visible())
            return false;
        const auto actions = kinetra::ui_actions(input);
        const auto device = kinetra::ui::pointing_device(input);
        return actions[kinetra::UiAction::settings].started ||
               (actions.point.started &&
                kinetra::SettingsOverlay::toolbar_at(actions.point.position, device, input.density,
                                                     settings.gif_button(), settings.debug_button()) ==
                    kinetra::ToolbarButton::settings);
    }

    std::function<std::vector<kinetra::ActionRow>()> ask_;
    std::vector<kinetra::ActionRow> rows_;
};

inline bool silent_of(const std::shared_ptr<GuideMemory> &memory) {
    return memory && memory->silent;
}

inline std::shared_ptr<GuideMemory> preview_memory(const std::shared_ptr<GuideMemory> &run) {
    auto memory = std::make_shared<GuideMemory>();
    if (run) {
        memory->accessibility = run->accessibility;
        memory->sound = std::make_shared<kinetra::SoundSettings>(*run->sound);
    }
    memory->silent = true;
    return memory;
}

inline std::shared_ptr<Store> store_of(const std::shared_ptr<GuideMemory> &memory) {
    return memory ? memory->store : std::make_shared<MemoryStore>();
}

inline std::shared_ptr<GuideMemory> guide_memory(std::shared_ptr<Store> store, std::string lab) {
    return lab_memory(std::make_shared<RunSettings>(std::move(store)), std::move(lab));
}

inline std::shared_ptr<GuideMemory> window_guide_memory(std::shared_ptr<Store> store, std::string lab) {
    auto memory = guide_memory(std::move(store), std::move(lab));
    memory->gif = std::make_shared<GifPress>();
    return memory;
}

inline kinetra::Input without_presses(kinetra::Input input) {
    input.clicked = input.mouse_down = input.right_clicked = input.right_mouse_down = false;
    return input;
}

class Guide {
  public:
    using LiveCard = std::function<std::optional<kinetra::ui::ExplainCard>(
        std::size_t index, const kinetra::ui::ExplainEntry &entry)>;

    Guide(kinetra::ui::CardCatalog catalog, std::shared_ptr<GuideMemory> memory, std::string help_card)
        : catalog_(std::move(catalog)), memory_(memory ? std::move(memory) : std::make_shared<GuideMemory>()),
          help_card_(std::move(help_card)) {}
    Guide(const Guide &) = delete;
    Guide &operator=(const Guide &) = delete;

    static constexpr kinetra::ui::Rect help_rect() { return kinetra::SettingsOverlay::help_rect(); }

    static constexpr std::array<kinetra::ui::Rect, 2>
    help_rivals(kinetra::GifButton gif = kinetra::GifButton::hidden) {
        const auto targets = kinetra::SettingsOverlay::toolbar_targets(gif);
        return {targets[0], gif == kinetra::GifButton::shown ? targets[3] : targets[2]};
    }

    static bool on_help(kinetra::Vec2 point, kinetra::Device device, float density = 1,
                        kinetra::GifButton gif = kinetra::GifButton::hidden) {
        return kinetra::SettingsOverlay::toolbar_at(point, device, density, gif) ==
               kinetra::ToolbarButton::help;
    }

    kinetra::GifButton gif_button() const { return gif_button_for(memory_->gif); }

    kinetra::Input world_input(const kinetra::Input &pointer, bool panel = false) const {
        if (panel)
            return pointer;
        kinetra::Input input = pointer;
        const float density = pointer.density;
        const auto gif = gif_button();
        std::erase_if(input.fingers, [density, gif](const kinetra::Finger &finger) {
            const bool tap = finger.farthest <= kinetra::GestureThresholds{}.tap_slop_at(density);
            return on_help(tap ? finger.position : finger.start, kinetra::Device::touch, density, gif);
        });
        return on_help(pointer.mouse, kinetra::Device::mouse, density, gif) ? without_presses(input) : input;
    }

    const kinetra::SceneView &view() const { return memory_->view; }
    kinetra::SceneView settled_view() const { return memory_->settled_view(); }

    void take_next_view_key(const kinetra::Input &input) {
        if (input.focus_lost || !kinetra::ui_actions(input)[kinetra::UiAction::next_view].started)
            return;
        const auto views = kinetra::view_row(*memory_->chosen_view);
        views.choose((views.chosen() + 1) % views.options.size());
    }

    void frame(const kinetra::Input &input, const kinetra::Camera2D &camera, double elapsed,
               kinetra::Runtime *runtime, bool panel, const std::function<void(kinetra::ui::Frame &)> &screen,
               const LiveCard &live = {}) {
        frame(input, kinetra::SceneCamera{camera}, elapsed, runtime, panel, screen, live);
    }

    void frame(const kinetra::Input &input, const kinetra::SceneCamera &eye, double elapsed,
               kinetra::Runtime *runtime, bool panel, const std::function<void(kinetra::ui::Frame &)> &screen,
               const LiveCard &live = {}) {
        if (runtime)
            theme_ = runtime->theme();
        else
            memory_->follow_chosen_view(elapsed,
                                        kinetra::ui::theme_for(*memory_->accessibility, theme_).motion);
        actions_ = actions(input, actions_);
        kinetra::ui::Frame frame(input, theme_, kinetra::DebugMenu::scale(eye.camera().viewport), state_,
                                 runtime);
        screen(frame);
        if (!panel)
            kinetra::ui::help_button(frame, help_rect(), explain_, help_card_, help_rivals(gif_button()));
        const kinetra::ui::CardCatalog *catalog = &catalog_;
        kinetra::ui::CardCatalog with_live;
        if (explain_.on && live) {
            const auto &entries = frame.explained().entries();
            const auto pointer = kinetra::ui_actions(input).point.position;
            if (const auto *hit = kinetra::ui::explained_at(frame.explained(), pointer, eye))
                if (auto card = live(static_cast<std::size_t>(hit - entries.data()), *hit)) {
                    std::vector<kinetra::ui::ExplainCard> cards{std::move(*card)};
                    cards.insert(cards.end(), catalog_.cards().begin(), catalog_.cards().end());
                    with_live = kinetra::ui::CardCatalog{std::move(cards)};
                    catalog = &with_live;
                }
        }
        const auto shown = kinetra::ui::explain_mode(frame, explain_, *catalog, eye, elapsed, clear_);
        shown_ = shown.card ? std::optional{*shown.card} : std::nullopt;
        explained_ = frame.explained();
        if (memory_->settings)
            memory_->settings->keep();
    }

    void keep_clear(std::vector<kinetra::ui::Rect> areas) { clear_ = std::move(areas); }
    const kinetra::ui::Theme &theme() const { return theme_; }

    void remember_shown(const kinetra::Input &pointer) {
        shown_input_ = without_presses(pointer);
        shown_input_.mouse_down = pointer.mouse_down;
        shown_input_.right_mouse_down = pointer.right_mouse_down;
        std::erase_if(shown_input_.fingers, [](const kinetra::Finger &finger) { return finger.ended; });
        for (kinetra::Finger &finger : shown_input_.fingers)
            finger.started = false;
    }
    const kinetra::Input &shown_input() const { return shown_input_; }

    const kinetra::ui::ExplainRegistry &explained() const { return explained_; }
    const kinetra::ui::CardCatalog &cards() const { return catalog_; }
    const std::optional<kinetra::ui::ExplainCard> &shown() const { return shown_; }
    bool explaining() const { return explain_.on; }
    kinetra::Device device() const { return actions_.device; }

  private:
    kinetra::ui::CardCatalog catalog_;
    std::optional<kinetra::ui::ExplainCard> shown_;
    std::shared_ptr<GuideMemory> memory_;
    std::string help_card_;
    Actions actions_{};
    kinetra::ui::Theme theme_{kinetra::ui::default_theme()};
    kinetra::ui::FrameState state_;
    kinetra::ui::ExplainModeState explain_;
    kinetra::Input shown_input_;
    kinetra::ui::ExplainRegistry explained_;
    std::vector<kinetra::ui::Rect> clear_;
};

}
