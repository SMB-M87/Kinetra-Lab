#pragma once
#include "capture/scenes/scenes.h"

#include "dotio/application.h"
#include "i4sim/controller.h"
#include "reversi/presentation/effects.h"
#include "reversi/presentation/insight.h"
#include "reversi/presentation/table.h"

#include <kinetra/simulation/math.h>
#include <kinetra/view/camera.h>
#include <kinetra/view/scene_camera.h>

#include <cstddef>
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
    static constexpr Staging whole_board{{4, 4}, 8.4f}, on_the_line{{4.6f, 3.1f}, 6.4f};

    Guess();
    void step();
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
    static constexpr double lead_seconds = 12;
    static constexpr WorldStaging from_above{
        {kinetra::ViewMode::perspective, kinetra::radians(30), 0, kinetra::radians(45)}, {2, -3}, 30};
    static constexpr WorldStaging over_the_maze{kinetra::perspective_view, {2, -2}, 38};
    static constexpr WorldStaging behind_the_player{
        {kinetra::ViewMode::perspective, kinetra::radians(54), kinetra::radians(45), kinetra::radians(45)},
        {2, -2},
        28};

    Chase();
    void step();
    void show_plan() { application_.layers = {dotio::Layer::plan}; }
    void draw(kinetra::Runtime &runtime, const WorldStaging &staging);

    dotio::Application &application() { return application_; }

  private:
    dotio::Application application_;
    kinetra::Camera2D camera_;
};

class ClosedMachine {
  public:
    static constexpr double lead_seconds = 50.5;
    static constexpr std::size_t machine = 15;
    static constexpr WorldStaging around_the_machine{
        {kinetra::ViewMode::perspective, kinetra::radians(46), 0, kinetra::radians(45)}, {2550, 1750}, 1700};
    static constexpr WorldStaging close_by{
        {kinetra::ViewMode::perspective, kinetra::radians(40), kinetra::radians(20), kinetra::radians(45)},
        {2520, 1800},
        1000};
    static constexpr WorldStaging whole_floor{
        {kinetra::ViewMode::perspective, kinetra::radians(42), 0, kinetra::radians(45)}, {2160, 1300}, 2300};

    ClosedMachine();
    void step();
    void close();
    void draw(kinetra::Runtime &runtime, const WorldStaging &staging) const;

    const i4sim::Simulation &simulation() const { return controller_.simulation(); }
    std::vector<std::size_t> on_the_way() const;
    const std::vector<std::size_t> &sent_away() const { return sent_away_; }

  private:
    i4sim::FactoryController controller_;
    kinetra::Camera2D camera_;
    std::vector<std::size_t> sent_away_;
};

std::vector<Scene> film_takes();
}
