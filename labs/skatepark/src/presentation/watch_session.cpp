#include "skatepark/presentation/watch_session.h"

#include "../cards.h"
#include "kinetra_lab/gif_button.h"
#include "kinetra_lab/settings.h"
#include "kinetra_lab/sound.h"
#include "skatepark/feel.h"
#include "skatepark/frame_room.h"
#include "skatepark/look.h"
#include "skatepark/pieces.h"
#include "skatepark/presentation/park_model.h"
#include "skatepark/presentation/ride_screen.h"
#include "skatepark/presentation/rider_model.h"
#include "skatepark/presentation/screen_parts.h"
#include "skatepark/presentation/skateboard.h"
#include "skatepark/presentation/theme.h"
#include "skatepark/presentation/watch_screen.h"
#include "skatepark/riders_by_time.h"
#include "skatepark/watch_controls.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/frame_time_graph.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/simulation/clock.h>
#include <kinetra/view/gestures.h>
#include <kinetra/view/sky_light.h>
#include <kinetra/view/time_control.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <iterator>
#include <limits>
#include <span>
#include <string>
#include <utility>

namespace skatepark {
namespace {

namespace ui = kinetra::ui;

constexpr std::uint64_t most_ticks = 6;

kinetra::Input nothing_pressed(const kinetra::Input &input) {
    auto quiet = kinetra_lab::without_presses(kinetra::without_keys(input));
    quiet.fingers.clear();
    quiet.wheel = 0;
    return quiet;
}

FrameLoad load_of(const WatchedPark &watched, const SkateboardModel &board, const RiderModel &rider) {
    std::vector<kinetra::LitPiece> pieces;
    board.show({}, 1, pieces);
    rider.show({}, 1, pieces);
    FrameLoad load{.park = watched.model.triangles(), .surroundings = watched.surroundings.triangles()};
    constexpr std::size_t drawn_and_shadowed = 2, corners = 3;
    for (const auto &piece : pieces)
        load.rider += drawn_and_shadowed * (piece.mesh->mesh().indices.size() / corners);
    return load;
}

class ParkWatch final : public WatchSession {
  public:
    ParkWatch(const WatchedPark &watched, const std::shared_ptr<kinetra_lab::GuideMemory> &guide,
              const WatchStart &start)
        : watched_(watched), start_(start), load_(load_of(watched, board_, rider_model_)),
          room_(start.by_frame_time ? room_to_grow(load_, start.riders) : room_for(load_, start.riders)),
          wanted_(room_.riders), crowd_(std::in_place, watched.park, room_.riders, start.seed),
          by_time_(start.by_frame_time
                       ? std::optional<RidersByTime>(std::in_place, start.riders, crowd_->count())
                       : std::nullopt),
          shown_(crowd_->count(), by_time_ ? by_time_->riders() : crowd_->count()),
          camera_(watched.park, watched.place), accessibility_(kinetra_lab::accessibility_of(guide)),
          my_data_(guide), sound_(kinetra_lab::sound_of(guide), kinetra_lab::silent_of(guide)),
          gif_press_(kinetra_lab::gif_press_of(guide)), gif_(gif_press_),
          guide_(ui::CardCatalog{skatepark_cards()}, guide, "skatepark.hud.help") {
        scene_.murals = watched.murals;
        dress(scene_, watched_.appearance);
        show_park();
        choose_first();
        film({}, 0, {1, 1});
        show_riders();
    }
    ParkWatch(const ParkWatch &) = delete;
    ParkWatch &operator=(const ParkWatch &) = delete;

    void advance(double elapsed, const kinetra::Input &pointer, kinetra::Camera2D &camera) override {
        begun_at_ = std::chrono::steady_clock::now();
        log_time(riders().ticks());
        const kinetra::Input panels = begun_.only(guide_.world_input(pointer, settings_.visible()));
        if (my_data_.renewed(settings_, panels))
            settings_ = settings_panel();
        const bool modal = settings_.update(panels, camera);
        settings_pointer_ = kinetra::ui_actions(panels).point.position;
        gif_.follow(settings_);
        gif_beside_ = !modal && another_finger_taps_gif(settings_, panels);
        if (gif_beside_)
            gif_press_->ask();
        const kinetra::Input input = gif_.left_for_game(settings_, panels);
        const bool live = !modal && !guide_.explaining();
        auto controls = read(live ? input : nothing_pressed(input), camera.viewport);
        const auto pressed = screen_frame(pointer, camera, elapsed, nullptr);
        guide_.remember_shown(pointer);
        const bool watches = live && !guide_.explaining();
        const bool measures = watches && !runs_every_due_tick();
        const bool usual_crowd = !by_time_ || count_riders(elapsed, measures);
        watched_.appearance.detail.frame(
            elapsed,
            {.counts = measures && usual_crowd, .shading = !watched_.model.shaded(), .reads = watches});
        const auto level = watched_.appearance.detail.level();
        if (std::exchange(detail_, level) != level && by_time_)
            by_time_->start_over();
        if (!watches)
            controls = {};
        left_ = controls.ride || (watches && pressed == WatchAction::ride);
        controls.camera |= watches && pressed == WatchAction::camera;
        controls.next |= watches && pressed == WatchAction::next;
        controls.pause |= watches && pressed == WatchAction::pause;
        if (controls.pause)
            time_.toggle_pause();
        change_crowd();
        if (watches)
            run(elapsed);
        if (controls.camera) {
            next_view();
            begun_.forget_fingers();
        }
        if (controls.next && chosen_)
            choose(shown_.next(*chosen_));
        if (watches && !pressed)
            pick(input, camera.viewport);
        if (pushes(controls))
            knows_.at(static_cast<std::size_t>(camera_.shows())) = true;
        film(controls, watches ? elapsed : 0, camera.viewport);
        if (by_time_ && watches && !paused())
            come_and_go(elapsed, camera.viewport);
        if (std::exchange(touch_view_, camera_.shows()) != camera_.shows())
            touch_ = watch_touch_controls(camera_.shows());
        watched_.appearance.suit(guide_.device());
        dress(scene_, watched_.appearance);
        shade();
        if (shown_hour_ != watched_.appearance.hour)
            show_park();
        show_riders();
        sound_.click_if(
            gif_beside_ || (watches && pressed) ||
            (kinetra_lab::pointer_pressed(pointer) && (modal || !kinetra_lab::pointer_pressed(input))));
    }

    void render(kinetra::Runtime &runtime) override {
        kinetra_lab::apply_accessibility(runtime, *accessibility_, theme());
        sound_.flush(runtime);
        const bool casts = runtime.renderer().shadows_available();
        if (std::exchange(device_casts_shadows_, casts) != casts)
            show_riders();
        const auto prepared = std::chrono::steady_clock::now() - begun_at_;
        runtime.begin(scene_.light.horizon);
        const auto drawn_from = std::chrono::steady_clock::now();
        runtime.draw(scene_, camera_.eye(runtime.camera.viewport));
        if (watched_.frame_times) {
            const auto viewport = runtime.camera.viewport;
            kinetra::draw_frame_times(runtime, runtime.pacer().frame_times(),
                                      watch_frame_times_origin(viewport));
        }
        screen_frame(guide_.shown_input(), runtime.camera, 0, &runtime);
        const auto drawn = std::chrono::steady_clock::now() - drawn_from;
        worked(std::chrono::duration<double>(prepared + drawn).count());
        runtime.end();
    }

    kinetra::SessionRequest request() const override { return settings_.request(); }
    std::string title() override { return "Skatepark: watch"; }
    std::string status() override {
        if (!chosen_)
            return "No riders";
        const auto &rider = riders().rider(*chosen_);
        return "Rider " + std::to_string(shown_.number(*chosen_)) + " | " + speed_text(told_speed(rider)) +
               " | " + (paused() ? "Paused" : doing(rider));
    }
    bool left() const override { return left_; }
    std::size_t asked_riders() const override { return start_.riders; }
    bool rides_by_frame_time() const override { return start_.by_frame_time; }
    void worked(double seconds) override { work_ = seconds; }
    const Riders &riders() const override { return crowd_->riders(); }
    std::vector<SeenRider> seen() const override {
        return crowd_->seen(static_cast<float>(clock_.interpolation()));
    }
    const ShownRiders &shown() const override { return shown_; }
    std::optional<std::size_t> chosen() const override { return chosen_; }
    bool paused() const override { return time_.paused(); }
    WatchView view() const override { return camera_.shows(); }
    const kinetra::EyeView &eye() const override { return camera_.view(); }
    const kinetra::LitScene &scene() const override { return scene_; }
    std::vector<ui::StatusRow> strip() const override {
        return watch_rows(guide_.theme(),
                          {.riders = &riders(),
                           .chosen = chosen_,
                           .number = chosen_ ? shown_.number(*chosen_) : 0,
                           .shown = shown_.count(),
                           .room = most_riders() < look::rider_choices.front() ? std::optional{most_riders()}
                                                                               : std::nullopt,
                           .view = camera_.shows(),
                           .paused = paused(),
                           .explains = !knows_.at(static_cast<std::size_t>(camera_.shows())),
                           .notice = detail_notice(watched_.appearance.detail),
                           .device = device()});
    }
    std::span<const kinetra_lab::SoundCues::Cue> sounds() const override { return sound_.pending(); }
    bool explaining() const override { return guide_.explaining(); }
    bool occupied() const override { return settings_.visible() || guide_.explaining(); }
    const ui::ExplainRegistry &explained() const override { return guide_.explained(); }
    const ui::CardCatalog &cards() const override { return guide_.cards(); }
    kinetra::Device device() const override {
        return guide_.device() == kinetra::Device::none ? start_.device : guide_.device();
    }

  private:
    std::size_t most_riders() const { return room_for(load_, look::rider_choices.front()).riders; }

    static bool pushes(const WatchControls &controls) {
        auto rest = controls;
        rest.ride = rest.next = rest.camera = false;
        return !rest.idle();
    }

    WatchControls read(const kinetra::Input &input, kinetra::Vec2 viewport) {
        const bool grabbed = actions_.drag_from.has_value();
        actions_ = touch_.read(input, watch_bindings(), actions_, viewport);
        if (actions_.drag_from && !grabbed && on_screen(*actions_.drag_from, input, viewport))
            actions_.drag_from.reset();
        return hands_.read(actions_, input);
    }

    bool on_screen(kinetra::Vec2 at, const kinetra::Input &input, kinetra::Vec2 viewport) const {
        const auto rects = button_rects(watch_screen_buttons(paused()), viewport);
        return strip_.contains(at) ||
               kinetra::SettingsOverlay::toolbar_at(at, device(), input.density, gif_.button(),
                                                    kinetra::DebugButton::hidden) ||
               ui::touch_hit(rects, at, ui::touch_minimum(device(), input.density));
    }

    void pick(const kinetra::Input &input, kinetra::Vec2 viewport) {
        const auto tap = kinetra::read_gestures(input).tap;
        if (!tap && !actions_.point.started)
            return;
        const auto at = actions_.point.started ? actions_.point.position : *tap;
        if (on_screen(at, input, viewport))
            return;
        const float reach = device() == kinetra::Device::touch
                                ? look::finger_reach * ui::clamp_density(input.density)
                                : look::click_reach;
        if (const auto rider = rider_under(camera_.eye(viewport), seen(), at, reach))
            choose(*rider);
    }

    std::optional<std::size_t> rider_under(const kinetra::EyeCamera &eye, std::span<const SeenRider> riders,
                                           kinetra::Vec2 at, float reach) const {
        const auto here = shown_.all();
        std::vector<SeenRider> there;
        for (const auto rider : here)
            there.push_back(riders[rider]);
        const auto found = rider_at(eye, watched_.place.scene, there, at, reach);
        return found ? std::optional{here[*found]} : std::nullopt;
    }

    bool count_riders(double elapsed, bool measures) {
        const auto before = by_time_->riders();
        by_time_->frame(
            {.interval = elapsed,
             .work = std::exchange(work_, std::nullopt),
             .counts = measures && !paused() && watched_.model.shaded() && shown_.settled(before)});
        const auto now = by_time_->riders();
        if (now != before && log())
            log()->info("skatepark.watch", "riders", {{"before", before}, {"now", now}});
        return shown_.settled(now) && now <= start_.riders;
    }

    void come_and_go(double elapsed, kinetra::Vec2 viewport) {
        const auto wanted = by_time_->riders();
        std::vector<bool> watched(crowd_->count(), true);
        if (shown_.count() != wanted) {
            const auto eye = camera_.eye(viewport);
            const auto riders = seen();
            for (std::size_t rider = 0; rider < riders.size(); ++rider)
                watched[rider] =
                    in_view(eye, riders[rider]) ||
                    shadow_in_view(eye, watched_.place.scene, riders[rider], scene_.light.toward_sun);
        }
        shown_.advance(wanted, chosen_, watched, elapsed);
    }

    void choose_first() { chosen_ = crowd_->count() > 0 ? std::optional<std::size_t>{0} : std::nullopt; }

    void choose(std::size_t rider) {
        if (chosen_ == rider)
            return;
        chosen_ = rider;
        camera_.film_another(seen().at(rider).filmed(), accessibility_->calm);
    }

    void change_crowd() {
        const bool picked = by_time_ && !start_.by_frame_time;
        if (room_.riders == wanted_ && !picked)
            return;
        by_time_.reset();
        room_ = room_for(load_, wanted_);
        show_park();
        crowd_.emplace(watched_.park, room_.riders, start_.seed);
        shown_ = ShownRiders(crowd_->count(), crowd_->count());
        choose_first();
        if (chosen_)
            camera_.film_another(seen().front().filmed(), true);
    }

    void next_view() {
        const auto next =
            (static_cast<std::size_t>(camera_.shows()) + 1) % static_cast<std::size_t>(WatchView::count);
        camera_.show(static_cast<WatchView>(next));
    }

    void run(double elapsed) {
        const auto limit = runs_every_due_tick() ? std::numeric_limits<std::uint64_t>::max() : most_ticks;
        const auto ticks = clock_.advance(elapsed, limit, time_.mode());
        for (std::uint64_t tick = 0; tick < ticks; ++tick)
            crowd_->step();
    }

    void film(const WatchControls &controls, double elapsed, kinetra::Vec2 viewport) {
        const auto filmed = chosen_ ? std::optional{seen().at(*chosen_).filmed()} : std::nullopt;
        camera_.advance(filmed, controls, elapsed, accessibility_->calm, viewport);
    }

    void show_park() {
        shown_hour_ = watched_.appearance.hour;
        scene_.fixed = watched_.model.pieces();
        if (!room_.surroundings)
            return;
        const auto around = watched_.surroundings.pieces(shown_hour_);
        scene_.fixed.insert(scene_.fixed.end(), around.begin(), around.end());
    }

    void shade() {
        const auto begun = std::chrono::steady_clock::now();
        while (!watched_.model.shaded()) {
            if (watched_.model.shade(watched_.place.scene, look::shaded_at_once))
                show_park();
            if (!runs_every_due_tick() &&
                std::chrono::steady_clock::now() - begun >= look::shading_each_frame)
                return;
        }
    }

    void look_up(std::span<const SeenRider> riders) {
        const auto sky_over = [this](const SeenRider &rider) {
            return kinetra::sky_seen(watched_.place.scene, rider.board.middle(), {0, 0, 1}, sky_,
                                     look::sky_reach);
        };
        if (skies_.size() != riders.size()) {
            skies_.clear();
            std::ranges::transform(riders, std::back_inserter(skies_), sky_over);
        } else if (!riders.empty()) {
            looks_up_ = (looks_up_ + 1) % riders.size();
            skies_[looks_up_] = sky_over(riders[looks_up_]);
        }
    }

    void show_riders() {
        scene_.moving.clear();
        const auto riders = seen();
        look_up(riders);
        for (std::size_t rider = 0; rider < riders.size(); ++rider) {
            const float share = shown_.share(rider);
            if (share <= 0)
                continue;
            const auto &[board, body, travel] = riders[rider];
            const auto first = scene_.moving.size();
            const float sky = skies_.at(rider);
            board_.show(board, sky, scene_.moving);
            if (!rider_fills_the_view(eye().place, body))
                rider_model_.show(body, sky, scene_.moving,
                                  look::rider_shirts.at(rider % look::rider_shirts.size()));
            if (watched_.appearance.shadows == ShadowDetail::off || !device_casts_shadows_)
                board_.show_shadow(watched_.place.scene, board, scene_.moving);
            for (auto &piece : std::span(scene_.moving).subspan(first))
                piece.surface.color.a *= share;
        }
    }

    std::vector<std::size_t> riders_offered() const {
        std::vector<std::size_t> choices;
        for (const auto riders : look::rider_choices)
            if (riders <= most_riders())
                choices.push_back(riders);
        return choices;
    }

    kinetra::ChoiceRow riders_row(const std::vector<std::size_t> &choices) {
        std::vector<std::string> options;
        for (const auto riders : choices)
            options.push_back(std::to_string(riders));
        return {.label = "RIDERS",
                .options = options,
                .chosen =
                    [this, choices] {
                        const auto now = by_time_ ? by_time_->choice() : wanted_;
                        return static_cast<std::size_t>(std::ranges::find(choices, now) - choices.begin());
                    },
                .choose =
                    [this, choices](std::size_t choice) {
                        start_.riders = wanted_ = choices.at(choice);
                        start_.by_frame_time = false;
                    }};
    }

    kinetra::SettingsOverlay settings_panel() {
        std::vector<kinetra::SettingsRow> rows;
        if (const auto choices = riders_offered(); choices.size() > 1)
            rows.emplace_back(riders_row(choices));
        rows.insert(rows.end(),
                    {kinetra::calm_mode_row(*accessibility_), kinetra::sound_row(sound_.settings()),
                     kinetra::volume_row(sound_.settings()),
                     kinetra::ToggleRow{"FRAME TIMES", &watched_.frame_times}});
        const auto looks = appearance_rows(watched_.appearance);
        rows.insert(rows.end(), looks.begin(), looks.end());
        const auto &data = my_data_.rows();
        rows.insert(rows.end(), data.begin(), data.end());
        rows.emplace_back(kinetra::HelpSection{
            "WATCH CONTROLS",
            {"DRAG OR ARROWS  TURN", "WHEEL OR Q E  ZOOM", "CLICK  PICK A RIDER", "SPACE  NEXT RIDER",
             "C  NEXT CAMERA", "W A S D  FLY", "P  PAUSE", "PAD STICK  TURN OR FLY",
             "PAD A  NEXT RIDER, B  CAMERA", "PAD B + STICK  ZOOM OR LOOK", "PAD B + A  PAUSE", "V  RIDE",
             "PAD  UP WITH A AND B  RIDE", "CTRL  SETTINGS"}});
        return gif_.on(kinetra::SettingsOverlay(kinetra_lab::with_cards(std::move(rows), "skatepark")));
    }

    std::optional<WatchAction> screen_frame(const kinetra::Input &input, const kinetra::Camera2D &camera,
                                            double elapsed, kinetra::Runtime *runtime) {
        std::optional<WatchAction> pressed;
        ScreenWords words;
        guide_.frame(input, camera, elapsed, runtime, settings_.visible(), [&](ui::Frame &frame) {
            const auto eye = camera_.eye(camera.viewport);
            const auto riders = seen();
            if (guide_.explaining())
                explain_world(frame, eye, riders);
            if (chosen_)
                mark_frame(frame, eye, riders.at(*chosen_), shown_.number(*chosen_), words);
            strip_ = strip_frame(frame, camera.viewport, touch_.free_span(camera.viewport), strip(),
                                 "skatepark.watch.strip", words);
            if (runtime && touch_.shown())
                draw_controls(frame, touch_.states(), camera.viewport, words);
            touch_.explain(frame, std::array<std::string_view, 1>{"skatepark.watch.stick"});
            if (!settings_.visible())
                pressed = watch_buttons_frame(frame, settings_, camera.viewport, paused(), words);
            if (runtime)
                draw_settings(frame, settings_, settings_pointer_, words);
            if (runtime && guide_.explaining())
                words.draw(*runtime, frame.theme());
            settings_.explain(frame, camera.viewport,
                              {.panel = "skatepark.settings.panel",
                               .settings_button = "skatepark.settings.settings_button",
                               .gif_button = "skatepark.settings.gif_button",
                               .leave = "skatepark.settings.launcher",
                               .resume = "skatepark.settings.resume",
                               .exit = "skatepark.settings.exit"});
        });
        if (runtime)
            words.draw(*runtime, guide_.theme());
        return pressed;
    }

    void explain_world(ui::Frame &frame, const kinetra::EyeCamera &eye,
                       std::span<const SeenRider> riders) const {
        explain_park(frame, eye, watched_.park, watched_.place);
        const auto at = kinetra::ui_actions(frame.input()).point.position;
        if (const auto rider = rider_under(eye, riders, at, look::click_reach))
            if (const auto box = rider_on_screen(eye, riders[*rider].body))
                frame.explain(*box, "skatepark.watch.rider");
    }

    WatchedPark watched_;
    WatchStart start_;
    SkateboardModel board_;
    RiderModel rider_model_;
    FrameLoad load_;
    FrameRoom room_;
    std::size_t wanted_;
    std::optional<Crowd> crowd_;
    std::optional<RidersByTime> by_time_;
    ShownRiders shown_;
    std::optional<double> work_;
    std::chrono::steady_clock::time_point begun_at_{};
    DetailLevel detail_{watched_.appearance.detail.level()};
    std::optional<std::size_t> chosen_;
    WatchCamera camera_;
    kinetra::LitScene scene_;
    look::Hour shown_hour_{};
    std::vector<kinetra::Vec3> sky_{kinetra::sky_directions(look::sky_directions)};
    std::vector<float> skies_;
    std::size_t looks_up_{};
    bool device_casts_shadows_{true};
    WatchTouch touch_{watch_touch_controls(WatchView::drone)};
    WatchView touch_view_{WatchView::drone};
    WatchActions actions_{};
    BegunHere begun_;
    WatchHands hands_;
    kinetra::TimeControl time_;
    kinetra::RunClock clock_{feel::ticks_per_second};
    std::array<bool, static_cast<std::size_t>(WatchView::count)> knows_{};
    ui::Rect strip_{};
    bool left_{};
    std::shared_ptr<kinetra::Accessibility> accessibility_;
    kinetra_lab::DataRows my_data_;
    kinetra_lab::SoundCues sound_;
    std::shared_ptr<kinetra_lab::GifPress> gif_press_;
    kinetra_lab::GifToolbar gif_;
    bool gif_beside_{};
    kinetra::SettingsOverlay settings_{settings_panel()};
    kinetra::Vec2 settings_pointer_{-1, -1};
    kinetra_lab::Guide guide_;
};

}

std::unique_ptr<WatchSession> create_watch(const WatchedPark &watched,
                                           const std::shared_ptr<kinetra_lab::GuideMemory> &guide,
                                           const WatchStart &start) {
    return std::make_unique<ParkWatch>(watched, guide, start);
}

}
