#include "i4sim/presentation/session.h"
#include "../cards.h"

#include "i4sim/controller.h"
#include "i4sim/presentation/detail/blueprint_screen.h"
#include "i4sim/presentation/detail/hud.h"
#include "i4sim/presentation/detail/world_view.h"
#include "i4sim/presentation/end_report.h"
#include "i4sim/presentation/theme.h"
#include "i4sim/simulation/event_log_entry.h"
#include "i4sim/simulation/inspector.h"

#include "kinetra_lab/debug.h"
#include "kinetra_lab/guide.h"
#include "kinetra_lab/input.h"
#include "kinetra_lab/session.h"
#include "kinetra_lab/settings.h"
#include "kinetra_lab/sound.h"
#include <kinetra/runtime/debug_menu.h>
#include <kinetra/runtime/frame_time_graph.h>
#include <kinetra/runtime/hud_text.h>
#include <kinetra/runtime/inspector_layout.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/ui/touch_controls.h>
#include <kinetra/simulation/clock.h>
#include <kinetra/view/timing.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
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
                                                      std::vector<kinetra::ActionRow> my_data) {
    std::vector<std::string> sim_controls{"DRAG  MOVE",
                                          "CLICK SELECT / RIGHT BLOCK",
                                          "SHIFT + RIGHT CLICK  INSPECT",
                                          "SHIFT CLICK FREE MOVER GOAL",
                                          "R  RESET",
                                          "P  REPORT"};
    return kinetra_lab::with_cards(
        kinetra_lab::settings_rows(
            statistics, debug, frame_times, accessibility, sound, sim_controls,
            {"1 - 6  TOGGLE LAYERS", "Q / E  HALVE / DOUBLE UPS", "G WORKLOAD / F FIT"}, std::move(my_data)),
        "i4sim");
}

namespace {
using namespace kinetra;
namespace ui = kinetra::ui;

ui::Rect sketch_ring(Vec2 center, float radius) {
    return {{center.x - radius, center.y - radius}, {2 * radius, 2 * radius}};
}

void sketch_text(Runtime &runtime, std::string_view text, Vec2 at, Color color) {
    const auto &theme = ui::overlay_theme(runtime);
    ui::draw_text(runtime, theme, ui::TextRole::body, text, at, 1, color);
}

ui::Rect sketch_button(Runtime &runtime, Vec2 corner, std::string_view text, bool lit, float width = 0) {
    const auto &theme = ui::overlay_theme(runtime);
    const float w = width > 0 ? width : ui::text_width(theme, ui::TextRole::body, text) + 20;
    const ui::Rect rect{corner, {w, 30}};
    ui::draw_text_button(runtime, theme, rect, text, 1, lit);
    return rect;
}

void sketch_panel(Runtime &runtime, ui::Rect rect) {
    ui::draw_frame(runtime, rect, ui::panel_frame(ui::overlay_theme(runtime)), 1);
}

void sketch_mark(Runtime &runtime, Vec2 at, float radius, Color color, float width = 3) {
    ui::draw_frame(runtime, sketch_ring(at, radius), {{0, 0, 0, 0}, color, width, radius}, 1);
}

void sketch_recovery(Runtime &runtime, Vec2 viewport, std::string_view what) {
    const auto &colors = ui::overlay_theme(runtime).colors;
    const float width = std::min(300.f, viewport.x - 16);
    const ui::Rect box{{viewport.x - width - 8, 44}, {width, 104}};
    sketch_panel(runtime, box);
    const float x = box.left() + 10;
    sketch_text(runtime, "RECOVERY", {x, box.top() + 10}, colors.bright);
    sketch_text(runtime, what, {x, box.top() + 32}, colors.danger);
    sketch_text(runtime, "THROUGHPUT 71% OF BEFORE", {x, box.top() + 52}, colors.warning);
    sketch_text(runtime, "BACK IN --   LATE 6   LOST 0", {x, box.top() + 72}, colors.text);
}

void draw_sketch(Runtime &runtime, const Simulation &simulation) {
    const char *which = std::getenv("I4SIM_SKETCH");
    if (!which)
        return;
    const auto &colors = ui::overlay_theme(runtime).colors;
    const Vec2 viewport = runtime.camera.viewport;
    const bool phone = viewport.x < viewport.y;
    const auto screen = [&runtime](Vec2 world) { return runtime.camera.world_to_screen(flip_y(world)); };
    const auto &movers = simulation.fleet().movers;
    const auto on_screen = [&](Vec2 p) {
        return p.x > 40 && p.x < viewport.x - 40 && p.y > 170 && p.y < viewport.y - 140;
    };
    std::vector<Vec2> visible;
    for (const auto &m : movers)
        if (on_screen(screen(m.body.position)))
            visible.push_back(screen(m.body.position));
    const Vec2 broken = visible.size() > 0 ? visible[0] : viewport / 2.f;
    const Vec2 chosen = visible.size() > 2 ? visible[2] : viewport / 3.f;
    const float ring = std::max(10.f, runtime.camera.pixels_per_unit * movers.front().body.radius * 1.6f);
    const std::string mode = which;
    if (mode == "a") {
        sketch_mark(runtime, broken, ring, colors.danger, 4);
        sketch_text(runtime, "X", {broken.x - 4, broken.y - 5}, colors.danger);
        sketch_mark(runtime, chosen, ring, colors.accent, 3);
        const float chip_x = std::min(chosen.x + ring + 6, viewport.x - 170);
        const auto chip = sketch_button(runtime, {chip_x, chosen.y - 15}, "B  BREAK MOVER", true);
        sketch_button(runtime, {chip.left(), chip.bottom() + 4}, "SHIFT B  BLOCK AISLE", false);
        sketch_text(runtime, phone ? "TAP A MOVER, AISLE OR PRODUCER" : "CLICK OR TAP A MOVER, AISLE OR PRODUCER;",
                    {12, phone ? 160.f : 50.f}, colors.bright);
        sketch_text(runtime, phone ? "THEN TAP ITS CHIP" : "B (OR ITS CHIP) BREAKS IT, B AGAIN REPAIRS",
                    {12, phone ? 180.f : 70.f}, colors.text);
        sketch_recovery(runtime, viewport, "MOVER 4 FAILED  0:42 AGO");
        return;
    }
    if (mode == "b") {
        const auto report = report_button_rect();
        const auto button = sketch_button(runtime, {report.right() + 8, report.top()}, "X  DISRUPT", true);
        const float width = phone ? viewport.x - 16 : 240;
        const float left = phone ? 8 : button.left();
        const ui::Rect menu{{left, button.bottom() + 6}, {width, 4 * 36 + 16}};
        sketch_panel(runtime, menu);
        const char *rows[] = {"1  BREAK A MOVER", "2  BLOCK AN AISLE", "3  STOP A PRODUCER", "4  RUSH ORDER"};
        for (int i = 0; i < 4; ++i)
            sketch_button(runtime, {menu.left() + 8, menu.top() + 8 + 36 * float(i)}, rows[i], i == 0, width - 16);
        const ui::Rect banner{{viewport.x / 2 - std::min(190.f, viewport.x / 2 - 8), viewport.y - 200},
                              {std::min(380.f, viewport.x - 16), 30}};
        sketch_panel(runtime, banner);
        sketch_text(runtime, "TAP A MOVER TO BREAK IT   ESC CANCELS", {banner.left() + 10, banner.top() + 10},
                    colors.warning);
        sketch_mark(runtime, chosen, ring, colors.warning, 3);
        sketch_mark(runtime, broken, ring, colors.danger, 4);
        if (!phone)
            sketch_recovery(runtime, viewport, "MOVER 4 FAILED  0:42 AGO");
        return;
    }
    const char *rows[] = {"7  BREAK A MOVER", "8  BLOCK AN AISLE", "9  STOP A PRODUCER", "0  RUSH ORDER"};
    if (phone) {
        const float w = (viewport.x - 24) / 2;
        for (int i = 0; i < 4; ++i)
            sketch_button(runtime, {8 + (w + 8) * float(i % 2), viewport.y - 230 + 36 * float(i / 2)}, rows[i],
                          i == 0, w);
    } else {
        const float w = 200;
        for (int i = 0; i < 4; ++i)
            sketch_button(runtime, {viewport.x - w - 8, viewport.y - 4 * 36 - 60 + 36 * float(i)}, rows[i], i == 0,
                          w);
    }
    sketch_mark(runtime, broken, ring, colors.danger, 4);
    sketch_text(runtime, "THE RUN PICKS THE TARGET FROM ITS SEED", {12, phone ? 160.f : 50.f}, colors.text);
    sketch_recovery(runtime, viewport, "MOVER 4 FAILED  0:42 AGO");
}

const SettingsCards settings_cards =
    kinetra::SettingsCards{.panel = "i4sim.settings.panel",
                           .settings_button = "i4sim.settings.settings_button",
                           .debug_button = "i4sim.settings.debug_button",
                           .leave = "i4sim.settings.blueprints",
                           .resume = "i4sim.settings.resume",
                           .exit = "i4sim.settings.exit"};

class FactorySession final : public kinetra_lab::Session {
  public:
    FactorySession(std::uint32_t seed, const std::filesystem::path &directory,
                   const std::optional<std::filesystem::path> &initial, bool running, unsigned ups,
                   std::shared_ptr<kinetra_lab::GuideMemory> guide)
        : controller_(seed, running, ups), screen_(directory),
          accessibility_(kinetra_lab::accessibility_of(guide)), my_data_(kinetra_lab::data_rows_of(guide)),
          sound_(kinetra_lab::sound_of(guide), kinetra_lab::silent_of(guide)),
          guide_(ui::CardCatalog{i4sim_cards()}, std::move(guide), "i4sim.hud.help") {
        refresh_catalog();
        if (initial)
            controller_.load(*initial);
    }
    FactorySession(const FactorySession &) = delete;
    FactorySession &operator=(const FactorySession &) = delete;

    void advance(double elapsed, const Input &raw, Camera2D &camera) override {
        const Input pointer = kinetra_lab::pointer_only(raw);
        const bool on_blueprint_screen = !controller_.loaded();
        if (!controller_.begin_frame(elapsed)) {
            close_report();
            if (on_blueprint_screen) {
                advance_screen(pointer, camera.viewport);
                explain_blueprint_screen(pointer, camera.viewport);
            }
            return;
        }
        watch_report_button(pointer);
        const Input input = without_report_button(guide_.world_input(pointer, settings_.visible()));
        sound_.click_if(kinetra_lab::pointer_pressed(pointer) && !kinetra_lab::pointer_pressed(input));
        advance_factory(elapsed, input, camera);
        if (!controller_.loaded()) {
            close_report();
            return;
        }
        follow_report(elapsed);
        ui_frame(pointer, camera, elapsed, nullptr);
        take_report_choice();
        guide_registered_ = true;
        guide_.remember_shown(pointer);
    }

    std::span<const kinetra_lab::SoundCues::Cue> sounds() const override { return sound_.pending(); }
    void render(Runtime &runtime) override {
        kinetra_lab::apply_accessibility(runtime, *accessibility_, i4sim::theme());
        sound_.flush(runtime);
        controller_.frame_rate().apply(runtime.pacer());
        if (!controller_.loaded()) {
            screen_.draw(runtime, controller_.message());
            return;
        }
        controller_.update_camera(runtime.camera);
        const auto &simulation = controller_.simulation();
        runtime.begin(world_background);
        draw_world(runtime, simulation, debug_ ? controller_.layers() : ViewLayers::none(),
                   controller_.selected_mover(),
                   [this](std::size_t mover) { return controller_.trail(mover); });
        draw_hud(runtime, simulation, hud_content());
        if (controller_.awaiting_start())
            draw_start_button(runtime, start_button(runtime.camera.viewport), start_lit_);
        controls_.draw(runtime, runtime.theme());
        if (menu_.visible)
            menu_.draw(runtime, controller_.menu(layer_color));
        const auto snapshot = inspection();
        kinetra::draw_inspector(runtime, menu_, &inspector_, snapshot ? &*snapshot : nullptr,
                                frame_times_ ? &runtime.pacer().frame_times() : nullptr,
                                kinetra_lab::statistics_space);
        settings_.draw(runtime);
        if (!settings_.visible() && !report_screen_)
            draw_report_button(runtime, report_lit_);
        ui_frame(guide_.shown_input(), runtime.camera, 0, &runtime);
        draw_sketch(runtime, simulation);
        runtime.end();
    }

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
    void advance_factory(double elapsed, const Input &input, Camera2D &camera) {
        if (controller_.loaded()) {
            log_time(controller_.simulation().ticks());
            controller_.record_events(log() && log()->enabled(events_category, kinetra::LogLevel::info));
        }
        const bool modal = settings_.update(input, camera) || report_screen_.has_value();
        controller_.suspend(settings_.visible() || report_screen_.has_value());
        if (settings_.request() == SessionRequest::configurations) {
            controller_.close_later();
            settings_.clear_request();
        }
        const auto entries =
            logged(kinetra::entries_while_visible(menu_, [this] { return controller_.menu(layer_color); }));
        const bool captured = settings_.update_debug(input, camera.viewport, menu_, entries);
        sound_.click_if(kinetra_lab::pointer_pressed(input) && (modal || captured));
        if (modal) {
            Input idle;
            idle.mouse = input.mouse;
            actions_ = controls_.read(idle, bindings(), actions_, camera.viewport);
            return;
        }
        const auto before = controller_.selected_mover();
        InspectorInput examination;
        kinetra::Aabb inspector_box{{1, 1}, {0, 0}};
        if (before && !captured) {
            const auto area =
                kinetra::inspector_area(menu_, camera.viewport, frame_times_, kinetra_lab::statistics_space);
            auto snapshot = inspect_mover(controller_.simulation(), *before);
            snapshot.lock = controller_.camera_locked();
            examination = inspector_.update(input, snapshot, area);
            inspector_box = inspector_.bounds(snapshot, area);
            if (examination.close)
                controller_.clear_selected_mover();
            else if (examination.toggle_lock)
                controller_.toggle_camera_lock();
        }
        const ui::Rect menu_rect{menu_.origin(camera.viewport),
                                 Vec2{DebugMenu::panel_width, DebugMenu::height(entries.size())} *
                                     DebugMenu::scale(camera.viewport)};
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
        actions_ = controls_.read(played, bindings(), actions_, camera.viewport);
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
            controller_.handle_input(elapsed, actions_, camera,
                                     {captured || examination.captured, debug_, world_drag});
            if (!controller_.loaded())
                return std::uint64_t{0};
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
        return SessionRequest::none;
    }

    std::string title() override { return "i4sim"; }

    std::vector<kinetra::DebugRowLabel> debug_rows() override {
        return controller_.loaded() ? kinetra::debug_row_labels(controller_.menu())
                                    : std::vector<kinetra::DebugRowLabel>{};
    }

    std::string status() override {
        if (!controller_.loaded())
            return controller_.message().empty() ? "Loadscreen" : "Loadscreen | " + controller_.message();
        const auto &simulation = controller_.simulation();
        const auto off = simulation.systems_off();
        return simulation.blueprint().name + (simulation.running() ? " | RUNNING" : " | PAUSED") +
               (off.empty() ? std::string() : " | " + kinetra::systems_off_line(off));
    }

  private:
    HudContent hud_content() const {
        return {statistics_,
                controller_.selected_producer(),
                controller_.description(),
                controller_.message(),
                ups_.rate(),
                &controls_};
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
        guide_.frame(input, camera, elapsed, runtime, settings_.visible(), [&](ui::Frame &frame) {
            if (report_screen_) {
                report_frame(frame, {{0, 0}, camera.viewport}, runtime != nullptr || settings_.visible());
                return;
            }
            explain_screen(frame, entries, camera.viewport);
            if (!settings_.visible())
                frame.explain(report_button_rect(), report_button_card);
        });
    }

    void watch_report_button(const Input &pointer) {
        const auto point = kinetra::ui_actions(pointer).point;
        const bool shown = !settings_.visible() && !report_screen_;
        report_lit_ = shown && report_button_rect().contains(pointer.mouse);
        if (shown && point.started && report_button_rect().contains(point.position))
            report_asked_ = true;
    }
    Input without_report_button(Input input) const {
        const auto button = report_button_rect();
        std::erase_if(input.fingers,
                      [&](const kinetra::Finger &finger) { return button.contains(finger.start); });
        return button.contains(input.mouse) ? kinetra_lab::without_presses(input) : input;
    }
    void open_report() {
        report_ = run_report(controller_.simulation());
        report_screen_ = end_report_screen(*report_);
        report_state_ = {};
        if (accessibility_->calm)
            report_state_.fade = 0;
        report_closed_ = false;
    }
    void close_report() {
        report_screen_.reset();
        report_.reset();
        report_state_.reset();
        report_asked_ = false;
        report_closed_ = false;
    }
    void follow_report(double elapsed) {
        const bool finished = controller_.simulation().state() == RunState::finished;
        if (!finished)
            finish_reported_ = false;
        if (report_screen_) {
            if (!settings_.visible())
                report_state_.advance(elapsed);
            return;
        }
        if (finished && !finish_reported_) {
            finish_reported_ = true;
            open_report();
        } else if (actions_[FactoryAction::report].started || report_asked_) {
            open_report();
        }
        report_asked_ = false;
    }
    void report_frame(ui::Frame &frame, ui::Rect area, bool drawn_only) {
        const bool go_on = ui::end_screen(frame, area, *report_screen_, report_state_);
        if (frame.runtime())
            if (const auto view = busiest_view(frame, area, *report_screen_))
                draw_busiest(frame, *view, report_->presence, report_state_.opacity());
        if (drawn_only || !report_state_.unlocked())
            return;
        if (go_on || frame.input().hit(kinetra::Key::escape) || frame.input().hit(kinetra::Key::p))
            report_closed_ = true;
    }
    void take_report_choice() {
        if (report_closed_)
            close_report();
    }
    void explain_screen(ui::Frame &frame, std::span<const DebugEntry> entries, Vec2 viewport) const {
        const auto &simulation = controller_.simulation();
        explain_world(frame, simulation);
        explain_hud(frame, viewport, simulation, hud_content());
        if (controller_.awaiting_start())
            explain_start_button(frame, start_button(viewport));
        menu_.explain(frame, viewport, entries, "i4sim.menu.panel");
        const float scale = kinetra::inspector_graph_scale(menu_, viewport);
        auto graph = kinetra::FrameTimeGraph::origin(viewport);
        graph.x += kinetra::FrameTimeGraph::width * (1 - scale);
        if (const auto snapshot = inspection()) {
            const auto area =
                kinetra::inspector_area(menu_, viewport, frame_times_, kinetra_lab::statistics_space);
            const auto box = inspector_.bounds(*snapshot, area);
            if (box.min.x < box.max.x) {
                inspector_.explain(frame, *snapshot, area,
                                   {.panel = "i4sim.inspector.panel",
                                    .close = "i4sim.inspector.close",
                                    .lock = "i4sim.inspector.lock"});
                graph.y = box.max.y + 12;
            }
        }
        if (frame_times_ && scale > 0)
            frame.explain(
                {graph - Vec2{4, 4} * scale,
                 Vec2{kinetra::FrameTimeGraph::width + 8, kinetra::FrameTimeGraph::total_height} * scale},
                "i4sim.hud.frame_times");
        settings_.explain(frame, viewport, settings_cards);
    }
    void explain_blueprint_screen(const Input &input, Vec2 viewport) {
        ui::Frame frame(input, theme_, kinetra::DebugMenu::scale(viewport), screen_state_);
        screen_.explain(frame, viewport);
        screen_explained_ = frame.explained();
        guide_registered_ = false;
    }
    void refresh_catalog() {
        try {
            screen_.refresh();
            controller_.clear_message();
        } catch (const std::exception &e) {
            controller_.report_error(e.what());
        }
    }

    void advance_screen(const Input &input, Vec2 viewport) {
        const auto event = screen_.update(input, viewport, controller_.message());
        switch (event.action) {
        case ScreenAction::leave:
            leave_ = true;
            break;
        case ScreenAction::exit:
            exit_ = true;
            break;
        case ScreenAction::load:
            controller_.load(event.blueprint);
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
    std::optional<ui::EndScreen> report_screen_;
    ui::EndScreenState report_state_;
    bool report_asked_{}, report_closed_{}, report_lit_{}, finish_reported_{};
    BlueprintScreen screen_;
    bool leave_{}, exit_{};
    DebugMenu menu_;
    InspectorView inspector_;
    bool statistics_{true}, debug_{true}, frame_times_{};
    kinetra::TickBudget budget_;
    kinetra::RateCounter ups_;
    kinetra::ui::TouchControls<FactoryAction> controls_{touch_controls()};
    FactoryActions actions_{};
    std::vector<std::uint64_t> panel_touches_;
    bool start_lit_{};
    std::shared_ptr<kinetra::Accessibility> accessibility_;
    std::vector<kinetra::ActionRow> my_data_;
    kinetra_lab::SoundCues sound_;
    SettingsOverlay settings_{
        settings_panel_rows(statistics_, debug_, frame_times_, *accessibility_, sound_.settings(), my_data_),
        &debug_,
        {"BLUEPRINTS", SessionRequest::configurations}};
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
}
