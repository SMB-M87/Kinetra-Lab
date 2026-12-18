#include "dotio/presentation/session.h"
#include "../cards.h"
#include "dotio/difficulty.h"
#include "dotio/presentation/end_screen.h"
#include "dotio/presentation/hud_file.h"
#include "dotio/presentation/hud_grips.h"
#include "dotio/presentation/presentation.h"
#include "dotio/presentation/record_file.h"
#include "dotio/presentation/settings_file.h"
#include "dotio/presentation/sound.h"
#include "dotio/presentation/theme.h"
#include "kinetra_lab/debug.h"
#include "kinetra_lab/guide.h"
#include "kinetra_lab/input.h"
#include "kinetra_lab/session.h"
#include "kinetra_lab/settings.h"
#include "kinetra_lab/sound.h"
#include <kinetra/runtime/inspector_layout.h>
#include <kinetra/runtime/ui/widgets.h>
#include <kinetra/simulation/clock.h>
#include <kinetra/view/modal_pause.h>
#include <kinetra/view/timing.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <exception>
#include <functional>
#include <memory>
#include <optional>
#include <random>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
namespace dotio {
namespace {
namespace ui = kinetra::ui;

/// The SIM CONTROLS lines of Dotio's settings panel: its own keys. The shared time keys are
/// debug controls (kinetra_lab::settings_rows()).
std::vector<std::string> sim_controls() {
    std::vector<std::string> lines{"WASD / ARROWS  MOVE", "HOLD CLICK  SHOOT", "MOUSE  AIM"};
    if (dotio::map_style.placement != dotio::MapPlacement::corner)
        lines.emplace_back("M  MAP");
    return lines;
}

/// MY DATA's action rows `data` with RESET HUD after them, which calls `reset`: Dotio's action
/// rows of the settings panel.
std::vector<kinetra::ActionRow> with_reset_hud(std::vector<kinetra::ActionRow> data,
                                               std::function<void()> reset) {
    data.push_back({"RESET HUD", std::move(reset), "MAP AND BARS"});
    return data;
}

/// `input` without the mouse's presses and the `fingers` the HUD holds, which a grip or a
/// button has taken: the keys still move, and a finger on a stick still moves and aims.
kinetra::Input without_pointer(kinetra::Input input, const std::vector<std::int64_t> &fingers) {
    input.clicked = input.mouse_down = false;
    input.right_clicked = input.right_mouse_down = false;
    std::erase_if(input.fingers, [&fingers](const kinetra::Finger &finger) {
        return std::ranges::find(fingers, finger.id) != fingers.end();
    });
    return input;
}

/// The saved settings a session of `guide` reads and writes: those of its run, or none for a
/// memory whose settings last only the run (a test's, a capture's), like the difficulty.
kinetra_lab::SavedSet saved_of(const std::shared_ptr<kinetra_lab::GuideMemory> &guide) {
    return guide && guide->settings ? guide->settings->which() : kinetra_lab::SavedSet{};
}

/// The store a session keeps Dotio's record in: `store`, the run's, unless `guide` is a capture's
/// or the tour's memory (it reads no saved settings), whose rounds must not touch a person's
/// record; those get a MemoryStore of their own.
std::shared_ptr<kinetra_lab::Store> record_store_of(const std::shared_ptr<kinetra_lab::GuideMemory> &guide,
                                                    std::shared_ptr<kinetra_lab::Store> store) {
    if (guide && !guide->settings)
        return std::make_shared<kinetra_lab::MemoryStore>();
    return store;
}

/// What the end screen's frame took: nothing, PLAY AGAIN (with the seed field's entry), NEW, or
/// LAUNCHER (#1056).
enum class EndChoice { none, play, new_maze, launcher };

/// A seed nobody chose, for NEW and an empty entry.
std::uint32_t random_seed() {
    return std::random_device{}();
}

class DotioSession final : public Session {
    /// The seed of the world that runs and the balance the session started with: PLAY AGAIN on
    /// the same seed starts this world over (#477). Declared before the application they make.
    std::uint32_t seed_;
    dotio::Balance balance_;
    dotio::Application application_;
    /// The ticks the session has run, for the log's time.
    std::uint64_t ticks_{};
    /// The run's store and the settings it keeps, for the HUD's places (hud_file.h), and the
    /// places, read when the session starts.
    std::shared_ptr<kinetra_lab::Store> store_;
    kinetra_lab::SavedSet saved_;
    dotio::HudPlaces places_;
    /// Where the record is kept (record_store_of()) and the book, read when the session starts.
    std::shared_ptr<kinetra_lab::Store> record_store_;
    dotio::RecordBook records_;
    /// The grips that move the map and the bars in play, and their drags.
    dotio::HudGrips grips_;
    /// Whether the mouse's press went down on the HUD (a grip, a button, the small map): it is
    /// the HUD's until the button goes up, so a held press on a button never shoots.
    bool hud_press_{};
    kinetra::TickBudget budget_;
    /// The run's accessibility settings, which the CALM MODE row borrows.
    std::shared_ptr<kinetra::Accessibility> accessibility_;
    /// MY DATA's rows of the run (kinetra_lab::data_rows_of()), which the settings panel copies.
    std::vector<kinetra::ActionRow> my_data_;
    /// The run's sound settings, which the SOUND row borrows, the effects queued for render(),
    /// and what the last frame showed of the world, to tell this frame's moments.
    kinetra_lab::SoundCues sound_;
    dotio::SoundMoments moments_;
    // Declared after the application and the settings whose flags it borrows.
    kinetra::SettingsOverlay settings_{
        kinetra_lab::with_cards(
            kinetra_lab::settings_rows(application_.statistics, application_.debug, application_.frame_times,
                                       *accessibility_, sound_.settings(), sim_controls(),
                                       {"GHOST CLICK  TELEPORT", "SHIFT + RIGHT CLICK  INSPECT"},
                                       with_reset_hud(my_data_, [this] { reset_hud(); })),
            "dotio"),
        &application_.debug,
        {"DIFFICULTY", kinetra::SessionRequest::configurations}};
    kinetra::ModalPause pause_;
    /// The debug panel; the application supplies its rows.
    kinetra::DebugMenu menu_;
    kinetra::InspectorView inspector_;
    // Explain mode and the `?` button (labs/dotio/docs/cards.md).
    kinetra_lab::Guide guide_;
    // The on-screen controls, and the actions of the frame before, which they and the pan
    // read the next frame from.
    kinetra::ui::TouchControls<dotio::Action> controls_{dotio::touch_controls()};
    dotio::Actions actions_{};
    /// The minimap's widget state, so a press held across frames stays one press.
    kinetra::ui::FrameState map_state_;

    /// The end of a round (#476): the slow-down started at the death, then the card and its
    /// state once the slow-down is done, and what the round's time did that keeps it from
    /// counting. reset_count() of the round that runs, to start round_time_ over.
    kinetra::Slowdown slowdown_{end_slowdown(false)};
    std::optional<ui::EndScreen> end_screen_;
    ui::EndScreenState end_state_;
    dotio::RoundTime round_time_;
    std::uint64_t round_resets_{};
    /// The end screen's seed field (#477): the seed of the run when the card shows, then what
    /// the player types; and whether the last entry was refused.
    ui::TextFieldState seed_field_;
    bool seed_refused_{};
    /// The end screen's LAUNCHER (or Escape) was taken: request() asks for the menu.
    bool leave_{};

    /// Starts the slow-down at a death, runs it by `elapsed` real seconds and shows the card
    /// once it is done. Nothing runs while `modal`: the settings panel holds the moment.
    void follow_round_end(double elapsed, bool modal) {
        const auto *over = application_.simulation().round_over();
        if (!over)
            return;
        if (!slowdown_.started()) {
            slowdown_ = end_slowdown(accessibility_->calm);
            slowdown_.start();
        } else if (!modal) {
            slowdown_.advance(elapsed);
        }
        if (slowdown_.done() && !end_screen_) {
            end_screen_ = end_screen_of(*over, round_time_, keep_record(*over), seed_);
            end_state_ = end_screen_state(accessibility_->calm);
            seed_field_ = {};
            seed_field_.text = std::to_string(seed_);
            seed_field_.caret = seed_field_.text.size();
            seed_field_.max_length = dotio::seed_digits;
            seed_refused_ = false;
        } else if (end_screen_ && !modal) {
            end_state_.advance(elapsed);
        }
    }
    /// Offers the round of `end` to the record book and saves the book when it changed, once per
    /// round, as its card is built; returns what the card shows of it. The one place a round's
    /// end reaches the record (#477 keeps the round's replay here).
    dotio::RecordShown keep_record(const dotio::RoundEnd &end) {
        dotio::RecordShown shown{records_.best(end.numbers.difficulty)};
        try {
            shown.new_record = records_.offer(end.numbers, dotio::counts(end, round_time_),
                                              kinetra_lab::iso_date(std::chrono::system_clock::now()));
            shown.save_failed = shown.new_record && !dotio::save_records(*record_store_, records_);
        } catch (const std::exception &) {
            // A store that throws (a full disk) or numbers the book refuses: the round still ends.
            shown.save_failed = shown.new_record;
        }
        return shown;
    }
    /// What the end screen may act on this frame: nothing but the pointer's place while the
    /// settings panel is open or the debug menu holds the pointer (keys, fingers and presses are
    /// theirs), no keys while the menu takes a typed number, and no press on the SETTINGS button.
    kinetra::Input end_screen_input(const kinetra::Input &pointer, bool modal, bool captured) const {
        if (modal || captured) {
            kinetra::Input idle;
            idle.mouse = pointer.mouse;
            return idle;
        }
        // The SETTINGS button stays drawn under the backdrop but opens nothing (#1056): a press
        // that starts on it is nobody's, so reaching for the settings does not play again.
        constexpr ui::Rect settings_button{
            {0, 0},
            {kinetra::SettingsOverlay::settings_button_right, kinetra::SettingsOverlay::toolbar_height}};
        kinetra::Input input = menu_.keys_captured() ? kinetra::without_keys(pointer) : pointer;
        std::erase_if(input.fingers,
                      [&](const kinetra::Finger &finger) { return settings_button.contains(finger.start); });
        return settings_button.contains(input.mouse) ? kinetra_lab::without_presses(input) : input;
    }
    /// Takes the end screen's `choice`: PLAY AGAIN starts the seed in the field (a random one for
    /// an empty field) and NEW a random one; an entry that is no seed starts nothing and says so
    /// on the card.
    void take(EndChoice choice) {
        if (choice == EndChoice::none)
            return;
        if (choice == EndChoice::launcher) {
            leave_ = true;
            return;
        }
        const auto entry =
            choice == EndChoice::play ? dotio::parse_seed_entry(seed_field_.text) : dotio::SeedEntry{};
        if (entry.kind == dotio::SeedEntry::Kind::refused) {
            seed_refused_ = true;
            dotio::show_seed_refused(*end_screen_, true);
            return;
        }
        start_run(entry.kind == dotio::SeedEntry::Kind::seed ? entry.seed : random_seed());
    }
    /// Starts a fresh world for `seed` with the session's balance after the card (#477): the
    /// world, the slow-down and the round's time. The new round runs: a pause or a single step
    /// queued while the world stood still is dropped, so it does not count against the new round.
    void start_run(std::uint32_t seed) {
        seed_ = seed;
        application_.restart(seed_, balance_);
        inspector_.reset();
        application_.time().set_paused(false);
        application_.run_factor = 1;
        slowdown_ = end_slowdown(accessibility_->calm);
        end_screen_.reset();
        seed_field_.focused = false;
        round_time_ = {};
        round_resets_ = application_.simulation().reset_count();
    }
    /// Notes what this frame's time does to the round that runs, before its ticks.
    void watch_round_time() {
        auto &world = application_.simulation();
        if (world.reset_count() != round_resets_) {
            round_time_ = {};
            round_resets_ = world.reset_count();
        }
        if (world.round_over())
            return;
        const auto &time = application_.time();
        if (!time.paused() && (time.speed() < 1 || application_.ups < dotio::Application::real_time_ups))
            round_time_.slowed = true;
        if (time.step_pending())
            round_time_.stepped = true;
    }

    /// Where the seed field and NEW lie on the end screen in `area`, once the card has faded in:
    /// before, the card's own figure shows the seed.
    std::optional<dotio::SeedEntryLayout> seed_rects(const ui::Frame &frame, ui::Rect area) const {
        if (!end_screen_ || end_state_.opacity() < 1)
            return std::nullopt;
        return dotio::seed_entry_layout(frame, area, *end_screen_);
    }
    /// The end screen over `area` with the seed field and NEW over its seed (#477), and what it
    /// took this frame. `drawn_only` is render()'s frame, whose input repeats advance()'s: it
    /// draws the field from a copy and takes nothing. While the field has the keys they are the
    /// field's: Space types a space, and only Enter (the field's submit) or a press plays.
    EndChoice end_screen_frame(ui::Frame &frame, ui::Rect area, bool drawn_only) {
        const auto rects = seed_rects(frame, area);
        const auto actions = kinetra::ui_actions(frame.input());
        const kinetra::Vec2 pointer = actions.point.position;
        const bool typing = rects && seed_field_.focused;
        const ui::Rect launcher = dotio::launcher_layout(frame, area, *end_screen_);
        bool submitted = false;
        // The guide's `?` comes after the card in the frame: covered, it keeps its press. Where
        // the pointer is on the seed's row or on LAUNCHER, that is covered instead: the field,
        // NEW and LAUNCHER come after the card too.
        frame.cover(rects && rects->row.contains(pointer) ? rects->row
                    : launcher.contains(pointer)          ? launcher
                                                          : kinetra_lab::Guide::help_rect());
        const bool go_on = ui::end_screen(frame, area, *end_screen_, end_state_);
        frame.cover({});
        const bool leave =
            launcher.size.x > 0 && ui::button(frame, launcher, dotio::launcher_label, dotio::end_screen_card);
        bool fresh = false;
        if (rects) {
            ui::TextFieldState copy = seed_field_;
            auto &field = drawn_only ? copy : seed_field_;
            const auto edit = ui::text_field(frame, rects->field, "RANDOM", field, dotio::end_screen_card);
            submitted = edit == ui::TextFieldEvent::submitted;
            if (!drawn_only && edit == ui::TextFieldEvent::changed && seed_refused_) {
                seed_refused_ = false;
                dotio::show_seed_refused(*end_screen_, false);
            }
            fresh = ui::button(frame, rects->fresh, "NEW", dotio::end_screen_card);
        }
        frame.cover(kinetra_lab::Guide::help_rect());
        if (drawn_only || !end_state_.unlocked())
            return EndChoice::none;
        // Escape leaves as LAUNCHER does, but not while it ends an edit of the seed field.
        if (leave || (!typing && frame.input().hit(kinetra::Key::escape)))
            return EndChoice::launcher;
        if (fresh)
            return EndChoice::new_maze;
        // ui::end_screen() reads the confirm keys whatever the field does with them.
        const bool taken = typing ? submitted || (go_on && actions.point.started) : go_on;
        return taken ? EndChoice::play : EndChoice::none;
    }

    /// The frame of the UI kit over `input`, with `camera` as render() draws: what this frame
    /// shows, registered for explain mode, then the guide. Draws with `runtime`, or nothing
    /// without one.
    /// While the end screen shows it is the frame's only widget before the guide's `?`, with its
    /// seed field and NEW: the HUD under its backdrop takes no press (kinetra::ui::end_screen()).
    /// Returns what the screen took; `input` without presses takes no press.
    EndChoice ui_frame(const kinetra::Input &input, const kinetra::Camera2D &camera, double elapsed,
                       kinetra::Runtime *runtime) {
        EndChoice choice = EndChoice::none;
        guide_.frame(input, camera, elapsed, runtime, settings_.visible(), [&](ui::Frame &frame) {
            if (end_screen_) {
                choice = end_screen_frame(frame, {{0, 0}, camera.viewport}, runtime != nullptr);
            } else {
                explain_screen(frame, application_, settings_, menu_, &inspector_, camera, &controls_,
                               shown_places(camera.viewport));
            }
        });
        return choice;
    }
    /// The HUD's places with a running drag shown, as render() draws them.
    dotio::HudPlaces shown_places(kinetra::Vec2 viewport) const {
        return dotio::shown_places(grips_, places_, viewport);
    }
    /// Whether the end screen's seed field takes the keys.
    bool typing() const { return end_screen_ && seed_field_.focused; }
    /// RESET HUD: every element back to its automatic place at full opacity, the map unfolded.
    void reset_hud() {
        places_ = {};
        grips_ = {};
        dotio::save_hud(*store_, places_, saved_);
    }

  public:
    DotioSession(std::uint32_t seed, const dotio::Balance &balance,
                 std::shared_ptr<kinetra_lab::GuideMemory> guide)
        : seed_(seed), balance_(balance), application_(seed_, balance_), store_(kinetra_lab::store_of(guide)),
          saved_(saved_of(guide)), places_(dotio::saved_hud(*store_, saved_)),
          record_store_(record_store_of(guide, store_)), records_(dotio::load_records(*record_store_).book),
          accessibility_(kinetra_lab::accessibility_of(guide)), my_data_(kinetra_lab::data_rows_of(guide)),
          sound_(kinetra_lab::sound_of(guide), kinetra_lab::silent_of(guide)),
          guide_(ui::CardCatalog{dotio_cards()}, std::move(guide), "dotio.hud.help") {}
    DotioSession(const DotioSession &) = delete;
    DotioSession &operator=(const DotioSession &) = delete;
    void advance(double elapsed, const kinetra::Input &pointer, kinetra::Camera2D &camera) override {
        // The `?` button takes the press where it lies.
        const kinetra::Input input = guide_.world_input(pointer, settings_.visible());
        log_time(ticks_);
        const bool was_ghost = application_.ghost;
        // The panels come first: an open settings panel takes the whole frame, and the debug
        // menu takes the pointer while it is over the menu.
        // While the seed field takes the keys, the panels and the game get none (Escape ends the edit).
        // Under the end screen the panels get nothing but the pointer's place (#1056): neither
        // the panel nor its rows that leave the run open there; the card offers the ways on.
        kinetra::Input behind_card;
        behind_card.mouse = input.mouse;
        const kinetra::Input panels = end_screen_ ? behind_card
                                      : typing()  ? kinetra::without_keys(input)
                                                  : input;
        const bool modal = settings_.update(panels, camera);
        const auto entries =
            logged(kinetra::entries_while_visible(menu_, [this] { return application_.debug_entries(); }));
        const bool captured = settings_.update_debug(panels, camera.viewport, menu_, entries);
        // The inspector first, where it shows: it draws over the HUD, so a press on it is its
        // own. Not under the large map, which takes every press.
        const auto *before = application_.selected_enemy();
        const auto generation = before ? before->generation() : 0;
        kinetra::InspectorInput examination;
        if (!modal && !captured && !application_.large_map) {
            if (const auto snapshot = application_.inspect_enemy())
                examination = inspector_.update(input, *snapshot,
                                                kinetra::inspector_area(menu_, camera.viewport,
                                                                        application_.frame_times,
                                                                        kinetra_lab::statistics_space));
            if (examination.close)
                application_.clear_selected_enemy();
            else if (examination.toggle_lock)
                application_.camera_locked = !application_.camera_locked;
            else if (!examination.captured && input.right_clicked &&
                     (input.down(kinetra::Key::shift) || input.hit(kinetra::Key::shift))) {
                application_.select_enemy(camera.screen_to_world(input.mouse) +
                                          drawn_camera_shift(application_));
            }
        }
        // The HUD's grips come before the map, so a press they take opens no large map; a drag
        // that runs on over the debug menu or the inspector stays the grip's (both report the
        // pointer over them, not a press). The minimap: a press on the small map opens the large
        // one, and any press closes it; neither reaches the world.
        dotio::MapPress map;
        dotio::HudPress hud;
        const bool dragging = grips_.map.dragging || grips_.bars.dragging;
        // Under the end screen the HUD takes no press: the card does.
        if (!modal && !end_screen_ && ((!captured && !examination.captured) || dragging)) {
            const bool inspecting = application_.inspect_enemy().has_value();
            const auto theme = kinetra::ui::theme_for(*accessibility_, dotio::theme());
            hud = dotio::press_hud(application_, theme, input, camera.viewport, inspecting, &controls_,
                                   grips_, places_);
            if (!hud.taken && !captured && !examination.captured)
                map = dotio::press_map(application_, theme, input, camera, inspecting, map_state_, places_);
            if (map.toggle)
                application_.large_map = !application_.large_map;
            if (map.minimize)
                places_.map_minimized = !places_.map_minimized;
            if (map.fade)
                places_.map.opacity = dotio::next_hud_opacity(places_.map.opacity);
            if (hud.changed || map.minimize || map.fade)
                dotio::save_hud(*store_, places_, saved_);
        } else {
            // Behind the settings panel or the end screen the grips let go of a drag without a
            // drop; over the debug menu or the inspector no drag starts.
            grips_ = {};
        }
        // A mouse press the HUD took stays the HUD's until the button goes up: a button takes
        // only the frame it goes down on.
        hud_press_ = (hud_press_ || ((hud.taken || map.taken) && kinetra_lab::pointer_pressed(input))) &&
                     input.mouse_down;
        const bool hud_holds = hud.taken || hud_press_;
        map.taken = map.taken || hud_holds;
        sound_.click_if(kinetra_lab::pointer_pressed(pointer) &&
                        (!kinetra_lab::pointer_pressed(input) || modal || captured || map.taken));
        if (!was_ghost && application_.ghost) {
            application_.simulation().get_ghost().body.position =
                application_.simulation().get_player().body.position;
            application_.simulation().get_ghost().body.velocity = {};
        }
        // While a number is typed into the menu, the keys are the menu's. Behind the settings
        // panel the game gets nothing but the pointer where it is: an empty frame's pointer at
        // the origin would read as a mouse move and hide the touch controls after the panel.
        kinetra::Input idle;
        idle.mouse = input.mouse;
        // A press a grip holds moves no stick and fires nothing.
        const kinetra::Input played = modal                               ? idle
                                      : menu_.keys_captured() || typing() ? kinetra::without_keys(input)
                                      : hud_holds ? without_pointer(input, hud.fingers)
                                                  : input;
        actions_ = controls_.read(played, dotio::bindings(), actions_, camera.viewport);
        if (actions_[dotio::Action::map].started && dotio::map_style.placement != dotio::MapPlacement::corner)
            application_.large_map = !application_.large_map;
        auto commands = dotio::read_commands(
            actions_, played, camera, dotio::to_world(application_.simulation().get_player().body.position));
        commands.zoom_steps =
            application_.debug && !modal && !captured && !examination.captured ? input.wheel : 0;
        // Space, T and V hold the run's time in debug mode only; the world waits behind the
        // settings panel. The large map is part of play: the world runs on while it shows (#942).
        auto &time = application_.time();
        // Over the end screen Space continues: it holds no time then.
        if (!end_screen_)
            kinetra_lab::read_time_keys(played, time, application_.debug);
        if (const bool paused = pause_.update(settings_.visible(), time.paused()); paused != time.paused())
            time.set_paused(paused);
        if (captured || examination.captured || map.taken) {
            commands.shoot = false;
            commands.teleport = false;
        }
        watch_round_time();
        follow_round_end(elapsed, modal);
        application_.run_factor = slowdown_.started() ? slowdown_.rate_factor() : 1;
        application_.tick_limit = frame_tick_limit(budget_, application_.frame_rate_setting.interval());
        kinetra::timed_ticks(budget_, [&] {
            application_.advance(elapsed, commands, camera);
            return application_.ticks_run();
        });
        ticks_ += application_.ticks_run();
        // A death in this frame's ticks starts the slow-down for the next frame.
        follow_round_end(0, modal);
        moments_.observe(application_.simulation(), application_.ticks_run(), elapsed, sound_);
        const auto *after = application_.selected_enemy();
        if (before != after || (after && after->generation() != generation))
            inspector_.reset();
        // The camera render() draws with, so a card rests on what the pointer is over there.
        kinetra::Camera2D drawn = camera;
        drawn.position = drawn.position + drawn_camera_shift(application_);
        const EndChoice choice = ui_frame(end_screen_         ? end_screen_input(pointer, modal, captured)
                                          : modal || captured ? kinetra_lab::without_presses(pointer)
                                                              : pointer,
                                          drawn, elapsed, nullptr);
        guide_.remember_shown(pointer);
        take(choice);
    }
    std::span<const kinetra_lab::SoundCues::Cue> sounds() const override { return sound_.pending(); }
    void render(kinetra::Runtime &runtime) override {
        kinetra_lab::apply_accessibility(runtime, *accessibility_, dotio::theme());
        sound_.flush(runtime);
        application_.frame_rate_setting.apply(runtime.pacer());
        dotio::render(
            runtime, application_, settings_, menu_, &inspector_,
            [this, &runtime](const kinetra::Camera2D &camera) {
                ui_frame(guide_.shown_input(), camera, 0, &runtime);
            },
            &controls_, shown_places(runtime.camera.viewport));
    }
    /// The settings panel's DIFFICULTY, which asks for the launcher's page of difficulties,
    /// and EXIT; the end screen's LAUNCHER, which asks for the launcher's front page (#1056).
    kinetra::SessionRequest request() const override {
        return leave_ ? kinetra::SessionRequest::menu : settings_.request();
    }
    std::string title() override { return "Dotio"; }
    std::string status() override { return dotio::status_text(application_); }
    std::vector<kinetra::DebugRowLabel> debug_rows() override {
        return kinetra::debug_row_labels(application_.debug_entries());
    }
    Application &application() override { return application_; }
    std::uint32_t seed() const override { return seed_; }
    const ui::EndScreen *end_screen() const override { return end_screen_ ? &*end_screen_ : nullptr; }
    const ui::ExplainRegistry &explained() const override { return guide_.explained(); }
    const ui::CardCatalog &cards() const override { return guide_.cards(); }
    kinetra::Device device() const override { return guide_.device(); }
};
} // namespace
std::vector<std::string> difficulty_names() {
    std::vector<std::string> names;
    for (const auto &preset : dotio::difficulty_presets)
        names.emplace_back(preset.name);
    return names;
}
std::vector<std::string> difficulty_summaries() {
    // How the enemies move and fire, per difficulty; the counts come from the presets.
    constexpr std::array<std::string_view, dotio::difficulty_presets.size()> manner{
        "they move and fire slower and aim less far ahead.", "the balance the game is tuned for.",
        "they move and fire faster and aim where you are going.",
        "they move and fire fastest, aim where you are going and plan furthest."};
    std::vector<std::string> summaries;
    for (std::size_t index = 0; index < dotio::difficulty_presets.size(); ++index) {
        const auto &preset = dotio::difficulty_presets[index];
        summaries.push_back("Up to " + std::to_string(preset.active_spawn_limit) +
                            " enemies at once, each down in " + std::to_string(preset.enemy_hits) +
                            (preset.enemy_hits == 1 ? " hit" : " hits") + "; " + std::string(manner[index]));
    }
    return summaries;
}
std::size_t difficulty_index(std::string_view name) {
    return static_cast<std::size_t>(dotio::parse_difficulty(name));
}
std::unique_ptr<Session> create_session(std::uint32_t seed, std::size_t difficulty,
                                        std::shared_ptr<kinetra_lab::GuideMemory> guide) {
    if (difficulty >= dotio::difficulty_presets.size())
        throw std::invalid_argument("Unsupported Dotio difficulty");
    // The difficulty last started, which the next run starts with (settings_file.h): only in a
    // run that keeps its settings (GuideMemory::settings), never a test's own memory.
    if (guide && guide->settings)
        save_difficulty(*guide->store, difficulty, guide->settings->which());
    auto session = std::make_unique<DotioSession>(
        seed, dotio::Balance(static_cast<dotio::Difficulty>(difficulty)), std::move(guide));
    // A person plays: the round waits at the death for the end screen (#476).
    session->application().simulation().set_after_death(dotio::AfterDeath::wait);
    return session;
}
} // namespace dotio
