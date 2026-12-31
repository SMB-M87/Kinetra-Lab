#pragma once
#include "capture/scenes/scenes.h"
#include "capture/stage.h"

#include "dotio/application.h"
#include "dotio/presentation/feedback.h"
#include "evo/application.h"
#include "evo/presentation/session.h"
#include "i4sim/controller.h"
#include "kinetra_lab/guide.h"
#include "reversi/presentation/effects.h"
#include "reversi/presentation/insight.h"
#include "reversi/presentation/table.h"

#include <kinetra/runtime/launcher.h>
#include <kinetra/simulation/math.h>
#include <kinetra/view/camera.h>
#include <kinetra/view/motion.h>
#include <kinetra/view/scene_camera.h>
#include <kinetra/view/synthetic_input.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>
#include <vector>

namespace kinetra {
class Runtime;
}

namespace capture {
class Guess {
  public:
    struct Staging {
        kinetra::Vec2 middle;
        float squares_high;
    };
    static constexpr std::size_t moves_before = 7;
    static constexpr Staging with_room_for_letters{{4, 4}, 9.2f};
    static constexpr int unfolds_at = 43, player_moves_at = 97, turned_by = 133;
    static constexpr double turning = 0.3, thinking = 0.8;

    explicit Guess(std::size_t moves = moves_before);
    static double speed(int picture);
    void step(double speed = 1);
    void play_on();
    void unfold();
    void leave_the_line();
    void draw(kinetra::Runtime &runtime, const Staging &staging) const;

    const reversi::Table &table() const { return table_; }
    const std::vector<reversi::Move> &expected() const;
    reversi::Move better_move() const;

  private:
    reversi::Table table_;
    reversi::Effects effects_;
    reversi::Insight closed_, open_;
    std::size_t unfolded_{};
};

struct WorldStaging {
    kinetra::SceneView view;
    kinetra::Vec2 middle;
    float world_high;
};

class Chase {
  public:
    struct Aim {
        kinetra::Vec2 from, at;
        double shot_at, arrives;
        std::size_t arrow;
    };
    static constexpr int sooner = 5;
    static constexpr double lead_seconds = 167.3 - static_cast<double>(sooner) / Stage::film_fps;
    static constexpr double watched_shot = 10086;
    static constexpr int pictures = 154, shot_in = 28, slowed_in = 38, arrives_in = 142;
    static constexpr double slowest = 0.16;
    static constexpr kinetra::SceneView pack_view{kinetra::ViewMode::perspective, kinetra::radians(30), 0,
                                                  kinetra::radians(45)};
    static constexpr WorldStaging round_the_player{pack_view, {-5.5f, 2}, 23};
    static constexpr float nearer = 20.5f;

    explicit Chase(double lead = lead_seconds);
    static double speed(int picture);
    static WorldStaging seen_in(int picture);
    void step(double speed = 1);
    void can_be_hit() { application_.invulnerable = false; }
    kinetra::Vec2 draw(kinetra::Runtime &runtime, const WorldStaging &staging);

    dotio::Application &application() { return application_; }
    const std::vector<Aim> &aims() const { return aims_; }
    const std::optional<Aim> &watched() const { return watched_; }
    bool watched_flies() const { return watched_flies_; }
    std::optional<kinetra::Vec2> ring() const { return ring_; }

  private:
    void follow_arrows(const std::vector<bool> &flying);
    void draw_watched(kinetra::Runtime &runtime, const kinetra::SceneCamera &eye);

    dotio::Application application_;
    dotio::Feedback feedback_;
    kinetra::Camera2D camera_;
    std::vector<Aim> aims_;
    std::size_t corner_{};
    std::optional<Aim> watched_{};
    bool watched_flies_{};
    std::optional<kinetra::Vec2> ring_{};
};

i4sim::Blueprint numbered_floor(std::string_view blueprint = i4sim_capture_blueprint);

void draw_floor_with_routes(kinetra::Runtime &runtime, const i4sim::Simulation &simulation,
                            const WorldStaging &staging);

class ClosedMachine {
  public:
    static constexpr std::uint32_t seed = 49;
    static constexpr double lead_seconds = 75;
    static constexpr std::size_t machine = 8;
    static constexpr WorldStaging around_the_machine{
        {kinetra::ViewMode::perspective, kinetra::radians(42), 0, kinetra::radians(45)}, {1130, 1500}, 2020};
    static constexpr float nearer = 1840;
    static constexpr int pictures = 330, plans_shown_in = 148, closes_in = 180, slowed_in = 204;
    static constexpr double slowest = 0.5;

    ClosedMachine();
    static double speed(int picture);
    static WorldStaging seen_in(int picture);
    void step(double speed = 1);
    void show_plans() { plans_shown_ = true; }
    void close();
    kinetra::Vec2 draw(kinetra::Runtime &runtime, const WorldStaging &staging) const;

    const i4sim::Simulation &simulation() const { return controller_.simulation(); }
    std::vector<std::size_t> on_the_way() const;
    std::vector<std::size_t> at_its_door() const;
    const std::vector<std::size_t> &sent_away() const { return sent_away_; }
    const std::vector<std::vector<kinetra::Vec2>> &given_up() const { return given_up_; }

  private:
    i4sim::FactoryController controller_;
    kinetra::Camera2D camera_;
    std::vector<std::size_t> sent_away_, turned_;
    std::vector<std::vector<kinetra::Vec2>> given_up_;
    bool plans_shown_{};
};

class Land {
  public:
    static constexpr std::uint32_t seed = 54;
    static constexpr kinetra::SceneView view = kinetra::perspective_view;

    explicit Land(double lead_seconds, float larger = 1.8f);
    void step(double speed = 1);
    void dive_into(std::uint32_t creature);
    void look(const WorldStaging &staging, float larger);
    void draw(kinetra::Runtime &runtime) { draw(runtime, *seen_); }
    WorldStaging on_the_way_in(const WorldStaging &from, float share, float how_deep,
                               std::optional<kinetra::Vec2> towards = {}) const;
    void draw(kinetra::Runtime &runtime, const WorldStaging &staging);

    evo::Application &application() { return session_->application(); }
    const evo::World &world() const { return session_->application().world(); }
    const evo::Creature &creature() const;
    kinetra::Vec2 shown_at() const { return session_->application().drawn(creature()).position; }
    std::optional<kinetra::Vec2> caller_shown_at() const;
    kinetra::Camera2D camera(const WorldStaging &staging) const;

    void point_at(kinetra::Vec2 place);
    void press(kinetra::MouseButton button = kinetra::MouseButton::left) { input_.click(button); }
    std::optional<kinetra::Vec2> on_hand(std::string_view card) const;
    std::optional<kinetra::Vec2> seen_at(kinetra::Vec2 place, float height = 0) const;
    kinetra::Vec2 in_the_picture(kinetra::Vec2 place, float height = 0) const {
        return seen_at(place, height).value();
    }
    std::optional<kinetra::Vec2> brain_input(std::size_t sense) const;

  private:
    static kinetra::Vec2 shown(kinetra::Vec2 in_the_game, float larger);

    std::shared_ptr<kinetra_lab::GuideMemory> memory_;
    std::unique_ptr<evo::Session> session_;
    kinetra::SyntheticInput input_;
    std::uint32_t creature_{};
    float larger_;
    std::optional<WorldStaging> seen_;
};

struct Dive {
    static constexpr double lead_seconds = 1746;
    static constexpr int ticks_more = 154;
    static constexpr std::uint32_t creature = 822;
    static constexpr float larger = 5;
    static constexpr WorldStaging whole_land{Land::view, {-15, 2}, 90};
    static constexpr float how_deep = 5.05f;
    static constexpr kinetra::Vec2 lands_on{15.82f, -8.418f};
    static constexpr double slowest = 0.2;
    static constexpr int pictures = 154, begun_before = 26, lands_at = 146, slows_from = 30, slowest_in = 100;

    static Land begun();
    static float share(int picture) {
        return kinetra::smoothstep(static_cast<float>(picture + begun_before) /
                                   static_cast<float>(lands_at + begun_before));
    }
    static double speed(int picture) {
        return 1 - (1 - slowest) *
                       static_cast<double>(kinetra::smoothstep(static_cast<float>(picture - slows_from) /
                                                               static_cast<float>(slowest_in - slows_from)));
    }
    static WorldStaging seen_in(const Land &land, float share) {
        return land.on_the_way_in(whole_land, share, how_deep, lands_on);
    }
};

struct Birth {
    static constexpr double lead_seconds = 1718.1;
    static constexpr int born_in = 11;
    static constexpr WorldStaging beside_the_fire{Land::view, {-8, 28.9f}, 5.4f};
};

class Hand {
  public:
    static constexpr double lead_seconds = 1757;
    static constexpr int ticks_more = 21;
    static constexpr float larger = 1.8f;
    static constexpr WorldStaging home_and_beyond{Land::view, {19.4f, -12.6f}, 14};
    static constexpr float how_deep = 3.13f;
    static constexpr kinetra::Vec2 far_from_home{29.3f, -18.6f}, beside_the_fire{13.4f, -14.8f},
        across_the_river{27.6f, -17.7f};
    static constexpr float how_near = 1.2f;
    static constexpr double slowest = 0.5;
    static constexpr std::size_t hunger = 2, hear = 6;
    static constexpr kinetra::Vec2 beside_it_by{-1.2f, 1.2f};
    static constexpr int pictures = 630, moves_out = 57, stands_still = 147, slow_until = 146,
                         real_time_in = 180, pointer_comes = 184, points_at_it = 202, opens = 207,
                         on_move = 223, takes_it = 239, over_the_far_side = 267, puts_it_down = 273,
                         back_at_the_camp = 308, opens_again = 316, on_flood = 330, floods = 342, gone = 390,
                         turns_to_it = 400, stands_near = 504, comes_back = 486, beside_it = 518,
                         opens_kindly = 522, feeds = 537, lets_it_eat = 555, first_bite = 545,
                         young_one = 566;

    Hand();
    static double speed(int picture);
    void play(int picture);
    void draw(kinetra::Runtime &runtime) { land_.draw(runtime); }

    Land &land() { return land_; }
    kinetra::Vec2 pointer() const { return pointer_; }
    kinetra::Vec2 creature() const;
    std::optional<kinetra::Vec2> caller() const;

  private:
    kinetra::Vec2 way(int picture) const;
    kinetra::Vec2 line(std::string_view card) const;
    WorldStaging seen_in(int picture) const;

    Land land_;
    kinetra::Vec2 pointer_{}, left_from_{};
};

class Hall {
  public:
    static constexpr WorldStaging seen_whole{
        {kinetra::ViewMode::perspective, kinetra::radians(50), 0, kinetra::radians(45)}, {4320, 3300}, 2700};
    static constexpr WorldStaging one_machine{seen_whole.view, {4000, 4060}, 1080};

    static constexpr double busy_at = 182, one_is_served_at = 182.6;
    static constexpr int done_in = 17;

    explicit Hall(double lead_seconds);
    void step();
    void draw(kinetra::Runtime &runtime, const WorldStaging &staging) const;

    const i4sim::Simulation &simulation() const { return controller_.simulation(); }

  private:
    i4sim::FactoryController controller_;
    kinetra::Camera2D camera_;
};

class LeftAlone {
  public:
    static constexpr int pictures = 44;

    LeftAlone();
    void step();
    void draw(kinetra::Runtime &runtime) const;

  private:
    kinetra::LaunchMenu menu_;
};

std::vector<Scene> film_takes();
std::vector<Scene> film_worlds();
}
