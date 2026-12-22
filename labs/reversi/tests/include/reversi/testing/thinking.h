#pragma once

#include "reversi/match.h"
#include "reversi/presentation/table.h"
#include "reversi/search.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstdint>
#include <optional>

namespace reversi::testing {
constexpr std::uint64_t frames_for(std::uint64_t nodes) {
    return (nodes + nodes_per_frame - 1) / nodes_per_frame;
}

inline Answer in_slices(const Match &match, std::uint64_t &questions) {
    const Thought thought = think_in_slices(match);
    questions = 1;
    std::optional<Answer> told = thought();
    for (; !told; told = thought())
        ++questions;
    return *told;
}

inline std::uint64_t check_sliced(const Match &match, const Answer &at_once) {
    std::uint64_t questions = 0;
    const Answer sliced = in_slices(match, questions);
    CHECK(sliced.move == at_once.move);
    CHECK(sliced.value == at_once.value);
    CHECK(sliced.principal_variation == at_once.principal_variation);
    CHECK(sliced.depth == at_once.depth);
    CHECK(sliced.nodes == at_once.nodes);
    CHECK(sliced.cut_branches == at_once.cut_branches);
    CHECK(sliced.table_hits == at_once.table_hits);
    CHECK(sliced.proven == at_once.proven);
    CHECK(std::ranges::equal(sliced.values, at_once.values, [](const auto &a, const auto &b) {
        return a.move == b.move && a.value == b.value;
    }));
    const bool searches = search_plan(match.settings().opponent, match.position()).has_value();
    CHECK(questions == (searches ? frames_for(at_once.nodes) : 1));
    return questions;
}
}
