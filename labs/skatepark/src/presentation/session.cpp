#include "skatepark/presentation/session.h"

#include "../cards.h"
#include "kinetra_lab/gif_button.h"
#include "kinetra_lab/settings.h"
#include "kinetra_lab/sound.h"
#include "skatepark/controls.h"
#include "skatepark/look.h"
#include "skatepark/pieces.h"
#include "skatepark/presentation/appearance.h"
#include "skatepark/presentation/board_turn.h"
#include "skatepark/presentation/murals.h"
#include "skatepark/presentation/park_model.h"
#include "skatepark/presentation/ride_camera.h"
#include "skatepark/presentation/ride_screen.h"
#include "skatepark/presentation/ride_sound.h"
#include "skatepark/presentation/rider_model.h"
#include "skatepark/presentation/screen_parts.h"
#include "skatepark/presentation/skateboard.h"
#include "skatepark/presentation/surroundings_model.h"
#include "skatepark/presentation/theme.h"
#include "skatepark/presentation/top_view.h"
#include "skatepark/presentation/trick_line.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/frame_time_graph.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/simulation/clock.h>
#include <kinetra/view/sky_light.h>
#include <kinetra/view/time_control.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>
#include <string>
#include <utility>

namespace skatepark {
namespace {

namespace ui = kinetra::ui;

constexpr float margin = 2, closest_zoom = 120;
constexpr float rolling = 1;
constexpr kinetra::Vec2 away{-1, -1};
constexpr std::uint64_t most_ticks = 12;
constexpr std::uint32_t others_seed = 1;

float whole_park_zoom(const kinetra::Aabb &extent, kinetra::Vec2 viewport) {
    const auto room = extent.half_extents() + kinetra::Vec2{margin, margin};
    return std::min(viewport.x / room.x, viewport.y / room.y) / 2;
}

kinetra::Input nothing_pressed(const kinetra::Input &input) {
    auto quiet = kinetra_lab::without_presses(kinetra::without_keys(input));
    quiet.fingers.clear();
    quiet.wheel = 0;
    return quiet;
}

std::vector<kinetra::SettingsRow> settings_rows(kinetra::Accessibility &accessibility,
                                                kinetra::SoundSettings &sound, bool &frame_times,
                                                Appearance &appearance,
                                                const std::vector<kinetra::ActionRow> &data) {
    std::vector<kinetra::SettingsRow> rows{kinetra::calm_mode_row(accessibility), kinetra::sound_row(sound),
                                           kinetra::volume_row(sound),
                                           kinetra::ToggleRow{"FRAME TIMES", &frame_times}};
    const auto looks = appearance_rows(appearance);
    rows.insert(rows.end(), looks.begin(), looks.end());
    rows.insert(rows.end(), data.begin(), data.end());
    rows.emplace_back(kinetra::HelpSection{
        "CONTROLS",
        {"W OR UP  PUSH", "S OR DOWN  BRAKE", "A D OR LEFT RIGHT  LEAN", "SPACE  HOLD, THEN POP", "F  TRICK",
         "C  NEXT CAMERA", "R  BACK TO THE START", "P  PAUSE", "WHEEL  ZOOM THE MAP", "V  WATCH", "B  BUILD",
         "PAD  STICK, A POP, B TRICK", "PAD  UP WITH A AND B  WATCH", "PAD  DOWN WITH A AND B  BUILD",
         "CTRL  SETTINGS"}});
    rows.emplace_back(kinetra::HelpSection{
        "BUILDING",
        {"CLICK OR SPACE  PLACE", "W A S D OR ARROWS  MOVE", "R  TURN", "G  REMOVE", "U  UNDO",
         "P  YOUR PARKS", "Q E  CHANGE THE PART", "C  TURN THE VIEW", "V OR WHEEL  ZOOM",
         "RIGHT DRAG  SLIDE THE VIEW", "B  RIDE", "PAD  A PLACE, B THE BUTTONS"}});
    return kinetra_lab::with_cards(std::move(rows), "skatepark");
}

class ParkSession final : public RideSession {
  public:
    ParkSession(Park park, const Spot &start, const std::shared_ptr<kinetra_lab::GuideMemory> &guide,
                std::size_t others)
        : park_(std::move(park)), extent_(park_extent(park_)), place_(park_scene(park_)),
          rider_(place_.scene, start), company_(others), model_(park_), surroundings_(surroundings(park_)),
          build_(start), parks_(kinetra_lab::store_of(guide), guide ? guide->files : nullptr, park_, start,
                                !guide || kinetra_lab::silent_of(guide)),
          motion_(rider_.state().board), figure_(place_.scene, rider_.state()),
          figure_motion_(figure_.pose()), memory_(guide),
          accessibility_(kinetra_lab::accessibility_of(guide)), my_data_(guide),
          sound_(kinetra_lab::sound_of(guide), kinetra_lab::silent_of(guide)),
          ride_sound_(park_, place_, kinetra_lab::silent_of(guide)), gif_(kinetra_lab::gif_press_of(guide)),
          guide_(ui::CardCatalog{skatepark_cards()}, guide, "skatepark.hud.help") {
        scene_.murals = mural_image();
        show_park();
        film(0, {1, 1});
    }
    ParkSession(const ParkSession &) = delete;
    ParkSession &operator=(const ParkSession &) = delete;
    ~ParkSession() override { parks_.close({park_, build_.start()}); }

    void advance(double elapsed, const kinetra::Input &pointer, kinetra::Camera2D &camera) override {
        if (watch_) {
            watch_->attach_log(log());
            if (runs_every_due_tick())
                watch_->run_every_due_tick();
            watch_->advance(elapsed, pointer, camera);
            parks_.follow({park_, build_.start()}, elapsed);
            const auto wanted = watch_->request();
            const bool loses_changes = wanted != kinetra::SessionRequest::none && parks_.unsaved(park_);
            parks_.hear(pointer);
            if (watch_->left() || loses_changes || (parks_.brought() && !watch_->occupied()))
                ride_again(camera.viewport);
            if (loses_changes) {
                leaving_ = wanted;
                parks_.ask_to_leave(park_, pointer, actions_.device);
            }
            return;
        }
        log_time(rider_.state().ticks);
        const kinetra::Input panels = guide_.world_input(pointer, settings_.visible());
        if (my_data_.renewed(settings_, panels))
            settings_ = settings_panel();
        const bool modal = settings_.update(panels, camera);
        settings_pointer_ = kinetra::ui_actions(panels).point.position;
        gif_.follow(settings_);
        gif_beside_ = !modal && another_finger_taps_gif(settings_, panels);
        if (gif_beside_)
            kinetra_lab::gif_press_of(memory_)->ask();
        const kinetra::Input input = gif_.left_for_game(settings_, panels);
        parks_.follow({park_, build_.start()}, elapsed);
        if (const auto asked = settings_.request();
            asked != kinetra::SessionRequest::none && parks_.unsaved(park_)) {
            leaving_ = asked;
            settings_ = settings_panel();
            settings_pointer_ = away;
            parks_.ask_to_leave(park_, input, guide_.device());
        }
        const bool live = !modal && !guide_.explaining();
        appearance_.detail.frame(elapsed, {.counts = live && shows_lit_scene() && !runs_every_due_tick(),
                                           .shading = !model_.shaded(),
                                           .reads = live && !build_.open() && !parks_.visible()});
        actions_ =
            controls_.read(live ? input : nothing_pressed(input), bindings(), actions_, camera.viewport);
        const auto pressed = screen_frame(pointer, camera, elapsed, nullptr);
        guide_.remember_shown(pointer);
        const bool heard =
            gif_beside_ || (live && (pressed || parks_pressed_ || (build_.open() && bar_pressed_))) ||
            (kinetra_lab::pointer_pressed(pointer) && (modal || !kinetra_lab::pointer_pressed(input)));
        parks_.hear(pointer);
        if (live && parks_.brought() && !parks_.visible()) {
            begun_ = true;
            if (!parks_.offer(park_, input, guide_.device()))
                parks_.show(park_, input, guide_.device());
        }
        if (parks_.visible()) {
            if (live)
                choose_park(input, camera.viewport);
            build_.hold(input);
            ride_sound_.framed(false);
            light();
            sound_.click_if(heard);
            return;
        }
        if (build_.open()) {
            if (live)
                build_on(input, bar_pressed_, elapsed, camera.viewport);
            else
                build_.hold(nothing_pressed(input));
            ride_sound_.framed(false);
            light();
            sound_.click_if(heard);
            return;
        }
        const auto asked = [&](RideAction action) {
            return live && (actions_[action].started || pressed == action);
        };
        const auto &ridden = rider_.state();
        const bool hops = ridden.stance == Stance::crouching && ridden.air_seconds < feel::trick_air_seconds;
        const bool in_a_trick = input.down(kinetra::Key::pad_b) && ridden.air_seconds > 0 && !hops &&
                                ridden.stance != Stance::fallen;
        const bool begins = !std::exchange(begun_, true);
        if ((begins || (asked(RideAction::build) && !in_a_trick)) &&
            parks_.offer(park_, input, guide_.device())) {
            ride_sound_.framed(false);
            light();
            sound_.click_if(heard);
            return;
        }
        if (asked(RideAction::build) && !in_a_trick &&
            build_.enter({park_, place_, model_}, rider_.state(), camera_.view(), guide_.device(),
                         accessibility_->calm)) {
            show_park();
            stand_up();
            room_ = room_around(park_, place_, rider_.state());
            built_ = false;
            ride_sound_.framed(false);
            light();
            sound_.click_if(heard);
            return;
        }
        if (asked(RideAction::watch) && !in_a_trick) {
            sound_.click_if(heard);
            open_watch();
            watch_->advance(0, nothing_pressed(input), camera);
            return;
        }
        if (asked(RideAction::pause))
            time_.toggle_pause();
        if (asked(RideAction::camera))
            view_ = view_ == RideView::behind ? RideView::map : RideView::behind;
        if (live && !guide_.explaining())
            ride(elapsed, asked(RideAction::restart));
        ride_sound_.framed(live && !guide_.explaining() && !paused());
        started_ = started_ || rider_.speed() > rolling;
        film(live ? elapsed : 0, camera.viewport);
        look_from_above(camera);
        light();
        sound_.click_if(heard);
    }

    void render(kinetra::Runtime &runtime) override {
        if (watch_) {
            sound_.flush(runtime);
            ride_sound_.flush(runtime.audio());
            watch_->render(runtime);
            return;
        }
        kinetra_lab::apply_accessibility(runtime, *accessibility_, theme());
        sound_.flush(runtime);
        ride_sound_.flush(runtime.audio());
        parks_.render(runtime);
        if (build_.open() || view_ == RideView::behind) {
            runtime.begin(scene_.light.horizon);
            show_board_and_rider(runtime.renderer().shadows_available());
            if (build_.open())
                build_.show(place_, scene_.moving);
            runtime.draw(scene_, eye_of(runtime.camera.viewport));
        } else {
            runtime.begin(park_surroundings);
            const float pixel = runtime.camera.world_length(1);
            draw_from_above(runtime.renderer(), park_, pixel);
            draw_around(runtime.renderer(), surroundings_.around(), pixel);
            for (std::size_t i = 0; i < others_->count(); ++i)
                draw_rider(runtime.renderer(), others_->rider(i), seen_at(others_->rider(i)),
                           above_ground(others_->rider(i)), pixel, others_color);
            const auto at = seen().pose.position;
            draw_rider(runtime.renderer(), rider_, {at.x, at.y}, above_ground(rider_), pixel);
        }
        if (frame_times_) {
            const auto viewport = runtime.camera.viewport;
            kinetra::draw_frame_times(runtime, runtime.pacer().frame_times(),
                                      build_.open() ? frame_times_origin({}, viewport)
                                                    : ride_frame_times_origin(viewport));
        }
        screen_frame(guide_.shown_input(), runtime.camera, 0, &runtime);
        runtime.end();
    }

    kinetra::SessionRequest request() const override {
        if (left_)
            return leaving_;
        return watch_ ? watch_->request() : settings_.request();
    }
    std::string title() override { return watch_ ? watch_->title() : "Skatepark"; }
    std::string status() override {
        if (watch_)
            return watch_->status();
        if (build_.open())
            return "Building | " + std::to_string(park_.size()) + " parts";
        const auto rows = strip();
        return rows.front().front().value + " | " + (paused() ? "Paused" : doing(rider_));
    }
    const Rider &rider() const override { return rider_; }
    const Riders &others() const override { return *others_; }
    bool paused() const override { return time_.paused(); }
    RideView view() const override { return view_; }
    const kinetra::EyeView &eye() const override { return camera_.view(); }
    const kinetra::LitScene &scene() const override { return scene_; }
    const BuildMode &build() const override { return build_; }
    const ParksScreen &parks() const override { return parks_; }
    const Park &park() const override { return park_; }
    const ParkScene &place() const override { return place_; }
    const ParkModel &model() const override { return model_; }
    const RideSound &ride_sound() const override { return ride_sound_; }

    std::vector<ui::StatusRow> strip() const override {
        return status_rows(guide_.theme(), {.speed = told_speed(rider_),
                                            .doing = doing(rider_),
                                            .trick = trick_line_.text(),
                                            .trick_is_new = trick_line_.is_new(),
                                            .paused = paused(),
                                            .started = started_,
                                            .notice = detail_notice(appearance_.detail),
                                            .device = guide_.device()});
    }
    void open_watch() override {
        if (build_.open() || parks_.visible())
            return;
        stand_up();
        ride_sound_.framed(false);
        watch_ = create_watch(
            {park_, place_, model_, surroundings_, appearance_, frame_times_, scene_.murals}, memory_,
            {.riders = watched_riders_, .device = guide_.device(), .by_frame_time = watched_by_frame_time_});
    }
    void watch_by_frame_time() override { watched_by_frame_time_ = true; }
    const WatchSession *watch() const override { return watch_.get(); }

    std::span<const kinetra_lab::SoundCues::Cue> sounds() const override {
        return watch_ ? watch_->sounds() : sound_.pending();
    }
    bool explaining() const override { return watch_ ? watch_->explaining() : guide_.explaining(); }
    const ui::ExplainRegistry &explained() const override {
        return watch_ ? watch_->explained() : guide_.explained();
    }
    const ui::CardCatalog &cards() const override { return watch_ ? watch_->cards() : guide_.cards(); }
    kinetra::Device device() const override { return watch_ ? watch_->device() : guide_.device(); }

  private:
    bool shows_lit_scene() const { return !parks_.visible() && (build_.open() || view_ == RideView::behind); }

    void ride_again(kinetra::Vec2 viewport) {
        actions_ = {};
        actions_.device = watch_->device();
        watched_riders_ = watch_->asked_riders();
        watched_by_frame_time_ = watch_->rides_by_frame_time();
        sound_.click_if(!watch_->sounds().empty());
        watch_.reset();
        waiting_ = {};
        let_go_ = true;
        show_park();
        film(0, viewport);
    }

    kinetra::EyeCamera eye_of(kinetra::Vec2 viewport) const {
        return build_.open() ? build_.eye(viewport) : camera_.eye(viewport);
    }

    void stand_up() {
        auto ride = rider_.state();
        if (ride.stance != Stance::crouching)
            return;
        ride.stance = Stance::riding;
        ride.stance_seconds = 0;
        rider_.state(ride);
    }

    void build_on(const kinetra::Input &input, const BarPress &pressed, double elapsed,
                  kinetra::Vec2 viewport) {
        const auto done = build_.advance(input, pressed, elapsed, viewport, {park_, place_, model_});
        if (done.changed) {
            show_park();
            extent_ = park_extent(park_);
            built_ = true;
        }
        if (done.parks)
            parks_.show(park_, input, guide_.device());
        if (!done.ride)
            return;
        if (built_) {
            const auto stood = rider_.state().board.position;
            rider_ = ride_on(park_, place_, rider_, build_.start(), room_);
            if (rider_.state().board.position != stood) {
                figure_ = RiderFigure(place_.scene, rider_.state());
                turn_.put();
            }
            others_.emplace(park_, company_, others_seed);
            ride_sound_.hear(park_, place_);
            surroundings_ = SurroundingsModel(surroundings(park_));
        }
        show_park();
        if (paused())
            time_.toggle_pause();
        motion_.put(rider_.state().board);
        figure_motion_.put(figure_.pose());
        waiting_ = {};
        restarted_ = let_go_ = true;
        film(0, viewport);
    }

    void choose_park(const kinetra::Input &input, kinetra::Vec2 viewport) {
        auto done = parks_.advance(input, {park_, build_.start()});
        let_go_ = true;
        left_ = done.leave;
        if (done.opened)
            open(std::move(*done.opened), viewport);
    }

    void open(OpenedPark opened, kinetra::Vec2 viewport) {
        park_ = std::move(opened.park);
        place_ = park_scene(park_);
        model_ = std::move(opened.model);
        extent_ = park_extent(park_);
        const auto ticks = rider_.state().ticks;
        rider_ = Rider(place_.scene, opened.start);
        auto ride = rider_.state();
        ride.ticks = ticks;
        rider_.state(ride);
        figure_ = RiderFigure(place_.scene, rider_.state());
        motion_.put(rider_.state().board);
        figure_motion_.put(figure_.pose());
        turn_.put();
        trick_line_ = {};
        waiting_ = {};
        restarted_ = true;
        film(0, viewport);
        build_ = BuildMode(opened.start);
        build_.enter({park_, place_, model_}, rider_.state(), camera_.view(), guide_.device(),
                     accessibility_->calm);
        room_ = room_around(park_, place_, rider_.state());
        built_ = true;
        show_park();
    }

    void show_park() {
        shown_hour_ = appearance_.hour;
        scene_.fixed = model_.pieces();
        if (build_.open())
            return;
        const auto around = surroundings_.pieces(shown_hour_);
        scene_.fixed.insert(scene_.fixed.end(), around.begin(), around.end());
    }

    void light() {
        appearance_.suit(guide_.device());
        dress(scene_, appearance_);
        shade();
        if (shown_hour_ != appearance_.hour)
            show_park();
    }

    void shade() {
        const auto begun = std::chrono::steady_clock::now();
        while (!model_.shaded()) {
            if (model_.shade(place_.scene, look::shaded_at_once))
                show_park();
            if (!runs_every_due_tick() &&
                std::chrono::steady_clock::now() - begun >= look::shading_each_frame)
                return;
        }
    }

    kinetra::SettingsOverlay settings_panel() {
        return gif_.on(kinetra::SettingsOverlay(
            settings_rows(*accessibility_, sound_.settings(), frame_times_, appearance_, my_data_.rows())));
    }

    std::optional<RideAction> screen_frame(const kinetra::Input &input, const kinetra::Camera2D &camera,
                                           double elapsed, kinetra::Runtime *runtime) {
        std::optional<RideAction> pressed;
        if (!runtime)
            parks_pressed_ = false;
        ScreenWords words;
        guide_.frame(input, camera, elapsed, runtime, settings_.visible(), [&](ui::Frame &frame) {
            if (parks_.visible()) {
                if (const bool on = parks_.frame(frame, camera.viewport); !runtime)
                    parks_pressed_ = on;
                settings_frame(frame, camera.viewport, words);
                return;
            }
            if (guide_.explaining() && (build_.open() || view_ == RideView::behind))
                explain_park(frame, eye_of(camera.viewport), park_, place_);
            if (build_.open()) {
                bar_pressed_ = build_.frame(frame, camera.viewport, words);
                settings_frame(frame, camera.viewport, words);
                return;
            }
            if (guide_.explaining() && view_ == RideView::behind) {
                const auto rider = seen_rider();
                const auto box = rider_on_screen(camera_.eye(camera.viewport), rider);
                if (box && !rider_fills_the_view(camera_.view().place, rider))
                    frame.explain(*box, "skatepark.ride.rider");
            }
            strip_frame(frame, camera.viewport, controls_, strip(), words);
            if (runtime && controls_.shown())
                draw_controls(frame, controls_.states(), camera.viewport, words);
            constexpr std::array<std::string_view, 3> control_cards{
                "skatepark.hud.stick", "skatepark.hud.pop", "skatepark.hud.trick"};
            controls_.explain(frame, control_cards);
            if (!settings_.visible())
                pressed = buttons_frame(frame, settings_, camera.viewport, paused(), words);
            settings_frame(frame, camera.viewport, words);
        });
        if (runtime)
            words.draw(*runtime, guide_.theme());
        return pressed;
    }

    void settings_frame(ui::Frame &frame, kinetra::Vec2 viewport, ScreenWords &words) {
        if (frame.runtime())
            draw_settings(frame, settings_, settings_pointer_, words);
        if (frame.runtime() && guide_.explaining())
            words.draw(*frame.runtime(), frame.theme());
        settings_.explain(frame, viewport,
                          {.panel = "skatepark.settings.panel",
                           .settings_button = "skatepark.settings.settings_button",
                           .gif_button = "skatepark.settings.gif_button",
                           .leave = "skatepark.settings.launcher",
                           .resume = "skatepark.settings.resume",
                           .exit = "skatepark.settings.exit"});
    }

    void ride(double elapsed, bool restart) {
        auto controls = ride_controls(actions_);
        let_go_ = let_go_ && controls.pop;
        controls.pop = !let_go_ && (controls.pop || waiting_.pop);
        controls.trick = controls.trick || waiting_.trick;
        controls.restart = restart || waiting_.restart;
        const auto limit = runs_every_due_tick() ? std::numeric_limits<std::uint64_t>::max() : most_ticks;
        const auto ticks = clock_.advance(elapsed, limit, time_.mode());
        for (std::uint64_t tick = 0; tick < ticks; ++tick) {
            const bool lay = rider_.state().stance == Stance::fallen;
            const auto events = rider_.step(place_.scene, controls);
            ride_sound_.ticked(rider_, events, sound_);
            trick_line_.ticked(rider_, events);
            others_->step();
            if (controls.restart && !lay)
                figure_ = RiderFigure(place_.scene, rider_.state());
            else
                figure_.step(place_.scene, rider_.state(), moves_of(rider_.state()));
            if (controls.restart || (lay && rider_.state().stance == Stance::riding)) {
                motion_.put(rider_.state().board);
                figure_motion_.put(figure_.pose());
                turn_.put();
                restarted_ = true;
            } else {
                motion_.ticked(rider_.state().board, feel::tick_seconds);
                figure_motion_.ticked(figure_.pose());
                turn_.ticked(rider_.state().tricks,
                             [&] { return clearance_under(place_.scene, rider_.state().board.pose()); });
            }
            controls.restart = false;
        }
        waiting_ = ticks > 0 || paused() ? RideControls{.restart = ticks == 0 && controls.restart} : controls;
    }

    SeenBoard seen() const { return motion_.seen(static_cast<float>(clock_.interpolation())); }

    RiderPose seen_rider() const { return figure_motion_.seen(static_cast<float>(clock_.interpolation())); }

    void film(double elapsed, kinetra::Vec2 viewport) {
        const auto board = seen();
        const float travel = rider_.state().travel;
        const Filmed filmed{.point = board.middle(),
                            .velocity = board.velocity,
                            .ahead = kinetra::rotated({travel, 0, 0}, board.pose.rotation)};
        if (std::exchange(restarted_, false))
            camera_.cut(place_.scene, filmed);
        camera_.advance(place_.scene, filmed, elapsed, accessibility_->calm, viewport);
    }

    void show_board_and_rider(bool device_casts_shadows) {
        const auto board = seen();
        const auto sky = kinetra::sky_seen(place_.scene, board.middle(), {0, 0, 1}, sky_, look::sky_reach);
        scene_.moving.clear();
        board_.show(turn_.shown(board, static_cast<float>(clock_.interpolation())), sky, scene_.moving);
        if (const auto rider = seen_rider(); build_.open() || !rider_fills_the_view(eye().place, rider))
            rider_model_.show(rider, sky, scene_.moving);
        if (appearance_.shadows == ShadowDetail::off || !device_casts_shadows)
            board_.show_shadow(place_.scene, board, scene_.moving);
    }

    kinetra::Vec2 seen_at(const Rider &rider) const {
        const auto &board = rider.state().board;
        const auto at = board.pose().position;
        const float behind = (static_cast<float>(clock_.interpolation()) - 1) * feel::tick_seconds;
        return kinetra::Vec2{at.x, at.y} + kinetra::Vec2{board.velocity.x, board.velocity.y} * behind;
    }

    float above_ground(const Rider &rider) const {
        constexpr float most_height = 100;
        const auto at = rider.state().board.pose().position;
        const auto ground = place_.scene.cast({at, {0, 0, -1}}, most_height);
        const float wheel = kinetra::RollingSettings{}.wheel_radius;
        return ground && rider.airborne() ? std::max(ground->distance - wheel, 0.f) : 0;
    }

    kinetra::Vec2 whole_park_view(kinetra::Vec2 rider, const kinetra::Camera2D &camera) const {
        const auto middle = extent_.center();
        const auto kept = [&](float at, float center, float pixels) {
            const float reach = std::max(camera.world_length(pixels / 2 - look::map_margin_pixels), 0.f);
            return center + (at - std::clamp(at, center - reach, center + reach));
        };
        return {kept(rider.x, middle.x, camera.viewport.x), kept(rider.y, middle.y, camera.viewport.y)};
    }

    void look_from_above(kinetra::Camera2D &camera) {
        const float whole = whole_park_zoom(extent_, camera.viewport);
        const float closest = std::max(closest_zoom, whole);
        camera.pixels_per_unit = std::clamp(whole * zoom_, whole, closest);
        if (view_ == RideView::map)
            kinetra::zoom(camera, actions_.zoom, {whole, closest});
        zoom_ = camera.pixels_per_unit / whole;
        const auto at = seen().pose.position;
        camera.position = zoom_ > 1 ? kinetra::Vec2{at.x, at.y} : whole_park_view({at.x, at.y}, camera);
    }

    Park park_;
    kinetra::Aabb extent_;
    ParkScene place_;
    Rider rider_;
    std::size_t company_{};
    std::optional<Riders> others_{std::in_place, park_, company_, others_seed};
    ParkModel model_;
    SurroundingsModel surroundings_;
    Appearance appearance_;
    look::Hour shown_hour_{};
    BuildMode build_;
    ParksScreen parks_;
    BarPress bar_pressed_{};
    Room room_{};
    bool built_{}, let_go_{}, parks_pressed_{}, left_{}, begun_{};
    kinetra::SessionRequest leaving_{};
    SkateboardModel board_;
    BoardMotion motion_;
    BoardTurn turn_;
    RiderFigure figure_;
    RiderMotion figure_motion_;
    RiderModel rider_model_;
    RideCamera camera_;
    kinetra::LitScene scene_;
    std::vector<kinetra::Vec3> sky_{kinetra::sky_directions(look::sky_directions)};
    TouchControls controls_{ride_touch_controls()};
    Actions actions_{};
    RideControls waiting_{};
    kinetra::TimeControl time_;
    kinetra::RunClock clock_{feel::ticks_per_second};
    RideView view_{RideView::behind};
    float zoom_{1};
    bool started_{}, restarted_{}, frame_times_{};
    std::shared_ptr<kinetra_lab::GuideMemory> memory_;
    std::shared_ptr<kinetra::Accessibility> accessibility_;
    kinetra_lab::DataRows my_data_;
    kinetra_lab::SoundCues sound_;
    RideSound ride_sound_;
    TrickLine trick_line_;
    kinetra_lab::GifToolbar gif_;
    bool gif_beside_{};
    kinetra::SettingsOverlay settings_{settings_panel()};
    kinetra::Vec2 settings_pointer_{away};
    kinetra_lab::Guide guide_;
    std::size_t watched_riders_{WatchStart{}.riders};
    bool watched_by_frame_time_{};
    std::unique_ptr<WatchSession> watch_;
};

}

std::unique_ptr<RideSession> create_session(Park park, const Spot &start,
                                            const std::shared_ptr<kinetra_lab::GuideMemory> &guide,
                                            std::size_t others) {
    return std::make_unique<ParkSession>(std::move(park), start, guide, others);
}

}
