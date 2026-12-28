#pragma once

#include "evo/application.h"
#include "evo/director.h"

#include <kinetra/simulation/math.h>
#include <kinetra/view/camera.h>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <ostream>
#include <vector>

namespace evo {

class SceneRun {
  public:
    static constexpr std::uint64_t steps_per_second = Application::real_time_ups;
    static constexpr double step_seconds = 1.0 / static_cast<double>(steps_per_second);
    static constexpr kinetra::Vec2 viewport{1280, 800};

    explicit SceneRun(Application &application);
    void step() { application_.advance(step_seconds, {}, camera_); }
    const Application &application() const { return application_; }

  private:
    Application &application_;
    kinetra::Camera2D camera_;
};

struct ListedScene {
    std::size_t number{};
    Scene scene;
    std::uint64_t steps{};
};

struct SceneList {
    std::uint64_t began{};
    std::vector<ListedScene> scenes;
};

using SceneChoice = std::function<bool(const ListedScene &)>;
SceneList list_scenes(Application &application, std::uint64_t seconds, const SceneChoice &last = {});
void print_scenes(std::ostream &out, const SceneList &list);

class SceneFilm {
  public:
    static constexpr std::uint64_t lead_steps = 4 * SceneRun::steps_per_second;

    SceneFilm(Application &application, ListedScene listed);
    void step();
    bool over() const;
    ShownScene shown() const;
    void aim(kinetra::Camera2D &camera) const { run_.application().look_at_scene(place_, camera); }

    static std::uint64_t first_tick(const Story &story, std::uint64_t began);

  private:
    void look();

    SceneRun run_;
    ListedScene listed_;
    kinetra::Vec2 place_;
    bool told_{};
};

}
