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

#include <kinetra/runtime/attract.h>
#include <kinetra/runtime/launcher.h>
#include <kinetra/simulation/math.h>
#include <kinetra/view/camera.h>
#include <kinetra/view/scene_camera.h>

#include <cstddef>
#include <cstdint>
#include <memory>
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
    struct Aim {
        kinetra::Vec2 from, at;
        double shot_at, arrives;
    };
    static constexpr double lead_seconds = 42.83;
    static constexpr WorldStaging from_above{
        {kinetra::ViewMode::perspective, kinetra::radians(30), 0, kinetra::radians(45)}, {0, 0}, 30};

    Chase();
    void step(double speed = 1);
    void show_aim() { aim_shown_ = true; }
    void draw(kinetra::Runtime &runtime, const WorldStaging &staging);

    dotio::Application &application() { return application_; }
    const std::vector<Aim> &aims() const { return aims_; }

  private:
    void follow_arrows(const std::vector<bool> &flying);

    dotio::Application application_;
    kinetra::Camera2D camera_;
    std::vector<Aim> aims_;
    std::size_t corner_{};
    bool aim_shown_{};
};

class ClosedMachine {
  public:
    static constexpr std::uint32_t seed = 49;
    static constexpr double lead_seconds = 75;
    static constexpr std::size_t machine = 8;
    static constexpr WorldStaging around_the_machine{
        {kinetra::ViewMode::perspective, kinetra::radians(42), 0, kinetra::radians(45)}, {1100, 1480}, 1900};
    static constexpr WorldStaging close_by{
        {kinetra::ViewMode::perspective, kinetra::radians(36), 0, kinetra::radians(45)}, {880, 1640}, 1500};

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

class Night {
  public:
    static constexpr double lead_seconds = 851;
    static constexpr WorldStaging round_the_fire{kinetra::perspective_view, {7.5f, 5.2f}, 15};

    Night();
    void step();
    void draw(kinetra::Runtime &runtime, const WorldStaging &staging);

    const evo::World &world() const { return session_->application().world(); }

  private:
    std::shared_ptr<kinetra_lab::GuideMemory> memory_;
    std::unique_ptr<evo::Session> session_;
    kinetra::Camera2D camera_;
};

class LeftAlone {
  public:
    LeftAlone();
    void step();
    void wait_for(std::size_t scene);
    void draw(kinetra::Runtime &runtime);

    const kinetra::AttractMode &attract() const { return attract_; }

  private:
    kinetra::LaunchMenu menu_;
    kinetra::AttractMode attract_;
    kinetra::Vec2 viewport_{1920, 1080};
};

std::vector<Scene> film_takes();
}
