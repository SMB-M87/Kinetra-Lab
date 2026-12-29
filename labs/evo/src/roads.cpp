#include "evo/roads.h"

#include "evo/senses.h"

#include <kinetra/simulation/clusters.h>
#include <kinetra/simulation/collision_grid.h>

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <set>
#include <stdexcept>
#include <vector>

namespace evo {
namespace {
constexpr float forgotten = 0.01f;
constexpr float squares_ahead = 2;
constexpr std::size_t turns_a_side = 4, turns_round_water = 8;
constexpr float widest_turn = kinetra::half_turn * 50 / 180;
constexpr auto place_of = [](const RoadSquare &square) { return square.place(); };
constexpr float neighboring = 1.5f, pieces_a_square = 8;

using Turns = std::array<kinetra::Vec2, 2 * turns_round_water>;

Turns turns_from_the_straight_line() {
    Turns turns;
    for (std::size_t at = 0; at < turns_round_water; ++at) {
        const auto turn =
            kinetra::unit_vector(widest_turn * static_cast<float>(at + 1) / static_cast<float>(turns_a_side));
        turns[2 * at] = turn;
        turns[2 * at + 1] = kinetra::flip_y(turn);
    }
    return turns;
}
}

std::string_view road_mode_name(RoadMode mode) {
    switch (mode) {
    case RoadMode::off:
        return "off";
    case RoadMode::watch:
        return "watch";
    case RoadMode::on:
        return "on";
    }
    throw std::invalid_argument("Unknown mode of the roads");
}

std::optional<RoadMode> road_mode_named(std::string_view name) {
    for (const auto mode : road_modes)
        if (name == road_mode_name(mode))
            return mode;
    return std::nullopt;
}

void validate(const RoadSettings &settings) {
    const auto within = [](float value, float least, float most) { return value >= least && value <= most; };
    if (std::ranges::find(road_modes, settings.mode) == road_modes.end())
        throw std::invalid_argument("Unknown mode of the roads");
    if (!(within(settings.square, 1, 64) && within(settings.half_life_seconds, 1, 1e6f) &&
          within(settings.road_from, forgotten, 1000) &&
          within(settings.most_counted, settings.road_from, 1000) && within(settings.faster, 1, 4) &&
          within(settings.cart_weight, 0, 100) && within(settings.camp_edge, 0, 64)))
        throw std::invalid_argument("Invalid settings of the roads");
}

Roads::Roads(const RoadSettings &settings, RoadState state)
    : settings_(settings), kept_(kinetra::exp(-std::numbers::ln2_v<float> / settings.half_life_seconds)),
      state_(std::move(state)) {
    std::ranges::sort(state_.squares, {}, place_of);
}

RoadSquare Roads::square_at(kinetra::Vec2 point) const {
    const auto cell = kinetra::grid_cell(point, settings_.square);
    return {.column = cell.column, .row = cell.row};
}

float Roads::worn(kinetra::Vec2 point) const {
    if (state_.squares.empty())
        return 0;
    const auto place = square_at(point).place();
    const auto found = std::ranges::lower_bound(state_.squares, place, {}, place_of);
    return found != state_.squares.end() && found->place() == place ? found->wear : 0.f;
}

kinetra::Vec2 Roads::aim(kinetra::Vec2 from, kinetra::Vec2 camp, const Blocked &blocked,
                         const Blocked &under_water) const {
    static const Turns turns = turns_from_the_straight_line();
    const auto way = camp - from;
    const float away = kinetra::length(way);
    const bool cut_off = under_water && away > 0 && under_water(from, camp);
    if (!cut_off && (state_.squares.empty() || !(away > settings_.camp_edge)))
        return camp;
    const auto ahead = way / away;
    const auto looked_at = [&](kinetra::Vec2 turn) {
        return from + to_world(turn, ahead) * (squares_ahead * settings_.square);
    };
    const auto worth = [&](kinetra::Vec2 turn) {
        const float detour = 1 - turn.x;
        return cut_off ? -detour : std::min(worn(looked_at(turn)) / settings_.most_counted, 1.f) - detour;
    };
    const auto dry = [&](kinetra::Vec2 turn) {
        return !under_water || !under_water(from, from + to_world(turn, ahead) * away);
    };
    std::optional<kinetra::Vec2> chosen;
    float most = cut_off ? -std::numeric_limits<float>::infinity() : worth({1, 0});
    for (const auto turn : std::span(turns).first(2 * (cut_off ? turns_round_water : turns_a_side))) {
        if (most >= turn.x)
            break;
        const float value = worth(turn);
        if (value > most && !blocked(from, looked_at(turn)) && dry(turn)) {
            chosen = turn;
            most = value;
        }
    }
    return chosen ? from + to_world(*chosen, ahead) * away : camp;
}

void Roads::wear(kinetra::Vec2 from, kinetra::Vec2 to, float weight) {
    const auto step = to - from;
    const float walked = kinetra::length(step);
    if (!(walked > 0))
        return;
    const int pieces = 1 + static_cast<int>(pieces_a_square * walked / settings_.square);
    const float share = 1 / static_cast<float>(pieces);
    const float crossed = walked * share / settings_.square;
    for (int piece = 0; piece < pieces; ++piece) {
        auto square = square_at(from + step * ((static_cast<float>(piece) + 0.5f) * share));
        const auto found = std::ranges::lower_bound(state_.squares, square.place(), {}, place_of);
        const bool known = found != state_.squares.end() && found->place() == square.place();
        const float before = known ? found->wear : 0.f;
        const double length = static_cast<double>(walked * share);
        state_.walked += length;
        if (before >= settings_.road_from)
            state_.walked_on_road += length;
        square.wear = std::min(before + crossed * weight, most_wear);
        if (known)
            *found = square;
        else if (square.wear > 0)
            state_.squares.insert(found, square);
    }
}

void Roads::fade() {
    for (auto &square : state_.squares)
        square.wear *= kept_;
    std::erase_if(state_.squares, [](const RoadSquare &square) { return square.wear < forgotten; });
}

Roads::Survey Roads::survey(std::span<const kinetra::Vec2> camps) const {
    Survey survey;
    survey.worn = state_.squares.size();
    std::vector<kinetra::Vec2> centers;
    for (const auto &[column, row, wear] : state_.squares)
        if (wear >= settings_.road_from)
            centers.push_back(kinetra::grid_cell_center({.row = row, .column = column}, settings_.square));
    survey.road = centers.size();
    const auto groups = kinetra::proximity_clusters(centers, neighboring * settings_.square);
    for (const auto &group : groups.clusters)
        survey.largest = std::max(survey.largest, group.count);
    std::vector<std::set<std::uint32_t>> reached(camps.size());
    std::vector<std::size_t> camps_of(groups.clusters.size());
    for (std::size_t camp = 0; camp < camps.size(); ++camp) {
        for (std::size_t at = 0; at < centers.size(); ++at)
            if (kinetra::distance(centers[at], camps[camp]) <= settings_.camp_edge + settings_.square)
                reached[camp].insert(groups.labels[at]);
        for (const auto group : reached[camp])
            ++camps_of[group];
    }
    survey.linked = static_cast<std::size_t>(std::ranges::count_if(reached, [&](const auto &groups_there) {
        return std::ranges::any_of(groups_there, [&](std::uint32_t group) { return camps_of[group] > 1; });
    }));
    return survey;
}

}
