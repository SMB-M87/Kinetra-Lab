#include "evo/presentation/session.h"

#include "../cards.h"
#include "evo/application.h"
#include "evo/configuration.h"
#include "evo/presentation/presentation.h"
#include "evo/presentation/theme.h"
#include "kinetra_lab/debug.h"
#include "kinetra_lab/guide.h"
#include "kinetra_lab/input.h"
#include "kinetra_lab/settings.h"
#include "kinetra_lab/sound.h"

#include <kinetra/simulation/clock.h>
#include <kinetra/view/long_press.h>
#include <kinetra/view/modal_pause.h>
#include <kinetra/view/timing.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace evo {
namespace ui = kinetra::ui;
namespace {
class EvoSession final : public Session {
    evo::Application application_;
    /// Whether the rift stood open at the last frame, for log_rift(); none before the first.
    std::optional<bool> rift_open_;
    kinetra::TickBudget budget_;
    // Declared after the application whose flags and time it borrows.
    /// The run's accessibility settings, which the CALM MODE row borrows.
    std::shared_ptr<kinetra::Accessibility> accessibility_;
    /// MY DATA's rows of the run (kinetra_lab::data_rows_of()), which the settings panel copies.
    std::vector<kinetra::ActionRow> my_data_;
    /// The run's sound settings, which the SOUND row borrows, and the clicks queued for render().
    kinetra_lab::SoundCues sound_;
    kinetra::SettingsOverlay settings_{
        make_settings(application_, *accessibility_, sound_.settings(), my_data_)};
    kinetra::ModalPause pause_;
    kinetra::DebugMenu menu_;
    std::optional<std::string> name_draft_;
    // Explain mode and the `?` button (labs/evo/docs/cards.md).
    kinetra_lab::Guide guide_;
    /// The creatures and camps the last frame registered, for their cards' live values.
    std::vector<LiveObject> live_;
    /// The runtime's theme as of the last render(), which lays out the overlays' legend for a
    /// press between two frames.
    ui::Theme theme_{evo::theme()};
    // The on-screen controls, and the actions of the frame before, which they and the pan
    // read the next frame from.
    kinetra::ui::TouchControls<PlayAction> controls_{touch_controls()};
    /// The map's widget state from frame to frame: which widget holds a drag (press_map()).
    kinetra::ui::FrameState map_state_;
    PlayActions actions_{};
    /// One finger held still on the meadow places the picked tool there (#1053).
    kinetra::LongPress long_press_;
    /// The touches (kinetra::Press::touch, their Finger::went_down) that placed, by a long press
    /// or by landing beside a held tool button, each from that frame through the frame its finger
    /// lifts: the world reads those fingers no more, so they neither drag the camera, nor press
    /// long again, nor tap when they lift. One per finger, as two fingers may place in turn.
    std::vector<std::uint64_t> placing_touches_;

    /// Whether the screen point `at` lies on the meadow, where a long press places: below the
    /// top bar (SETTINGS, `?`, the HAND toolbar), off the map, the overlays' legend, the tools'
    /// names beside their touch buttons, the brain panel and the debug menu while they show.
    bool on_meadow(kinetra::Vec2 at, const kinetra::Camera2D &camera) {
        const kinetra::Aabb point{at, at};
        const auto map = map_layout(application_, theme_, camera.viewport);
        return at.y > HandToolbar::bounds().max.y && !(map && map->bounds.contains(at)) &&
               !on_legend(at, camera) && !on_tool_name(controls_, theme_, camera.viewport, at) &&
               !(application_.chosen() && brain_panel(camera.viewport).bounds.overlaps(point)) &&
               !on_debug_menu(at, camera.viewport);
    }

    /// Whether the screen point `at` lies on the debug menu's panel while it shows.
    bool on_debug_menu(kinetra::Vec2 at, kinetra::Vec2 viewport) {
        if (!menu_.visible)
            return false;
        const auto rows = application_.debug_entries().size();
        const auto corner = menu_.screen_point(viewport, {});
        const auto far =
            menu_.screen_point(viewport, {kinetra::DebugMenu::panel_width, kinetra::DebugMenu::height(rows)});
        return kinetra::ui::Rect{corner, far - corner}.contains(at);
    }

    /// The frame of the UI kit over `input`, with `camera` as render() draws: what this frame
    /// shows, registered for explain mode, then the guide. Draws with `runtime`, or nothing
    /// without one.
    void ui_frame(const kinetra::Input &input, const kinetra::Camera2D &camera, double elapsed,
                  kinetra::Runtime *runtime) {
        live_.clear();
        guide_.frame(
            input, camera, elapsed, runtime, settings_.visible(),
            [&](ui::Frame &frame) {
                explain_screen(frame, application_, settings_, menu_, camera, name_draft_.has_value(), &live_,
                               &controls_);
            },
            [this](std::size_t index, const ui::ExplainEntry &entry) -> std::optional<ui::ExplainCard> {
                const auto object = std::ranges::find(live_, index, &LiveObject::entry);
                const auto *card = guide_.cards().find(entry.card);
                if (object == live_.end() || card == nullptr)
                    return std::nullopt;
                const auto values = live_values(application_, *object);
                if (values.empty())
                    return std::nullopt;
                auto shown = *card;
                shown.what = values + "\n\n" + shown.what;
                return shown;
            });
    }
    void edit_name(const kinetra::Input &input) {
        if (input.hit(kinetra::Key::escape)) {
            name_draft_.reset();
            return;
        }
        if (input.hit(kinetra::Key::backspace) && !name_draft_->empty())
            name_draft_->pop_back();
        if (!input.text.empty())
            *name_draft_ = creature_name(*name_draft_ + input.text);
        if (input.hit(kinetra::Key::enter)) {
            application_.rename_selected(*name_draft_);
            name_draft_.reset();
        }
    }

    /// Whether the screen point `at` lies on the overlays' legend while it shows.
    bool on_legend(kinetra::Vec2 at, const kinetra::Camera2D &camera) const {
        const auto rows = overlay_legend_rows(application_, theme_, camera_view(camera));
        return !rows.empty() && overlay_legend_rect(application_, theme_, camera.viewport, rows).contains(at);
    }

    /// The commands of this frame's `actions` (read through bindings(), with the touch
    /// controls); `input` is the frame's own, for the overlays' legend, the map and the fingers.
    Commands play_input(const PlayActions &actions, const kinetra::Input &input,
                        const kinetra::Camera2D &camera, bool captured,
                        const std::optional<kinetra::LongPressed> &long_pressed) {
        Commands commands;
        commands.pan = actions.move;
        commands.next_cluster = actions[PlayAction::next_cluster].started;
        if (captured || press_overlay_legend(application_, input, camera, theme_))
            return commands;
        if (const auto map = press_map(application_, input, camera, theme_, map_state_); map.taken) {
            if (map.fold)
                application_.map_folded = !application_.map_folded;
            commands.look_at = map.look_at;
            commands.next_cluster = commands.next_cluster || map.next_cluster;
            return commands;
        }

        // The pointer: the mouse, or a finger's tap. A press on the overlays' legend is the
        // legend's (press_overlay_legend()) and reaches nothing behind it.
        const auto at = actions.point.position;
        const bool pressed = actions.point.started && !on_legend(at, camera);
        const auto panel = brain_panel(camera.viewport);
        const kinetra::Aabb pointer{at, at};
        // The brain panel takes the pointer only while it shows: not while the session follows a
        // line by itself (Application::chosen()).
        const bool over_brain = application_.chosen() && panel.bounds.overlaps(pointer);
        if (pressed && over_brain && panel.name_button.overlaps(pointer)) {
            name_draft_ = std::string(application_.selected_name());
            return {};
        }
        commands.zoom_steps = actions.zoom;
        // A finger dragging the meadow moves the camera with it (#1053); a finger on an
        // on-screen control never drags, and two fingers pinch. A drag that starts on the map,
        // the top bar, the legend or the brain panel is theirs, not the meadow's.
        const auto drags_meadow = [&](const kinetra::Finger &finger) {
            return finger.down && !controls_.holds(finger.id) && on_meadow(finger.start, camera);
        };
        if (actions.panning && std::ranges::any_of(input.fingers, drags_meadow))
            commands.drag = actions.pan;
        // One finger held still on the meadow drops the picked tool there, as a right click
        // (#1053): a tap selects, a drag pans, a hold places.
        if (long_pressed && on_meadow(long_pressed->at, camera)) {
            placing_touches_.push_back(long_pressed->touch);
            commands.hand = camera.screen_to_world(long_pressed->at);
            return commands;
        }
        const auto available = application_.available_tools();
        HandToolFlags started{}, holding{};
        for (std::size_t index = 0; index < hand_tools.size(); ++index) {
            const auto action = tool_action(hand_tools[index]);
            started[index] = actions[action].started;
            holding[index] = actions[action].held && available[index];
        }
        commands.pick = picked_tool(started, pressed, at, available);
        const bool on_toolbar = over_toolbar(at);
        // While a finger holds a tool button, another finger that lands on the meadow drops
        // that tool there, as a right click. Not a tap: Kinetra's gestures read no tap while
        // a second finger touches.
        std::optional<HandTool> held;
        std::optional<kinetra::Vec2> landing;
        std::uint64_t landing_touch{};
        for (const auto &finger : input.fingers)
            if (finger.started && !controls_.holds(finger.id) && !on_legend(finger.position, camera)) {
                landing = finger.position;
                landing_touch = finger.went_down;
            }
        if (landing && !over_toolbar(*landing) &&
            !(application_.chosen() && panel.bounds.overlaps(kinetra::Aabb{*landing, *landing}))) {
            // The last tool held wins, as FIRE won over FOOD when both were held.
            for (std::size_t index = 0; index < hand_tools.size(); ++index)
                if (holding[index])
                    held = hand_tools[index];
        }
        if (held) {
            // One finger, one placement: the landing finger is read no more, so its rest
            // presses no long press that would place again.
            placing_touches_.push_back(landing_touch);
            commands.pick = held;
            commands.hand = camera.screen_to_world(*landing);
            return commands;
        }
        if (pressed && !on_toolbar) {
            if (over_brain)
                commands.toggle_camera_lock = panel.camera_button.overlaps(pointer);
            else
                commands.select = camera.screen_to_world(at);
        }
        if (input.right_clicked && !over_brain && !on_toolbar)
            commands.hand = camera.screen_to_world(input.mouse);
        return commands;
    }

  public:
    EvoSession(std::uint32_t seed, std::vector<Founder> founders, const WorldSettings &settings,
               const std::shared_ptr<kinetra_lab::GuideMemory> &guide, std::optional<Founder> hunter)
        : application_(seed, std::move(founders), settings),
          accessibility_(kinetra_lab::accessibility_of(guide)), my_data_(kinetra_lab::data_rows_of(guide)),
          sound_(kinetra_lab::sound_of(guide), kinetra_lab::silent_of(guide)),
          guide_(ui::CardCatalog{evo_cards()}, guide, "evo.hud.help") {
        if (hunter)
            application_.give_hunter_founder(std::move(*hunter));
    }
    EvoSession(World world, const std::shared_ptr<kinetra_lab::GuideMemory> &guide,
               std::optional<Founder> hunter)
        : application_(std::move(world)), accessibility_(kinetra_lab::accessibility_of(guide)),
          my_data_(kinetra_lab::data_rows_of(guide)),
          sound_(kinetra_lab::sound_of(guide), kinetra_lab::silent_of(guide)),
          guide_(ui::CardCatalog{evo_cards()}, guide, "evo.hud.help") {
        if (hunter)
            application_.give_hunter_founder(std::move(*hunter));
    }
    EvoSession(const EvoSession &) = delete;
    EvoSession &operator=(const EvoSession &) = delete;

    /// Writes `evo.world` `rift opened` to the attached log when the world's rift opens, as the
    /// meadow without a window does, at the world's tick; again after a RESTART whose world opens
    /// it anew. Not for a stored world whose rift stood open when the session started.
    void log_rift() {
        const auto &world = application_.world();
        const bool open = world.beyond_rift().has_value();
        if (open && rift_open_ == false && log()) {
            log()->set_time({world.ticks(), log()->time().frame});
            log()->info("evo.world", "rift opened",
                        {{"hits", static_cast<std::uint64_t>(world.rift_hits())},
                         {"useful_wedges", static_cast<std::uint64_t>(world.tally().useful_wedges)}});
        }
        rift_open_ = open;
    }
    void advance(double elapsed, const kinetra::Input &pointer, kinetra::Camera2D &camera) override {
        // The `?` button takes the press where it lies.
        const kinetra::Input world = guide_.world_input(pointer, settings_.visible());
        kinetra::Input input = world;
        // A touch that placed is dropped once no finger carries it any more.
        std::erase_if(placing_touches_, [&](std::uint64_t touch) {
            return std::ranges::none_of(
                input.fingers, [&](const kinetra::Finger &finger) { return finger.went_down == touch; });
        });
        std::erase_if(input.fingers, [&](const kinetra::Finger &finger) {
            return std::ranges::find(placing_touches_, finger.went_down) != placing_touches_.end();
        });
        log_time(application_.world().ticks());
        Commands commands;
        if (name_draft_ && !application_.chosen())
            name_draft_.reset();
        const bool naming = name_draft_.has_value();
        bool modal = false, captured = false;
        if (naming) {
            edit_name(input);
        } else {
            // A settings modal takes the frame, and the debug menu takes its own pointer input.
            modal = settings_.update(input, camera);
            const auto entries = logged(
                kinetra::entries_while_visible(menu_, [this] { return application_.debug_entries(); }));
            captured = settings_.update_debug(input, camera.viewport, menu_, entries);
        }
        // Against the world's input before the placing fingers left it: the lift of a hold
        // that placed is a press on the world, which plays nothing.
        sound_.click_if(kinetra_lab::pointer_pressed(pointer) &&
                        (!kinetra_lab::pointer_pressed(world) || modal || captured));
        // While a name is typed or a number into the menu, the keys are theirs. Behind the
        // settings panel the world gets nothing but the pointer where it is: an empty frame's
        // pointer at the origin would read as a mouse move and hide the touch controls.
        kinetra::Input idle;
        idle.mouse = input.mouse;
        const kinetra::Input played = naming || modal         ? idle
                                      : menu_.keys_captured() ? kinetra::without_keys(input)
                                                              : input;
        actions_ = controls_.read(played, bindings(), actions_, camera.viewport);
        // A free finger at rest (beside a held control too) presses long after 0.4 s.
        const auto long_pressed = long_press_.update(actions_.press, elapsed);
        if (!naming && !modal)
            commands = play_input(actions_, input, camera, captured,
                                  guide_.explaining() ? std::nullopt : long_pressed);
        // Space, T and V hold the run's time in debug mode; then the world waits
        // behind the settings panel and while a name is typed.
        auto &time = application_.time();
        kinetra_lab::read_time_keys(played, time, application_.debug);
        if (const bool paused = pause_.update(settings_.visible() || name_draft_.has_value(), time.paused());
            paused != time.paused())
            time.set_paused(paused);
        application_.tick_limit = frame_tick_limit(budget_, application_.frame_rate_setting.interval());
        kinetra::timed_ticks(budget_, [&] {
            application_.advance(elapsed, commands, camera);
            return application_.ticks_run();
        });
        log_rift();
        ui_frame(pointer, camera, elapsed, nullptr);
        guide_.remember_shown(pointer);
    }
    std::span<const kinetra_lab::SoundCues::Cue> sounds() const override { return sound_.pending(); }
    void render(kinetra::Runtime &runtime) override {
        kinetra_lab::apply_accessibility(runtime, *accessibility_, evo::theme());
        sound_.flush(runtime);
        application_.frame_rate_setting.apply(runtime.pacer());
        theme_ = runtime.theme();
        const auto name_draft = name_draft_ ? std::optional<std::string_view>{*name_draft_} : std::nullopt;
        evo::render(
            runtime, application_, settings_, menu_, name_draft, guide_.explaining(),
            [this, &runtime](const kinetra::Camera2D &camera) {
                // The ring shows only where the hold will place: on the meadow, outside explain mode.
                if (const auto &pressing = long_press_.pressing();
                    pressing && pressing->share >= hold_ring_from && !guide_.explaining() &&
                    on_meadow(pressing->at, camera))
                    draw_hold_ring(runtime, pressing->at, pressing->share);
                ui_frame(guide_.shown_input(), camera, 0, &runtime);
            },
            &controls_);
    }
    bool close_on_escape() const override { return !name_draft_; }
    kinetra::SessionRequest request() const override { return settings_.request(); }
    std::string title() override { return "Evo"; }
    std::string status() override { return application_.status(); }
    std::vector<kinetra::DebugRowLabel> debug_rows() override {
        return kinetra::debug_row_labels(application_.debug_entries());
    }
    Application &application() override { return application_; }
    const ui::ExplainRegistry &explained() const override { return guide_.explained(); }
    const ui::CardCatalog &cards() const override { return guide_.cards(); }
    const std::optional<ui::ExplainCard> &shown_card() const override { return guide_.shown(); }
    kinetra::Device device() const override { return guide_.device(); }
};
} // namespace

std::unique_ptr<Session> create_session(std::uint32_t seed, std::vector<Founder> founders,
                                        const WorldSettings &settings,
                                        const std::shared_ptr<kinetra_lab::GuideMemory> &guide,
                                        std::optional<Founder> hunter) {
    return std::make_unique<EvoSession>(seed, std::move(founders), settings, guide, std::move(hunter));
}

std::unique_ptr<Session> create_session(World world, const std::shared_ptr<kinetra_lab::GuideMemory> &guide,
                                        std::optional<Founder> hunter) {
    return std::make_unique<EvoSession>(std::move(world), guide, std::move(hunter));
}

} // namespace evo
