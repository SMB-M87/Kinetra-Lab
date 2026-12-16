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
#include <kinetra/view/modal_pause.h>
#include <kinetra/view/timing.h>

#include <algorithm>
#include <cstddef>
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
    kinetra::TickBudget budget_;
    // Declared after the application whose flags and time it borrows.
    /// The run's accessibility settings, which the CALM MODE row borrows.
    std::shared_ptr<kinetra::Accessibility> accessibility_;
    /// The run's sound settings, which the SOUND row borrows, and the clicks queued for render().
    kinetra_lab::SoundCues sound_;
    kinetra::SettingsOverlay settings_{make_settings(application_, *accessibility_, sound_.settings())};
    kinetra::ModalPause pause_;
    kinetra::DebugMenu menu_;
    std::optional<std::string> name_draft_;
    /// The world point at the middle of the view at the last advance().
    kinetra::Vec2 view_center_{};
    /// Whether the next advance() brings the oldest camp into view, for the tour.
    bool look_at_camp_{};
    // Explain mode, the tour, the hints and the `?` button (labs/evo/docs/cards.md).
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

    /// Whether the hint strip hides: behind the settings panel, while the debug menu shows,
    /// whose lowest rows it could cover, and while a name is typed.
    bool hints_hidden() const { return settings_.visible() || menu_.visible || name_draft_.has_value(); }
    /// The frame of the UI kit over `input`, with `camera` as render() draws: what this frame
    /// shows, registered for explain mode, then the guide. Draws with `runtime`, or nothing
    /// without one. The hint strip stays above the statistics, the population graph and the
    /// flows panel, and above the touch controls while they show.
    void ui_frame(const kinetra::Input &input, const kinetra::Camera2D &camera, double elapsed,
                  kinetra::Runtime *runtime) {
        float top = statistics_top(application_, camera.viewport, &controls_);
        // The controls under the strip's width: the move stick, not the buttons at the right.
        const float strip_right = kinetra_lab::Guide::hint_rect(camera.viewport).right();
        if (controls_.shown())
            for (const auto &state : controls_.states())
                if (state.center.x - state.radius < strip_right)
                    top = std::min(top, state.center.y - state.radius);
        guide_.set_hint_lift(std::max(kinetra_lab::Guide::default_hint_lift, camera.viewport.y - top + 4));
        live_.clear();
        guide_.frame(
            input, camera, elapsed, runtime, hints_hidden(), settings_.visible(),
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
    /// The tour's steps: the world's configuration and what it tests, the creatures counted in
    /// the statistics, the hand and its FOOD, in a settling world its oldest camp, a grazer
    /// followed with its brain, the reach of the senses, and SETTINGS, where HABITATS starts
    /// another world.
    void set_tour() {
        const auto configuration = configuration_of(application_.world().settings());
        std::vector<ui::TourStep> steps;
        steps.push_back({.card = std::string(configuration_card(configuration)),
                         .text = "This world is the " + std::string(configuration_label(configuration)) +
                                 ". Each of Evo's worlds tests one thing; its card at the top says which.",
                         .on_enter = {}});
        steps.push_back({.card = "evo.hud.census",
                         .text =
                             "The living, tribe by tribe. A tribe is the line of one founder, which went to "
                             "school in one of the other labs before this world began.",
                         .on_enter = [this] { application_.statistics = true; }});
        steps.push_back({.card = "evo.hand.food",
                         .text =
                             "Your hand. Pick FOOD, then right-click the ground: twelve pieces fall there, "
                             "and the creatures that smell them come.",
                         .on_enter = [this] { application_.hand_tool = HandTool::food; }});
        if (application_.world().settings().settling)
            steps.push_back({.card = "evo.camp.ground",
                             .text =
                                 "A camp, the oldest: its tribe carries wood and stone here, lights a fire "
                                 "and climbs the crafts, from huts to mines. Rest on each piece in "
                                 "explain mode.",
                             .on_enter = [this] { look_at_camp_ = true; }});
        steps.push_back({.card = "evo.brain.panel",
                         .text =
                             "A creature up close: the grazer nearest the middle, followed. Its brain works "
                             "here, its senses at the left and its moves at the right.",
                         .on_enter = [this] { follow_central_grazer(); }});
        steps.push_back({.card = "evo.layer.senses",
                         .text = "SENSES, a debug layer: how far each creature senses. Nothing outside its "
                                 "circle reaches its brain.",
                         // Only while the debug mode is on, and only for this step: the tour never
                         // switches the debug mode or its layers (#935).
                         .on_enter = [this] {
                             if (!application_.debug)
                                 return;
                             guide_.keep_undo([this, senses = application_.layers.senses] {
                                 application_.layers.senses = senses;
                             });
                             application_.layers.senses = true;
                         }});
        steps.push_back({.card = "evo.settings.settings_button",
                         .text = "SETTINGS holds the statistics and DEBUG MODE; its HABITATS button starts "
                                 "another world.",
                         .on_enter = {}});
        guide_.set_steps(std::move(steps));
    }
    /// The hints, one at a time: explain mode, the hand, in a settling world its FIRE, then
    /// HABITATS and a creature's brain.
    void set_hints() {
        std::vector<ui::Hint> hints{
            {.id = "explain",
             .keys_and_mouse = "Press ? and rest the pointer on anything",
             .touch = "Tap ? and hold on anything",
             .done = [this] { return guide_.explaining(); }},
            {.id = "hand",
             .keys_and_mouse = "Right-click the ground to drop food",
             .touch = "Hold the 1 button and tap the ground to drop food",
             .done = [this] { return application_.world().tally().touched(); }},
            {.id = "fire",
             .keys_and_mouse = "Pick FIRE (2) and right-click a cold hearth",
             .touch = "Hold the 2 button and tap a cold hearth",
             .done = [this] { return application_.world().tally().hand_fires > 0; }},
            {.id = "habitats",
             .keys_and_mouse = "Open SETTINGS, then HABITATS, for another world",
             .touch = "Open SETTINGS, then HABITATS, for another world",
             .done = [this] { return settings_.visible(); }},
            {.id = "creature",
             .keys_and_mouse = "Click a creature to see its brain",
             .touch = "Tap a creature to see its brain",
             .done = [this] { return application_.selected() != nullptr; }},
        };
        if (!application_.world().settings().settling)
            std::erase_if(hints, [](const ui::Hint &hint) { return hint.id == "fire"; });
        guide_.set_hints(std::move(hints));
    }

    /// Follows the grazer nearest the middle of the view, for the tour; none without grazers.
    void follow_central_grazer() {
        const Creature *nearest = nullptr;
        float least = 0;
        for (const auto &creature : application_.world().creatures()) {
            if (creature.role != Role::grazer)
                continue;
            const float away = kinetra::distance(creature.position, view_center_);
            if (!nearest || away < least) {
                nearest = &creature;
                least = away;
            }
        }
        if (nearest)
            application_.follow(nearest->id);
    }

    /// Brings the oldest camp into view, for the tour, unless it is in view already: the
    /// camera leaves a followed creature and centers on the camp. None without a camp.
    void look_at_oldest_camp(kinetra::Camera2D &camera) {
        const auto &camps = application_.world().camps();
        if (camps.empty())
            return;
        const auto center = camps.front().center;
        const float room = application_.world().settings().camp_radius;
        if (camera_view(camera).expanded({-room, -room}).overlaps({center, center}))
            return;
        application_.clear_selection();
        camera.position = center;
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
    /// controls); `input` is the frame's own, for the overlays' legend, which stays mouse.
    Commands play_input(const PlayActions &actions, const kinetra::Input &input,
                        const kinetra::Camera2D &camera, bool captured) {
        Commands commands;
        commands.pan = actions.move;
        commands.next_cluster = actions[PlayAction::next_cluster].started;
        if (captured || press_overlay_legend(application_, input, camera, theme_))
            return commands;
        if (const auto map = press_map(application_, input, camera, theme_, map_state_); map.taken) {
            commands.look_at = map.look_at;
            commands.next_cluster = commands.next_cluster || map.next_cluster;
            return commands;
        }

        // The pointer: the mouse, or a finger's tap. A tap on the overlays' legend, which takes
        // only the mouse, reaches nothing.
        const auto at = actions.point.position;
        const bool pressed = actions.point.started && !on_legend(at, camera);
        const auto panel = brain_panel(camera.viewport);
        const kinetra::Aabb pointer{at, at};
        const bool over_brain = application_.selected() && panel.bounds.overlaps(pointer);
        if (pressed && over_brain && panel.name_button.overlaps(pointer)) {
            name_draft_ = std::string(application_.selected_name());
            return {};
        }
        commands.zoom_steps = actions.zoom;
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
        for (const auto &finger : input.fingers)
            if (finger.started && !controls_.holds(finger.id) && !on_legend(finger.position, camera))
                landing = finger.position;
        if (landing && !over_toolbar(*landing) &&
            !(application_.selected() && panel.bounds.overlaps(kinetra::Aabb{*landing, *landing}))) {
            // The last tool held wins, as FIRE won over FOOD when both were held.
            for (std::size_t index = 0; index < hand_tools.size(); ++index)
                if (holding[index])
                    held = hand_tools[index];
        }
        if (held) {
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

    /// The guide over the launcher's memory `guide`, or one of its own when null. With the
    /// launcher's, the tour starts by itself at Evo's first start in a run; without one, as in
    /// tools and tests, only `?` starts it.
    void start_guide(bool launched) {
        set_tour();
        set_hints();
        guide_.start_tour_if_due(launched);
    }

  public:
    EvoSession(std::uint32_t seed, std::vector<Founder> founders, const WorldSettings &settings,
               const std::shared_ptr<kinetra_lab::GuideMemory> &guide, std::optional<Founder> hunter)
        : application_(seed, std::move(founders), settings),
          accessibility_(kinetra_lab::accessibility_of(guide)), sound_(kinetra_lab::sound_of(guide)),
          guide_(ui::CardCatalog{evo_cards()}, guide, "evo.hud.help", "evo.hud.hints") {
        if (hunter)
            application_.give_hunter_founder(std::move(*hunter));
        start_guide(guide != nullptr);
    }
    EvoSession(World world, const std::shared_ptr<kinetra_lab::GuideMemory> &guide,
               std::optional<Founder> hunter)
        : application_(std::move(world)), accessibility_(kinetra_lab::accessibility_of(guide)),
          sound_(kinetra_lab::sound_of(guide)),
          guide_(ui::CardCatalog{evo_cards()}, guide, "evo.hud.help", "evo.hud.hints") {
        if (hunter)
            application_.give_hunter_founder(std::move(*hunter));
        start_guide(guide != nullptr);
    }
    EvoSession(const EvoSession &) = delete;
    EvoSession &operator=(const EvoSession &) = delete;

    void advance(double elapsed, const kinetra::Input &pointer, kinetra::Camera2D &camera) override {
        // The `?` button, the hint strip and the tour's card take the press where they lie.
        const kinetra::Input input =
            guide_.world_input(pointer, camera.viewport, hints_hidden(), settings_.visible());
        Commands commands;
        if (name_draft_ && !application_.selected())
            name_draft_.reset();
        const bool naming = name_draft_.has_value();
        bool modal = false, captured = false;
        if (naming) {
            edit_name(input);
        } else {
            // A settings modal takes the frame, and the debug menu takes its own pointer input.
            modal = settings_.update(input, camera);
            const auto entries =
                kinetra::entries_while_visible(menu_, [this] { return application_.debug_entries(); });
            captured = settings_.update_debug(input, camera.viewport, menu_, entries);
        }
        sound_.click_if(kinetra_lab::pointer_pressed(pointer) &&
                        (!kinetra_lab::pointer_pressed(input) || modal || captured));
        // While a name is typed or a number into the menu, the keys are theirs. Behind the
        // settings panel the world gets nothing but the pointer where it is: an empty frame's
        // pointer at the origin would read as a mouse move and hide the touch controls.
        kinetra::Input idle;
        idle.mouse = input.mouse;
        const kinetra::Input played = naming || modal         ? idle
                                      : menu_.keys_captured() ? kinetra::without_keys(input)
                                                              : input;
        actions_ = controls_.read(played, bindings(), actions_, camera.viewport);
        if (!naming && !modal)
            commands = play_input(actions_, input, camera, captured);
        // Space, T and V hold the run's time, as the toolbar's buttons do; then the world waits
        // behind the settings panel, while a name is typed and while the tour shows. The tour
        // takes no time keys, and drops a tick the toolbar queued behind it: resuming drops a
        // queued tick, and the pause comes straight back, so the meadow shows no tick it did
        // not run.
        auto &time = application_.time();
        const bool touring = guide_.touring();
        if (!touring)
            kinetra_lab::read_time_keys(played, time);
        if (const bool paused =
                pause_.update(settings_.visible() || name_draft_.has_value() || touring, time.paused());
            paused != time.paused())
            time.set_paused(paused);
        if (touring && time.step_pending()) {
            time.set_paused(false);
            time.set_paused(true);
        }
        application_.tick_limit = frame_tick_limit(budget_, application_.frame_rate_setting.interval());
        kinetra::timed_ticks(budget_, [&] {
            application_.advance(elapsed, commands, camera);
            return application_.ticks_run();
        });
        if (std::exchange(look_at_camp_, false))
            look_at_oldest_camp(camera);
        view_center_ = camera.screen_to_world(camera.viewport * 0.5f);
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
