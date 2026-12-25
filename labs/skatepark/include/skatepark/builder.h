#pragma once

#include "skatepark/park.h"

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

namespace skatepark {

inline constexpr float placing_grid = 0.5f;
inline constexpr int placing_turn = 1;
inline constexpr int placing_turn_degrees = 360 / turns * placing_turn;

kinetra::Vec2 on_grid(kinetra::Vec2 place);

struct Attempt {
    std::vector<std::size_t> at;
    std::vector<Part> parts;
    std::string refusal;
    std::optional<std::size_t> in_the_way;
    bool allowed() const { return refusal.empty(); }
};

class Builder {
  public:
    explicit Builder(Park park = {});

    const Park &park() const { return park_; }
    std::vector<std::size_t> together(std::size_t part) const { return standing_with(park_, part); }

    Attempt try_place(Part part) const;
    Attempt try_move(std::size_t part, kinetra::Vec2 place, int steps = 0) const;
    Attempt try_turn(std::size_t part, int steps = 1) const;

    Attempt place(const Part &part);
    Attempt move(std::size_t part, kinetra::Vec2 place, int steps = 0);
    Attempt turn(std::size_t part, int steps = 1);
    std::size_t remove(std::size_t part);

    bool can_undo() const { return !steps_.empty(); }
    bool undo();

  private:
    enum class Change { placed, moved, removed };
    struct Step {
        Change change;
        std::vector<std::size_t> at;
        std::vector<Part> before;
    };

    Attempt try_changed(std::size_t part, const Part &changed) const;
    std::vector<Part> parts_at(const std::vector<std::size_t> &at) const;
    Attempt change(Attempt attempt);

    Park park_;
    std::vector<Step> steps_;
};

}
