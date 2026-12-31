#pragma once
#include "capture/scenes/scenes.h"

#include "dotio/application.h"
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
    static constexpr int unfolds_at = 48, player_moves_at = 108;
    static constexpr double slowed = 0.45;

    explicit Guess(std::size_t moves = moves_before);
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
    };
    static constexpr double lead_seconds = 202.67;
    static constexpr int slows_at = 120;
    static constexpr double slowest = 0.25;
    static constexpr WorldStaging round_the_player{
        {kinetra::ViewMode::perspective, kinetra::radians(30), 0, kinetra::radians(45)}, {1.5f, 2.5f}, 22};

    Chase();
    void step(double speed = 1);
    void show_aim() { aim_shown_ = true; }
    kinetra::Vec2 draw(kinetra::Runtime &runtime, const WorldStaging &staging);
    std::optional<kinetra::Vec2> farthest_ring() const { return farthest_ring_; }

    dotio::Application &application() { return application_; }
    const std::vector<Aim> &aims() const { return aims_; }

  private:
    void follow_arrows(const std::vector<bool> &flying);

    dotio::Application application_;
    kinetra::Camera2D camera_;
    std::vector<Aim> aims_;
    std::size_t corner_{};
    bool aim_shown_{};
    std::optional<kinetra::Vec2> farthest_ring_{};
};

i4sim::Blueprint numbered_floor(std::string_view blueprint = i4sim_capture_blueprint);

class ClosedMachine {
  public:
    static constexpr std::uint32_t seed = 49;
    static constexpr double lead_seconds = 75;
    static constexpr std::size_t machine = 8;
    static constexpr WorldStaging around_the_machine{
        {kinetra::ViewMode::perspective, kinetra::radians(42), 0, kinetra::radians(45)}, {1100, 1480}, 1900};
    static constexpr WorldStaging where_one_turns{around_the_machine.view, {830, 1730}, 1350};

    ClosedMachine();
    void step(double speed = 1);
    void close();
    kinetra::Vec2 draw(kinetra::Runtime &runtime, const WorldStaging &staging) const;

    const i4sim::Simulation &simulation() const { return controller_.simulation(); }
    std::vector<std::size_t> on_the_way() const;
    const std::vector<std::size_t> &sent_away() const { return sent_away_; }

  private:
    i4sim::FactoryController controller_;
    kinetra::Camera2D camera_;
    std::vector<std::size_t> sent_away_;
    std::vector<kinetra::Vec2> given_up_;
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
    WorldStaging on_the_way_in(const WorldStaging &from, float share, float how_deep = 5.05f) const;
    void draw(kinetra::Runtime &runtime, const WorldStaging &staging);

    evo::Application &application() { return session_->application(); }
    const evo::World &world() const { return session_->application().world(); }
    const evo::Creature &creature() const;
    kinetra::Vec2 shown_at() const { return session_->application().drawn(creature()).position; }
    kinetra::Camera2D camera(const WorldStaging &staging) const;

    void point_at(kinetra::Vec2 place);
    void press(kinetra::MouseButton button = kinetra::MouseButton::left) { input_.click(button); }
    std::optional<kinetra::Vec2> on_hand(std::string_view card) const;
    kinetra::Vec2 in_the_picture(kinetra::Vec2 place, float height = 0) const;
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
    static constexpr double lead_seconds = 1754;
    static constexpr std::uint32_t creature = 822;
    static constexpr float larger = 5;
    static constexpr WorldStaging whole_land{Land::view, {-15, 2}, 90};
    static constexpr int pictures = 154, begun_before = 26, lands_at = 146;
};

class Hand {
  public:
    static constexpr double lead_seconds = 1755.2;
    static constexpr float larger = 1.8f;
    static constexpr WorldStaging home_and_beyond{Land::view, {18.9f, -11.8f}, 13.2f};
    static constexpr float how_deep = 3.13f;
    static constexpr kinetra::Vec2 far_from_home{27.2f, -12}, beside_the_fire{13.4f, -13.6f};
    static constexpr std::size_t hunger = 2, hear = 6;
    static constexpr int pictures = 756, moves_out = 162, stands_still = 270, points_at_it = 312, opens = 324,
                         on_move = 348, takes_it = 360, over_the_far_side = 420, puts_it_down = 432,
                         back_at_the_camp = 488, opens_again = 504, on_flood = 524, floods = 540, gone = 590;

    Hand();
    void play(int picture);
    void draw(kinetra::Runtime &runtime) { land_.draw(runtime); }

    Land &land() { return land_; }
    kinetra::Vec2 pointer() const { return pointer_; }
    kinetra::Vec2 creature() const;

  private:
    kinetra::Vec2 way(int picture) const;
    kinetra::Vec2 line(std::string_view card) const;

    Land land_;
    kinetra::Vec2 pointer_{}, left_from_{};
};

class Hall {
  public:
    static constexpr WorldStaging seen_whole{
        {kinetra::ViewMode::perspective, kinetra::radians(50), 0, kinetra::radians(45)}, {4320, 3300}, 2700};
    static constexpr WorldStaging seen_aslant{
        {kinetra::ViewMode::perspective, kinetra::radians(48), kinetra::radians(15), kinetra::radians(45)},
        {4320, 2500},
        3700};

    static constexpr int busy_at = 182, busy_again_at = 396;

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
    LeftAlone();
    void step();
    void draw(kinetra::Runtime &runtime, float larger) const;

  private:
    kinetra::LaunchMenu menu_;
};

std::vector<Scene> film_takes();
std::vector<Scene> film_worlds();
}
