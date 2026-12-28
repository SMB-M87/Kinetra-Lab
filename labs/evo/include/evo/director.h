#pragma once

#include "evo/stories.h"

#include <kinetra/simulation/math.h>

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace evo {

struct NamedCreature {
    std::uint32_t id{};
    std::string name;
};

struct Scene {
    Story story;
    std::string subject_name, other_name;
    double score{}, seconds{};
    bool cuts{};
    std::string second_name{};

    bool worth_reading() const;
};

const Creature *living_subject(const World &world, const Story &story);

class Director {
  public:
    static constexpr double shortest_scene = 6, longest_scene = 20;
    static constexpr double better = 1.5;

    void observe(const World &world, std::span<const NamedCreature> named = {});
    bool advance(double viewer_seconds, const World &world, kinetra::Aabb view, bool calm = false);
    const Scene *scene() const { return scene_ ? &*scene_ : nullptr; }
    bool told(const Story &story) const;
    void clear() { *this = {}; }

  private:
    const Story *next(std::uint64_t tick) const;

    struct Names {
        Story story;
        std::string subject, other, second;
    };

    Stories stories_;
    std::optional<Scene> scene_;
    std::vector<Story> shown_;
    std::vector<Names> names_;
};

}
