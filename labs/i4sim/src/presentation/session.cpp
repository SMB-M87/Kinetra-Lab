#include "i4sim/presentation/session.h"
#include "../cards.h"

#include "i4sim/controller.h"
#include "i4sim/presentation/detail/blueprint_screen.h"
#include "i4sim/presentation/detail/compare_view.h"
#include "i4sim/presentation/detail/disruption_view.h"
#include "i4sim/presentation/detail/feedback.h"
#include "i4sim/presentation/detail/floor_desk.h"
#include "i4sim/presentation/detail/floor_editor.h"
#include "i4sim/presentation/detail/hud.h"
#include "i4sim/presentation/detail/world_view.h"
#include "i4sim/presentation/end_report.h"
#include "i4sim/presentation/theme.h"
#include "i4sim/simulation/event_log_entry.h"
#include "i4sim/simulation/inspector.h"

#include "kinetra_lab/debug.h"
#include "kinetra_lab/file_picker.h"
#include "kinetra_lab/guide.h"
#include "kinetra_lab/input.h"
#include "kinetra_lab/session.h"
#include "kinetra_lab/settings.h"
#include "kinetra_lab/sound.h"
#include <kinetra/runtime/debug_menu.h>
#include <kinetra/runtime/hud_text.h>
#include <kinetra/runtime/inspector_layout.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/ui/touch_controls.h>
#include <kinetra/simulation/clock.h>
#include <kinetra/view/scene_camera.h>
#include <kinetra/view/timing.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace i4sim {
std::vector<kinetra::SettingsRow> settings_panel_rows(bool &statistics, bool &debug, bool &frame_times,
                                                      kinetra::Accessibility &accessibility,
                                                      kinetra::SoundSettings &sound,
                                                      std::vector<kinetra::ActionRow> my_data,
                                                      std::optional<kinetra::ChoiceRow> view) {
    std::vector<std::string> sim_controls{"DRAG  MOVE",
                                          "CLICK SELECT / RIGHT BLOCK",
                                          "SHIFT + RIGHT CLICK  INSPECT",
                                          "SHIFT CLICK FREE MOVER GOAL",
                                          "R  RESET",
                                          "P  REPORT",
                                          "B  BREAK / REPAIR SELECTED"};
    return kinetra_lab::with_cards(
        kinetra_lab::settings_rows(
            statistics, debug, frame_times, accessibility, sound, sim_controls,
            {"1 - 6  TOGGLE LAYERS", "Q / E  HALVE / DOUBLE UPS", "G WORKLOAD / F FIT"}, std::move(my_data),
            std::move(view)),
        "i4sim");
}

namespace {
using namespace kinetra;
namespace ui = kinetra::ui;

const SettingsCards settings_cards =
    kinetra::SettingsCards{.panel = "i4sim.settings.panel",
                           .settings_button = "i4sim.settings.settings_button",
                           .debug_button = "i4sim.settings.debug_button",
                           .gif_button = "i4sim.settings.gif_button",
                           .leave = "i4sim.settings.blueprints",
                           .resume = "i4sim.settings.resume",
                           .exit = "i4sim.settings.exit"};

class FactorySession final : public kinetra_lab::Session {
  public:
    FactorySession(std::uint32_t seed, const std::filesystem::path &directory,
                   const std::optional<std::filesystem::path> &initial, bool running, unsigned ups,
                   std::shared_ptr<kinetra_lab::GuideMemory> guide)
        : controller_(seed, running, ups), screen_(directory), desk_(kinetra_lab::store_of(guide)),
          files_(guide ? guide->files : nullptr), picker_(floor_wanted(), files_),
          accessibility_(kinetra_lab::accessibility_of(guide)),
          chosen_view_(kinetra_lab::chosen_view_of(guide)), my_data_(guide),
          sound_(kinetra_lab::sound_of(guide), kinetra_lab::silent_of(guide)),
          gif_(kinetra_lab::gif_press_of(guide)),
          guide_(ui::CardCatalog{i4sim_cards()}, std::move(guide), "i4sim.hud.help") {
        compare_.chooser().place_beside(gif_.button());
        refresh_catalog();
        if (initial)
            controller_.load(*initial);
    }
    void start(const FloorStart &start) {
        if (start.run)
            controller_.run(*start.run);
        else if (start.open_file) {
            screen_.light_open_file();
            ask_for_file_ = from_launcher_ = true;
        } else if (start.entry.empty())
            desk_.open_new(editor_);
        else if (!screen_.open_floor({.entry = start.entry, .state = FloorState::saved}))
            controller_.report_error("This floor is gone or cannot be opened: " + start.entry);
    }
    ~FactorySession() override { desk_.files().save_unsaved(); }
    FactorySession(const FactorySession &) = delete;
    FactorySession &operator=(const FactorySession &) = delete;

    void advance(double elapsed, const Input &raw, Camera2D &camera) override {
        take_file(raw);
        const bool all_keys = settings_.visible() || (!editor_ && screen_.panel_open());
        const bool on_blueprint_screen = !controller_.loaded();
        if (std::exchange(stops_for_editor_, false) && editor_ && controller_.loaded())
            hand_run_to_editor();
        const bool running = controller_.begin_frame(elapsed);
        window_ = camera.viewport;
        const auto earlier_touches = std::exchange(touches_, raw.touch_events);
        if (renew_settings())
            touches_before_place_ = earlier_touches;
        const Input pointer = without_earlier_fingers(all_keys ? raw : kinetra_lab::pointer_only(raw));
        if (!running) {
            close_report();
            leave_compare();
            feedback_.clear();
            if (editor_)
                advance_editor(elapsed, pointer, camera);
            else if (on_blueprint_screen) {
                advance_screen(pointer, camera.viewport);
                explain_blueprint_screen(pointer, camera.viewport);
            }
            return;
        }
        watch_report_button(pointer);
        watch_compare_button(pointer);
        const Input world = guide_.world_input(pointer, settings_.visible());
        watch_chip(world, camera);
        watch_edit_button(world);
        const bool choosing = compare_.chooser().shown();
        choose_compare(raw, world, camera.viewport);
        const Input input = choosing ? without_pointer(kinetra::without_keys(world))
                                     : without_toolbar_buttons(without_chip(world));
        sound_.click_if(kinetra_lab::pointer_pressed(pointer) && !kinetra_lab::pointer_pressed(input));
        advance_factory(elapsed, input, camera);
        if (!controller_.loaded()) {
            close_report();
            leave_compare();
            feedback_.clear();
            return;
        }
        follow_compare(elapsed);
        follow_feedback(elapsed);
        follow_report(elapsed);
        follow_message(elapsed);
        follow_edit();
        ui_frame(pointer, camera, elapsed, nullptr);
        take_report_choice();
        guide_registered_ = true;
        guide_.remember_shown(pointer);
    }

    std::span<const kinetra_lab::SoundCues::Cue> sounds() const override { return sound_.pending(); }
    void render(Runtime &runtime) override {
        picker_.render(runtime);
        rendered_ = true;
        kinetra_lab::apply_accessibility(runtime, *accessibility_, i4sim::theme());
        sound_.flush(runtime);
        controller_.frame_rate().apply(runtime.pacer());
        if (!controller_.loaded()) {
            if (editor_)
                render_editor(runtime);
            else
                screen_.draw(runtime, controller_.message());
            return;
        }
        const auto &simulation = controller_.simulation();
        runtime.begin(world_background);
        if (compare_.comparing()) {
            half_camera_.viewport = compare_half(runtime.camera.viewport);
            controller_.update_camera(half_camera_, guide_.settled_view());
            compare_.draw(runtime, simulation, half_camera_,
                          {controller_.selected_mover(), controller_.selected_aisle()}, guide_.view());
        } else {
            controller_.update_camera(runtime.camera, guide_.settled_view());
            draw_world(
                runtime, simulation, debug_ ? controller_.layers() : ViewLayers::none(),
                controller_.selected_mover(), [this](std::size_t mover) { return controller_.trail(mover); },
                guide_.view());
            draw_feedback(runtime, simulation, feedback_, guide_.view());
            if (const auto aisle = controller_.selected_aisle())
                draw_selected_aisle(runtime, simulation, *aisle, guide_.view());
            draw_hud(runtime, simulation, hud_content());
        }
        place_disruption_view(runtime.theme(), runtime.camera);
        if (recovery_panel_)
            draw_recovery_panel(runtime, *recovery_panel_);
        for (std::size_t i = 0; i < chips_.size(); ++i)
            draw_disruption_chip(runtime, chips_[i], chip_lit_ == i);
        if (controller_.awaiting_start())
            draw_start_button(runtime, start_button(runtime.camera.viewport), start_lit_);
        controls_.draw(runtime, runtime.theme());
        if (menu_.visible)
            menu_.draw(runtime, controller_.menu(layer_color));
        const auto snapshot = inspection();
        const auto panels = panel_layout(snapshot, runtime.camera.viewport);
        if (panels.inspector)
            inspector_.draw(runtime, *snapshot, *panels.inspector);
        if (panels.graph)
            kinetra::draw_frame_times(runtime, runtime.pacer().frame_times(), *panels.graph,
                                      panels.graph_scale);
        settings_.draw(runtime);
        if (toolbar_shown() && !compare_.comparing()) {
            draw_report_button(runtime, report_lit_, gif_.button());
            draw_edit_button(runtime, edit_lit_, gif_.button());
        }
        if (toolbar_shown()) {
            draw_compare_button(runtime, compare_.comparing(), compare_lit_ || compare_.chooser().shown(),
                                gif_.button());
            compare_.chooser().draw(runtime, simulation.motion_settings());
        }
        ui_frame(guide_.shown_input(), runtime.camera, 0, &runtime);
        runtime.end();
    }

    bool explaining() const override { return guide_.explaining(); }
    const ui::ExplainRegistry &explained() const override {
        return guide_registered_ ? guide_.explained() : screen_explained_;
    }
    const ui::CardCatalog &cards() const override { return guide_.cards(); }
    kinetra::Device device() const override { return guide_.device(); }

  private:
    void log_events() {
        auto *log = this->log();
        if (!log || !controller_.loaded())
            return;
        const auto &simulation = controller_.simulation();
        if (log->enabled(events_category, kinetra::LogLevel::info)) {
            const auto frame = log->time().frame;
            for (const auto &event : simulation.event_log().events()) {
                log->set_time({event.tick, frame});
                kinetra::write_events(*log, kinetra::LogLevel::info, events_category, std::span(&event, 1),
                                      log_entry);
            }
            log->set_time({simulation.ticks(), frame});
        }
        controller_.clear_events();
    }
    void advance_factory(double elapsed, const Input &panels, Camera2D &camera) {
        if (controller_.loaded()) {
            log_time(controller_.simulation().ticks());
            controller_.record_events(log() && log()->enabled(events_category, kinetra::LogLevel::info));
        }
        if (my_data_.renewed(settings_, panels))
            settings_ = settings_panel();
        const bool modal = settings_.update(panels, camera) || report_.has_value();
        gif_.follow(settings_);
        const Input input = gif_.left_for_game(settings_, panels);
        controller_.suspend(settings_.visible() || report_.has_value());
        if (settings_.request() == SessionRequest::configurations) {
            if (editor_)
                stops_for_editor_ = true;
            else
                controller_.close_later();
            settings_.clear_request();
        }
        const auto entries =
            logged(kinetra::entries_while_visible(menu_, [this] { return controller_.menu(layer_color); }));
        Input idle;
        idle.mouse = input.mouse;
        idle.density = input.density;
        const bool captured = settings_.update_debug(report_ ? idle : input, camera.viewport, menu_, entries);
        sound_.click_if(kinetra_lab::pointer_pressed(panels) &&
                        (!kinetra_lab::pointer_pressed(input) || modal || captured));
        if (modal) {
            actions_ = controls_.read(idle, bindings(), actions_, camera.viewport, input);
            return;
        }
        const auto before = controller_.selected_mover();
        InspectorInput examination;
        kinetra::Aabb inspector_box{{1, 1}, {0, 0}};
        if (before && !captured) {
            const auto snapshot = inspection();
            if (const auto area = panel_layout(snapshot, camera.viewport).inspector) {
                examination = inspector_.update(input, *snapshot, *area);
                inspector_box = inspector_.bounds(*snapshot, *area);
            }
            if (examination.close)
                controller_.clear_selected_mover();
            else if (examination.toggle_lock)
                controller_.toggle_camera_lock();
        }
        const ui::Rect menu_rect = menu_.panel_rect(camera.viewport, entries.size());
        const auto on_panel = [&](Vec2 at) {
            return (menu_.visible && menu_rect.contains(at)) || inspector_box.overlaps({at, at});
        };
        std::erase_if(panel_touches_, [&](std::uint64_t touch) {
            return std::ranges::none_of(
                input.fingers, [&](const kinetra::Finger &finger) { return finger.went_down == touch; });
        });
        for (const auto &finger : input.fingers)
            if (finger.started && on_panel(finger.position))
                panel_touches_.push_back(finger.went_down);
        Input played = menu_.keys_captured() ? kinetra::without_keys(input) : input;
        std::erase_if(played.fingers, [&](const kinetra::Finger &finger) {
            return std::ranges::find(panel_touches_, finger.went_down) != panel_touches_.end();
        });
        const bool grabbing = actions_.drag_from.has_value();
        actions_ = controls_.read(played, bindings(), actions_, camera.viewport, input);
        if (actions_.drag_from && !grabbing &&
            (captured || examination.captured || on_panel(*actions_.drag_from)))
            actions_.drag_from.reset();
        const bool world_drag =
            (actions_.dragging && actions_.drag_from) ||
            std::ranges::any_of(played.fingers, [](const kinetra::Finger &finger) { return finger.down; });
        kinetra_lab::read_time_keys(played, controller_.time(), debug_);
        start_lit_ = !captured && !examination.captured &&
                     start_button(camera.viewport).overlaps({input.mouse, input.mouse});
        controller_.limit_ticks(frame_tick_limit(budget_, controller_.frame_rate().interval()));
        const auto first_tick = controller_.simulation().ticks();
        ups_.count(int(kinetra::timed_ticks(budget_, [&] {
            if (compare_.comparing()) {
                half_camera_.viewport = compare_half(camera.viewport);
                controller_.handle_input(elapsed, compared_actions(played, camera.viewport), half_camera_,
                                         {captured || examination.captured, debug_, world_drag, false},
                                         guide_.view(), guide_.settled_view());
            } else {
                controller_.handle_input(elapsed, actions_, camera,
                                         {captured || examination.captured, debug_, world_drag},
                                         guide_.view(), guide_.settled_view());
            }
            if (!controller_.loaded())
                return std::uint64_t{0};
            compare_.keep_up(controller_.blueprint());
            const auto last_tick = controller_.simulation().ticks();
            return last_tick >= first_tick ? last_tick - first_tick : last_tick;
        })));
        ups_.advance(elapsed);
        log_events();
        if (before != controller_.selected_mover())
            inspector_.reset();
    }

  public:
    SessionRequest request() const override {
        if (exit_ || settings_.request() == SessionRequest::exit)
            return SessionRequest::exit;
        if (leave_)
            return SessionRequest::menu;
        if (back_to_list_)
            return SessionRequest::configurations;
        return SessionRequest::none;
    }

    std::string title() override { return "i4sim"; }

    std::vector<kinetra::DebugRowLabel> debug_rows() override {
        return controller_.loaded() ? kinetra::debug_row_labels(controller_.menu())
                                    : std::vector<kinetra::DebugRowLabel>{};
    }

    std::string status() override {
        if (!controller_.loaded() && editor_)
            return "Editing | " + editor_->label().name;
        if (!controller_.loaded())
            return controller_.message().empty() ? "Loadscreen" : "Loadscreen | " + controller_.message();
        const auto &simulation = controller_.simulation();
        const auto off = simulation.systems_off();
        const auto *compared = compare_.run();
        return simulation.blueprint().name + (simulation.running() ? " | RUNNING" : " | PAUSED") +
               (off.empty() ? std::string() : " | " + kinetra::systems_off_line(off)) +
               (compared ? " | COMPARE " +
                               compare_tag(compared->choice(), compared->simulation().motion_settings())
                         : std::string()) +
               (compare_.chooser().shown() ? " | CHOOSING" : std::string());
    }

  private:
    SettingsOverlay settings_panel() {
        auto rows = settings_panel_rows(statistics_, debug_, frame_times_, *accessibility_, sound_.settings(),
                                        my_data_.rows(), kinetra::view_row(*chosen_view_));
        const bool edits = place_ == Place::editor;
        if (edits)
            for (auto &row : rows)
                if (auto *help = std::get_if<kinetra::HelpSection>(&row);
                    help && help->label == "SIM CONTROLS")
                    help->lines = editor_help();
        return gif_.on(SettingsOverlay(
            std::move(rows), edits ? nullptr : &debug_,
            {place_ == Place::trial ? "EDITOR" : "BLUEPRINTS", SessionRequest::configurations}));
    }
    bool renew_settings() {
        const auto place = !editor_ ? Place::factory : controller_.loaded() ? Place::trial : Place::editor;
        if (place == place_)
            return false;
        place_ = place;
        settings_ = settings_panel();
        return true;
    }
    Input without_earlier_fingers(Input input) const {
        std::erase_if(input.fingers, [this](const kinetra::Finger &finger) {
            return finger.went_down <= touches_before_place_;
        });
        return input;
    }
    void advance_editor(double elapsed, const Input &pointer, Camera2D &camera) {
        if (my_data_.renewed(settings_, pointer))
            settings_ = settings_panel();
        const Input world = guide_.world_input(pointer, settings_.visible());
        const bool modal = settings_.update(editor_->for_settings(world), camera);
        gif_.follow(settings_);
        if (settings_.request() == SessionRequest::configurations) {
            sound_.click_if(kinetra_lab::pointer_pressed(pointer));
            desk_.put_away(*editor_);
            editor_.reset();
            controller_.drop_aside();
            screen_.renew(desk_.cards(), desk_.file());
            if (renew_settings())
                touches_before_place_ = touches_;
            explain_blueprint_screen(pointer, camera.viewport);
            return;
        }
        const Input input = gif_.left_for_game(settings_, world);
        const auto event =
            editor_->update(input, camera.viewport, gif_.button(), elapsed, modal || guide_.explaining());
        sound_.click_if(event.clicked || (kinetra_lab::pointer_pressed(pointer) &&
                                          (modal || !kinetra_lab::pointer_pressed(input))));
        desk_.follow(*editor_);
        if (event.run || event.go_on) {
            const auto floor = desk_.named(editor_->draft().recorded());
            if (event.go_on ? controller_.continue_with(floor) : controller_.run(floor))
                editor_->let_run_go();
            else {
                editor_->say(controller_.message());
                controller_.clear_message();
            }
        }
        editor_frame(pointer, camera, elapsed, nullptr);
        guide_registered_ = true;
        guide_.remember_shown(pointer);
    }
    void editor_frame(const Input &input, const Camera2D &camera, double elapsed, Runtime *runtime) {
        guide_.keep_clear({});
        guide_.frame(input, camera, elapsed, runtime, settings_.visible(), [&](ui::Frame &frame) {
            editor_->explain(frame, camera.viewport, gif_.button());
            settings_.explain(frame, camera.viewport, cards_of_settings());
        });
    }
    void render_editor(Runtime &runtime) {
        runtime.begin(world_background);
        editor_->draw(runtime, gif_.button(),
                      settings_.visible() ? std::nullopt : std::optional{guide_.shown_input().mouse});
        settings_.draw(runtime);
        editor_frame(guide_.shown_input(), runtime.camera, 0, &runtime);
        runtime.end();
    }
    SettingsCards cards_of_settings() const {
        SettingsCards cards = settings_cards;
        if (place_ == Place::editor)
            cards.leave = "i4sim.editor.leave";
        else if (place_ == Place::trial)
            cards.leave = "i4sim.editor.back";
        if (place_ != Place::factory || own_run_)
            cards.exit = "i4sim.editor.exit";
        return cards;
    }
    HudContent hud_content() const {
        return {statistics_,
                controller_.selected_producer(),
                controller_.description(),
                controller_.message(),
                ups_.rate(),
                &controls_,
                message_age_,
                recovery_panel_ ? std::optional{recovery_panel_->rect} : std::nullopt};
    }
    void follow_message(double elapsed) {
        if (controller_.message_revision() != seen_message_) {
            seen_message_ = controller_.message_revision();
            message_age_ = 0;
        } else if (std::isfinite(elapsed) && elapsed > 0) {
            message_age_ += elapsed;
        }
    }
    std::optional<InspectorSnapshot> inspection() const {
        const auto selected = controller_.selected_mover();
        if (!selected || settings_.visible())
            return std::nullopt;
        auto snapshot = inspect_mover(controller_.simulation(), *selected);
        snapshot.lock = controller_.camera_locked();
        return snapshot;
    }

    void ui_frame(const Input &input, const Camera2D &camera, double elapsed, Runtime *runtime) {
        const auto entries =
            kinetra::entries_while_visible(menu_, [this] { return controller_.menu(layer_color); });
        guide_.keep_clear(controls_.areas(guide_.theme()));
        const kinetra::SceneCamera eye{camera, guide_.view()};
        guide_.frame(input, eye, elapsed, runtime, settings_.visible(), [&](ui::Frame &frame) {
            if (report_) {
                report_frame(frame, {{0, 0}, camera.viewport},
                             runtime != nullptr || settings_.visible() || settings_.pointer_taken());
                return;
            }
            explain_screen(frame, entries, eye);
            if (!settings_.visible() && !compare_.comparing()) {
                frame.explain(toolbar().report, report_button_card);
                frame.explain(toolbar().edit, edit_button_card);
            }
            if (!settings_.visible()) {
                frame.explain(toolbar().compare, compare_button_card);
                if (compare_.chooser().shown())
                    frame.explain(chooser_layout(camera.viewport, gif_.button()).panel, compare_chooser_card);
                if (compare_.comparing())
                    frame.explain(kinetra_lab::side_by_side(compare_area(camera.viewport)).between,
                                  compare_view_card);
            }
            if (!settings_.visible())
                for (const auto &chip : chips_)
                    frame.explain(chip.rect, disruption_chip_card);
            if (!settings_.visible() && recovery_panel_)
                frame.explain(recovery_panel_->rect, recovery_panel_card);
        });
    }

    void watch_report_button(const Input &pointer) {
        const auto point = kinetra::ui_actions(pointer).point;
        const bool shown = toolbar_shown() && !compare_.comparing();
        const auto button = toolbar().report;
        report_lit_ = shown && button.contains(pointer.mouse);
        if (shown && point.started && button.contains(point.position))
            report_asked_ = true;
    }
    void place_disruption_view(const ui::Theme &theme, const Camera2D &camera) {
        const auto &simulation = controller_.simulation();
        recovery_panel_ = recovery_panel(theme, camera.viewport, simulation);
        if (compare_.comparing())
            recovery_panel_.reset();
        chips_.clear();
        if (settings_.visible() || report_)
            return;
        const auto next = controller_.selected_disruptions();
        if (!compare_.comparing()) {
            chips_ = disruption_chips(theme, simulation, next, camera, guide_.device(), density_,
                                      recovery_panel_ ? std::optional{recovery_panel_->rect} : std::nullopt,
                                      guide_.view());
            return;
        }
        const auto side = kinetra_lab::side_by_side(compare_area(camera.viewport)).a;
        Camera2D half = half_camera_;
        half.viewport = side.size;
        chips_ = disruption_chips(theme, simulation, next, half, guide_.device(), density_, std::nullopt,
                                  guide_.view());
        for (auto &chip : chips_)
            chip.rect.corner += side.corner;
    }
    std::optional<std::size_t> chip_at(Vec2 point) {
        if (chips_.empty() || on_panel_control(point))
            return std::nullopt;
        for (std::size_t i = 0; i < chips_.size(); ++i)
            if (disruption_chip_hit(chips_[i], point, guide_.device(), density_))
                return i;
        return std::nullopt;
    }
    void watch_chip(const Input &pointer, const Camera2D &camera) {
        density_ = pointer.density;
        place_disruption_view(ui::theme_for(*accessibility_, i4sim::theme()), camera);
        if (compare_.chooser().shown()) {
            chip_lit_.reset();
            return;
        }
        chip_lit_ = chip_at(pointer.mouse);
        const auto point = kinetra::ui_actions(pointer).point;
        if (!point.started)
            return;
        if (const auto hit = chip_at(point.position)) {
            controller_.disrupt(chips_[*hit].disruption);
            chip_lit_.reset();
        }
    }
    Input without_chip(Input input) {
        if (chips_.empty())
            return input;
        std::erase_if(input.fingers,
                      [&](const kinetra::Finger &finger) { return chip_at(finger.start).has_value(); });
        return chip_at(input.mouse) ? kinetra_lab::without_presses(input) : input;
    }
    void watch_edit_button(const Input &world) {
        const auto point = kinetra::ui_actions(world).point;
        edit_lit_ = edit_shown() && toolbar().edit.contains(world.mouse);
        edit_asked_ = point.started && on_edit(point.position, kinetra::ui::touch_minimum(world));
    }
    bool edit_shown() const { return toolbar_shown() && !compare_.comparing() && !guide_.explaining(); }
    RunToolbar toolbar() const { return run_toolbar(gif_.button(), window_.x); }
    bool on_edit(Vec2 at, float smallest) {
        return edit_shown() && on_edit_button(at, smallest, gif_.button(), window_.x) &&
               (toolbar().edit.contains(at) || !on_run_panel(at));
    }
    bool on_run_panel(Vec2 at) {
        if (chip_at(at))
            return true;
        if (compare_.chooser().shown() && chooser_layout(window_, gif_.button()).panel.contains(at))
            return true;
        if (on_debug_menu(at))
            return true;
        const auto panel = inspector_bounds();
        return panel && panel->overlaps({at, at});
    }
    bool on_panel_control(Vec2 at) {
        if (on_debug_menu(at))
            return true;
        const auto panel = inspector_bounds();
        return panel && panel->overlaps({at, at}) && at.y < panel->min.y + inspector_title_height;
    }
    bool on_debug_menu(Vec2 at) {
        return menu_.visible && menu_.panel_rect(window_, controller_.menu(layer_color).size()).contains(at);
    }
    std::optional<kinetra::Aabb> inspector_bounds() const {
        const auto snapshot = inspection();
        const auto area = panel_layout(snapshot, window_).inspector;
        return area ? std::optional{inspector_.bounds(*snapshot, *area)} : std::nullopt;
    }
    kinetra::InspectorLayout panel_layout(const std::optional<InspectorSnapshot> &snapshot,
                                          Vec2 viewport) const {
        return layout_below_toolbar(menu_, viewport, inspector_, snapshot ? &*snapshot : nullptr,
                                    frame_times_, gif_.button());
    }
    void follow_edit() {
        if (std::exchange(edit_asked_, false) && !report_)
            edit_running_floor();
    }
    void edit_running_floor() {
        if (!editor_) {
            const auto refusal = refusal_of([this] {
                if (own_run_)
                    return desk_.open_own(editor_, *own_run_);
                return desk_.open_copy(editor_, controller_.simulation().blueprint(),
                                       controller_.blueprint().plays_scenario());
            });
            if (refusal)
                controller_.show_for_a_while(*refusal);
        }
        stops_for_editor_ = editor_.has_value();
    }
    void hand_run_to_editor() {
        const auto &simulation = controller_.simulation();
        const auto stopped = simulation.ticks() > 0 ? std::optional{simulation.time()} : std::nullopt;
        if (auto run = controller_.set_aside()) {
            editor_->hold_run(std::move(run));
            return;
        }
        editor_->run_stopped(stopped);
        controller_.close_later();
    }
    Input without_toolbar_buttons(Input input) {
        if (!toolbar_shown())
            return input;
        const float smallest = kinetra::ui::touch_minimum(input);
        std::erase_if(input.fingers,
                      [&](const kinetra::Finger &finger) { return on_edit(finger.start, smallest); });
        const auto [report, compare, edit] = toolbar();
        for (const auto &button : {report, compare, edit})
            input = without_button(std::move(input), button);
        return input;
    }
    static Input without_button(Input input, const ui::Rect &button) {
        std::erase_if(input.fingers,
                      [&](const kinetra::Finger &finger) { return button.contains(finger.start); });
        return button.contains(input.mouse) ? kinetra_lab::without_presses(input) : input;
    }
    bool toolbar_shown() const { return !settings_.visible() && !report_; }
    static Vec2 compare_half(Vec2 viewport) {
        return kinetra_lab::side_by_side(compare_area(viewport)).a.size;
    }
    void watch_compare_button(const Input &pointer) {
        const auto point = kinetra::ui_actions(pointer).point;
        const bool shown = toolbar_shown();
        const auto button = toolbar().compare;
        compare_lit_ = shown && button.contains(pointer.mouse);
        if (shown && point.started && button.contains(point.position))
            compare_asked_ = true;
    }
    static Input without_pointer(Input input) {
        input.fingers.clear();
        input.wheel = 0;
        return kinetra_lab::without_presses(input);
    }
    void choose_compare(const Input &raw, const Input &world, Vec2 viewport) {
        if (!toolbar_shown()) {
            compare_.chooser().show(false);
            return;
        }
        Input keyed = world;
        keyed.held = raw.held;
        keyed.pressed = raw.pressed;
        const bool toggle = compare_asked_ || (compare_.chooser().shown() && keyed.hit(kinetra::Key::c));
        compare_asked_ = false;
        if (toggle && compare_.chooser().shown()) {
            compare_.chooser().show(false);
            compare_toggled_ = true;
            return;
        }
        if (const auto choice = compare_.chooser().update(keyed, viewport))
            start_compare(*choice);
        if (toggle) {
            compare_toggled_ = true;
            if (compare_.comparing())
                end_compare();
            else
                compare_.chooser().show(true);
        }
    }
    void follow_compare(double elapsed) {
        if (actions_[FactoryAction::compare].started && !compare_toggled_) {
            if (compare_.comparing())
                end_compare();
            else
                compare_.chooser().show(toolbar_shown());
        }
        compare_toggled_ = false;
        compare_.advance(controller_.blueprint(), elapsed);
    }
    void follow_feedback(double elapsed) {
        if (compare_.comparing())
            feedback_.clear();
        else
            feedback_.advance(elapsed, controller_.simulation(), controller_.blueprint().generation());
    }
    void start_compare(CompareChoice choice) {
        const bool running = controller_.simulation().running();
        controller_.restart();
        if (!controller_.loaded())
            return;
        if (running && controller_.awaiting_start())
            controller_.time().set_paused(false);
        close_report();
        controller_.fit_later();
        compare_.start(controller_.blueprint(), choice);
    }
    void end_compare() {
        if (!compare_.comparing())
            return;
        compare_.end();
        controller_.fit_later();
    }
    void leave_compare() {
        compare_.chooser().show(false);
        end_compare();
    }
    FactoryActions compared_actions(const Input &input, Vec2 viewport) {
        auto actions = actions_;
        const Vec2 at = actions.point.position;
        if (actions.point.started && controller_.awaiting_start() &&
            start_button(viewport).overlaps({at, at}))
            controller_.time().set_paused(false);
        const auto sides = kinetra_lab::side_by_side(compare_area(viewport));
        actions.point.started =
            actions.point.started && sides.a.contains(at) && !actions[FactoryAction::shift].held;
        actions.point.position = at - (sides.b.contains(at) ? sides.b.corner : sides.a.corner);
        actions.app.at(static_cast<std::size_t>(FactoryAction::hold)) = {};
        if (actions.panning && guide_.view().mode == kinetra::ViewMode::perspective)
            drag_in_own_half(actions, input, at, sides);
        return actions;
    }
    static void drag_in_own_half(FactoryActions &actions, const Input &input, Vec2 at,
                                 const kinetra_lab::SideBySide &sides) {
        const auto finger = std::ranges::find_if(input.fingers, &kinetra::Finger::down);
        const Vec2 began = actions.dragging && actions.drag_from ? *actions.drag_from
                           : finger != input.fingers.end()       ? finger->start
                                                                 : at;
        const bool between = !sides.a.contains(began) && !sides.b.contains(began);
        const auto &own = sides.b.contains(between ? at : began) ? sides.b : sides.a;
        const auto below_top = [&](Vec2 pixel) {
            return Vec2{pixel.x, std::max(pixel.y, own.top())} - own.corner;
        };
        actions.pan = below_top(at) - below_top(at - actions.pan);
        actions.point.position = below_top(at);
    }
    void open_report() {
        report_ = run_report(controller_.simulation());
        report_state_ = {};
        report_closed_ = false;
    }
    void close_report() {
        report_.reset();
        report_state_.reset();
        report_asked_ = false;
        report_closed_ = false;
    }
    void follow_report(double elapsed) {
        const bool finished = controller_.simulation().state() == RunState::finished;
        if (!finished)
            finish_reported_ = false;
        if (report_) {
            if (!settings_.visible())
                report_state_.advance(elapsed);
            return;
        }
        if (compare_.comparing()) {
            finish_reported_ = finished;
        } else if (finished && !finish_reported_) {
            finish_reported_ = true;
            open_report();
        } else if (actions_[FactoryAction::report].started || report_asked_) {
            open_report();
        }
        report_asked_ = false;
    }
    void report_frame(ui::Frame &frame, ui::Rect area, bool drawn_only) {
        const auto screen = fitted_report_screen(frame, area, *report_);
        const auto toolbar = kinetra::SettingsOverlay::toolbar_targets(
            gif_.button(), debug_ ? kinetra::DebugButton::shown : kinetra::DebugButton::hidden);
        const bool go_on = ui::end_screen(frame, area, screen, report_state_, toolbar);
        if (frame.runtime())
            if (const auto view = busiest_view(frame, area, screen))
                draw_busiest(frame, *view, report_->presence, report_state_.opacity(frame.theme().motion));
        if (drawn_only || guide_.explaining() || !report_state_.unlocked())
            return;
        if (go_on || frame.input().hit(kinetra::Key::escape) || frame.input().hit(kinetra::Key::p))
            report_closed_ = true;
    }
    void take_report_choice() {
        if (report_closed_)
            close_report();
    }
    void explain_screen(ui::Frame &frame, std::span<const DebugEntry> entries,
                        const kinetra::SceneCamera &eye) const {
        const Vec2 viewport = eye.camera().viewport;
        const auto &simulation = controller_.simulation();
        if (compare_.comparing())
            explain_hud(frame, viewport, simulation,
                        {.statistics = false,
                         .selected_producer = std::nullopt,
                         .description = {},
                         .message = {},
                         .measured_ups = 0,
                         .controls = &controls_});
        else {
            explain_world(frame, simulation, eye);
            explain_hud(frame, viewport, simulation, hud_content());
        }
        if (controller_.awaiting_start())
            explain_start_button(frame, start_button(viewport));
        menu_.explain(frame, viewport, entries, "i4sim.menu.panel");
        const auto snapshot = inspection();
        const auto panels = panel_layout(snapshot, viewport);
        if (panels.inspector)
            inspector_.explain(frame, *snapshot, *panels.inspector,
                               {.panel = "i4sim.inspector.panel",
                                .close = "i4sim.inspector.close",
                                .lock = "i4sim.inspector.lock"});
        if (panels.graph)
            frame.explain(kinetra::FrameTimeGraph::bounds(*panels.graph, panels.graph_scale),
                          "i4sim.hud.frame_times");
        settings_.explain(frame, viewport, cards_of_settings());
    }
    void explain_blueprint_screen(const Input &input, Vec2 viewport) {
        ui::Frame frame(input, theme_, kinetra::DebugMenu::scale(viewport), screen_state_);
        screen_.explain(frame, viewport);
        screen_explained_ = frame.explained();
        guide_registered_ = false;
    }
    void refresh_catalog() {
        try {
            screen_.refresh(desk_.cards());
            controller_.clear_message();
        } catch (const std::exception &e) {
            controller_.report_error(e.what());
        }
    }

    template <typename Open> static std::optional<std::string> refusal_of(Open open) {
        try {
            return open();
        } catch (const std::exception &e) {
            return e.what();
        }
    }
    void rename(FloorFile floor, std::string_view name) {
        if (auto refusal = desk_.files().rename(floor, name)) {
            if (desk_.files().outdated(floor))
                screen_.changed_elsewhere(desk_.cards(), floor, std::move(*refusal));
            else
                screen_.refuse(floor, std::move(*refusal));
        } else
            screen_.renamed(desk_.cards(), floor);
    }
    void remove(const FloorFile &floor) {
        if (auto refusal = desk_.files().remove(floor))
            screen_.still_there(desk_.cards(), floor, std::move(*refusal));
        else
            screen_.removed(desk_.cards());
    }
    static void add_sentence(std::string &text, std::string_view sentence) {
        if (!text.empty())
            text += text.ends_with('.') ? " " : ". ";
        text += sentence;
    }
    std::string open_taken(const Input &input) {
        std::string refusals;
        std::optional<OpenedFloor> last;
        const auto open = [&](const kinetra_lab::TakenIn &taken) {
            auto opened = taken.state == kinetra_lab::TakenIn::State::chosen
                              ? desk_.files().take_in(taken.bytes, taken.name)
                              : OpenedFloor{.refusal = taken.refusal};
            if (opened.file)
                last = std::move(opened);
            else
                add_sentence(refusals, opened.refusal);
        };
        for (const auto &path : input.dropped)
            open(picker_.take_dropped(path));
        if (const auto picked = std::exchange(picked_, std::nullopt))
            open(*picked);
        if (last)
            screen_.opened(desk_.cards(), *last, input.mouse);
        return refusals;
    }
    void take_file(const Input &input) {
        using State = kinetra_lab::TakenIn::State;
        auto taken = picker_.take(input);
        if (taken.state == State::waiting)
            return;
        const bool asked_in_launcher = std::exchange(from_launcher_, false);
        if (taken.state != State::cancelled)
            picked_ = std::move(taken);
        else if (asked_in_launcher)
            back_to_list_ = true;
    }
    void refuse_file(const std::string &message) {
        screen_.close_panel();
        controller_.report_error(message);
    }
    void ask_for_file() {
        ask_for_file_ = false;
        if (picker_.can_ask()) {
            controller_.clear_message();
            picker_.ask();
        } else
            refuse_file("No file dialog can open here: drop the file on this window instead.");
    }
    void open_files(const Input &input) {
        from_launcher_ = false;
        controller_.clear_message();
        if (const auto refusals = open_taken(input); !refusals.empty())
            refuse_file(refusals);
    }
    void advance_screen(const Input &input, Vec2 viewport) {
        if ((picked_ || !input.dropped.empty()) && screen_.available()) {
            open_files(input);
            return;
        }
        if (ask_for_file_ && (picker_.can_ask() || rendered_))
            ask_for_file();
        const auto event = screen_.update(input, viewport, controller_.message());
        sound_.click_if(event.clicked);
        from_launcher_ = from_launcher_ && event.action == ScreenAction::none && !event.clicked;
        switch (event.action) {
        case ScreenAction::leave:
            leave_ = true;
            break;
        case ScreenAction::exit:
            exit_ = true;
            break;
        case ScreenAction::load:
            own_run_.reset();
            controller_.load(event.blueprint);
            break;
        case ScreenAction::new_floor:
            controller_.clear_message();
            desk_.open_new(editor_);
            break;
        case ScreenAction::open_file:
            ask_for_file();
            break;
        case ScreenAction::run_own:
            if (controller_.run(*event.floor->floor))
                own_run_ = event.floor;
            break;
        case ScreenAction::edit_own:
            if (const auto refusal = refusal_of([&] { return desk_.open_own(editor_, *event.floor); }))
                controller_.report_error(*refusal);
            break;
        case ScreenAction::edit_copy:
            if (const auto refusal = refusal_of([&] { return desk_.open_copy(editor_, event.blueprint); }))
                controller_.report_error(*refusal);
            break;
        case ScreenAction::rename:
            rename(*event.floor, event.name);
            break;
        case ScreenAction::save_file:
            screen_.saved_file(
                hand_out_floor(*event.floor->floor, kinetra_lab::downloads_place(files_.get())));
            break;
        case ScreenAction::remove:
            remove(*event.floor);
            break;
        case ScreenAction::rediscover:
            refresh_catalog();
            break;
        case ScreenAction::dismiss:
            controller_.clear_message();
            break;
        case ScreenAction::none:
            break;
        }
    }

    FactoryController controller_;
    std::optional<RunReport> report_;
    ui::EndScreenState report_state_;
    bool report_asked_{}, report_closed_{}, report_lit_{}, finish_reported_{};
    bool edit_lit_{}, edit_asked_{}, stops_for_editor_{};
    CompareView compare_;
    Camera2D half_camera_{};
    bool compare_lit_{}, compare_asked_{}, compare_toggled_{};
    std::vector<DisruptionChip> chips_;
    std::optional<RecoveryPanel> recovery_panel_;
    std::optional<std::size_t> chip_lit_;
    std::uint64_t seen_message_{};
    double message_age_{};
    float density_{1};
    enum class Place { factory, editor, trial };
    BlueprintScreen screen_;
    FloorDesk desk_;
    std::shared_ptr<kinetra_lab::PageFiles> files_;
    kinetra_lab::FilePicker picker_;
    std::optional<kinetra_lab::TakenIn> picked_;
    bool ask_for_file_{}, from_launcher_{}, back_to_list_{}, rendered_{};
    std::optional<FloorEditor> editor_;
    std::optional<FloorFile> own_run_;
    Place place_{Place::factory};
    Vec2 window_{};
    std::uint64_t touches_{}, touches_before_place_{};
    bool leave_{}, exit_{};
    DebugMenu menu_;
    InspectorView inspector_;
    bool statistics_{true}, debug_{true}, frame_times_{};
    kinetra::TickBudget budget_;
    Feedback feedback_;
    kinetra::RateCounter ups_;
    kinetra::ui::TouchControls<FactoryAction> controls_{touch_controls()};
    FactoryActions actions_{};
    std::vector<std::uint64_t> panel_touches_;
    bool start_lit_{};
    std::shared_ptr<kinetra::Accessibility> accessibility_;
    std::shared_ptr<kinetra::ViewSettings> chosen_view_;
    kinetra_lab::DataRows my_data_;
    kinetra_lab::SoundCues sound_;
    kinetra_lab::GifToolbar gif_;
    SettingsOverlay settings_{settings_panel()};
    kinetra_lab::Guide guide_;
    ui::Theme theme_{i4sim::theme()};
    ui::FrameState screen_state_;
    ui::ExplainRegistry screen_explained_;
    bool guide_registered_{};
};
}

std::unique_ptr<kinetra_lab::Session> create_session(std::uint32_t seed,
                                                     const std::filesystem::path &directory,
                                                     const std::optional<std::filesystem::path> &initial,
                                                     bool running, unsigned ups,
                                                     std::shared_ptr<kinetra_lab::GuideMemory> guide) {
    return std::make_unique<FactorySession>(seed, directory, initial, running, ups, std::move(guide));
}

std::unique_ptr<kinetra_lab::Session> create_floor_session(const FloorStart &start, std::uint32_t seed,
                                                           const std::filesystem::path &directory,
                                                           unsigned ups,
                                                           std::shared_ptr<kinetra_lab::GuideMemory> guide) {
    auto session =
        std::make_unique<FactorySession>(seed, directory, std::nullopt, false, ups, std::move(guide));
    session->start(start);
    return session;
}
}
