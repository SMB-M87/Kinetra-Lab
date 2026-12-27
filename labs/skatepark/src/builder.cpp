#include "skatepark/builder.h"

#include "skatepark/grass.h"

#include <kinetra/simulation/collision_grid.h>

#include <algorithm>
#include <functional>
#include <ranges>
#include <stdexcept>
#include <utility>

namespace skatepark {
namespace {

Part ready_to_stand(Part part) {
    part.base = part.sizes[Size::drop];
    return part;
}

int turned(int turn, int steps) {
    const int around = (turn + steps * placing_turn) % turns;
    return around < 0 ? around + turns : around;
}

Part carried_along(const Part &part, const Part &before, const Part &after) {
    auto moved = part;
    moved.place = after.turn == before.turn ? part.place + (after.place - before.place)
                                            : in_park(after, in_part(before, part.place));
    moved.base += after.base - before.base;
    moved.turn = turned(part.turn, after.turn - before.turn);
    return moved;
}

std::vector<float> heights_below(const Park &park, std::size_t at, const std::vector<std::size_t> &together) {
    const auto &part = park[at];
    std::vector<float> heights{0};
    if (part.kind == PartKind::ground || part.kind == PartKind::terrain)
        return heights;
    const auto foot = footprint(part);
    for (std::size_t other = 0; other < park.size(); ++other) {
        const auto &lower = park[other];
        if (std::ranges::binary_search(together, other) || !may_carry(lower, part))
            continue;
        const auto depth = kinetra::penetration(foot, footprint(lower));
        if (depth && depth->depth > touching)
            heights.push_back(top(lower));
    }
    std::ranges::sort(heights, std::greater{});
    const auto repeated = std::ranges::unique(heights);
    heights.erase(repeated.begin(), repeated.end());
    return heights;
}

Attempt refused(std::vector<std::size_t> at, std::vector<Part> parts, std::string why) {
    return {std::move(at), std::move(parts), std::move(why), std::nullopt};
}

bool sinks(const Park &park, const Park &before, const std::vector<std::size_t> &together,
           std::size_t stood) {
    const bool new_grass = std::ranges::any_of(together, [&](std::size_t at) {
        return park[at].kind == PartKind::terrain && park[at] != before[at];
    });
    if (new_grass)
        for (std::size_t at = 0; at < park.size(); ++at)
            if (under_the_grass(park, park[at]) && !under_the_grass(before, before[at]))
                return true;
    return std::ranges::any_of(together, [&](std::size_t at) {
        return (at >= stood || park[at] != before[at]) && under_the_grass(park, park[at]);
    });
}

Attempt stand(Park park, std::size_t part, const Part &changed, const std::vector<std::size_t> &together,
              std::size_t stood) {
    const auto before = park;
    std::optional<Attempt> first;
    park[part] = changed;
    for (const float height : heights_below(park, part, together)) {
        auto standing = changed;
        standing.base = height;
        Attempt attempt{together, {}, {}, std::nullopt};
        for (const auto at : together) {
            park[at] = at == part ? standing : carried_along(before[at], before[part], standing);
            attempt.parts.push_back(park[at]);
        }
        const auto problems = park_problems(park, together);
        const bool only_grass = problems.empty() || problems.front().under_the_grass;
        const bool sunk = only_grass && sinks(park, before, together, stood);
        if (problems.empty() && !sunk)
            return attempt;
        if (!first && sunk) {
            attempt.refusal = "the grass is higher here";
            first = std::move(attempt);
        } else if (!first) {
            const auto &problem = problems.front();
            attempt.refusal = problem.text;
            const bool ours = std::ranges::binary_search(together, problem.part);
            attempt.in_the_way = ours ? problem.other : std::optional{problem.part};
            first = std::move(attempt);
        }
    }
    return std::move(*first);
}

}

kinetra::Vec2 on_grid(kinetra::Vec2 place) {
    constexpr kinetra::Vec2 origin{-placing_grid / 2, -placing_grid / 2};
    return kinetra::grid_cell_center(kinetra::grid_cell(place, placing_grid, origin), placing_grid, origin);
}

Builder::Builder(Park park) : park_(std::move(park)) {
    if (const auto problems = park_problems(park_); !problems.empty())
        throw std::invalid_argument("A builder needs a park without problems: " + problems.front().text);
}

Attempt Builder::try_place(Part part) const {
    const auto at = park_.size();
    if (auto problem = size_problem(ready_to_stand(part)))
        return refused({at}, {part}, std::move(*problem));
    part.place = on_grid(part.place);
    auto park = park_;
    park.push_back(part);
    return stand(std::move(park), at, part, {at}, park_.size());
}

Attempt Builder::try_changed(std::size_t part, const Part &changed) const {
    auto along = together(part);
    if (auto problem = size_problem(ready_to_stand(changed))) {
        auto parts = parts_at(along);
        return refused(std::move(along), std::move(parts), std::move(*problem));
    }
    return stand(park_, part, changed, along, park_.size());
}

Attempt Builder::try_move(std::size_t part, kinetra::Vec2 place, int steps) const {
    auto changed = park_.at(part);
    changed.place = place;
    if (!size_problem(ready_to_stand(changed)))
        changed.place = park_[part].place + on_grid(place - park_[part].place);
    changed.turn = turned(changed.turn, steps);
    return try_changed(part, changed);
}

Attempt Builder::try_turn(std::size_t part, int steps) const {
    auto changed = park_.at(part);
    changed.turn = turned(changed.turn, steps);
    return try_changed(part, changed);
}

std::vector<Part> Builder::parts_at(const std::vector<std::size_t> &at) const {
    std::vector<Part> parts;
    parts.reserve(at.size());
    for (const auto index : at)
        parts.push_back(park_[index]);
    return parts;
}

Attempt Builder::change(Attempt attempt) {
    if (!attempt.allowed())
        return attempt;
    auto before = parts_at(attempt.at);
    if (before == attempt.parts)
        return attempt;
    for (std::size_t each = 0; each < attempt.at.size(); ++each)
        park_[attempt.at[each]] = attempt.parts[each];
    steps_.push_back({Change::moved, attempt.at, std::move(before)});
    return attempt;
}

Attempt Builder::place(const Part &part) {
    auto attempt = try_place(part);
    if (attempt.allowed()) {
        park_.push_back(attempt.parts.front());
        steps_.push_back({Change::placed, attempt.at, {}});
    }
    return attempt;
}

Attempt Builder::move(std::size_t part, kinetra::Vec2 place, int steps) {
    return change(try_move(part, place, steps));
}

Attempt Builder::turn(std::size_t part, int steps) {
    return change(try_turn(part, steps));
}

std::size_t Builder::remove(std::size_t part) {
    auto gone = together(part);
    auto before = parts_at(gone);
    for (const auto at : gone | std::views::reverse)
        park_.erase(park_.begin() + static_cast<std::ptrdiff_t>(at));
    const auto count = gone.size();
    steps_.push_back({Change::removed, std::move(gone), std::move(before)});
    return count;
}

bool Builder::undo() {
    if (steps_.empty())
        return false;
    auto step = std::move(steps_.back());
    steps_.pop_back();
    switch (step.change) {
    case Change::placed:
        park_.pop_back();
        break;
    case Change::moved:
        for (std::size_t each = 0; each < step.at.size(); ++each)
            park_[step.at[each]] = std::move(step.before[each]);
        break;
    case Change::removed:
        for (std::size_t each = 0; each < step.at.size(); ++each)
            park_.insert(park_.begin() + static_cast<std::ptrdiff_t>(step.at[each]),
                         std::move(step.before[each]));
        break;
    }
    return true;
}

}
