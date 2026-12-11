#include "evo/school/founders.h"
#include "evo/school/school_run.h"

#include <doctest/doctest.h>

#include <cstdint>
#include <stdexcept>
#include <thread>
#include <vector>

namespace {
/// i4sim's grazer and hunter founders of `seed`, the shortest school, as start_evo() asks for
/// a meadow with hunters.
std::vector<evo::Founder> i4sim_founders(std::uint32_t seed, const evo::school::Graduated &graduated) {
    auto founders = evo::school::grazer_founders(seed, evo::school::Schools::i4sim, graduated);
    founders.push_back(evo::school::hunter_founder(seed, evo::school::HunterSchool::i4sim, graduated));
    return founders;
}

/// Waits for `run` to end, as a window does between its frames.
std::vector<evo::Founder> wait_for(evo::school::SchoolRun &run) {
    while (!run.done())
        std::this_thread::yield();
    return run.take();
}
} // namespace

TEST_CASE("founders at school on threads are the founders of the seed, however the threads run") {
    const std::uint32_t seed = 4;
    const auto direct = i4sim_founders(seed, {});
    // Two runs of the same seed at once, so their threads interleave as the machine pleases.
    evo::school::SchoolRun first([&](const auto &graduated) { return i4sim_founders(seed, graduated); }, 2);
    evo::school::SchoolRun second([&](const auto &graduated) { return i4sim_founders(seed, graduated); }, 2);
    for (auto *run : {&first, &second}) {
        const auto founders = wait_for(*run);
        CHECK(run->graduated() == run->pupils());
        REQUIRE(founders.size() == direct.size());
        for (std::size_t pupil = 0; pupil < direct.size(); ++pupil) {
            CHECK(founders[pupil].tribe == direct[pupil].tribe);
            CHECK(founders[pupil].role == direct[pupil].role);
            CHECK(founders[pupil].brain.genome() == direct[pupil].brain.genome());
        }
    }
}

TEST_CASE("a school run gives what its job threw, and its founders once") {
    evo::school::SchoolRun failing(
        [](const auto &) -> std::vector<evo::Founder> { throw std::runtime_error("x"); }, 1);
    CHECK_THROWS_AS(wait_for(failing), std::runtime_error);
    evo::school::SchoolRun empty([](const auto &) { return std::vector<evo::Founder>{}; }, 1);
    CHECK(wait_for(empty).empty());
    CHECK_THROWS_AS(empty.take(), std::logic_error);
    CHECK_THROWS_AS((evo::school::SchoolRun{evo::school::SchoolRun::Job{}, 1}), std::invalid_argument);
    CHECK_THROWS_AS((evo::school::SchoolRun{[](const auto &) { return std::vector<evo::Founder>{}; }, 0}),
                    std::invalid_argument);
}

TEST_CASE("a school run that is left stops at its next graduation") {
    // Schools::all takes seconds; leaving it at once waits only for the pupil at its lessons.
    evo::school::SchoolRun run(
        [](const auto &graduated) {
            return evo::school::grazer_founders(9, evo::school::Schools::all, graduated);
        },
        3);
    CHECK(run.graduated() < run.pupils());
}

TEST_CASE("a school run without a thread does its job inside wait(), with the same founders") {
    const std::uint32_t seed = 4;
    const auto direct = i4sim_founders(seed, {});
    evo::school::SchoolRun run([&](const auto &graduated) { return i4sim_founders(seed, graduated); }, 2,
                               evo::school::Start::on_wait);
    CHECK(run.start() == evo::school::Start::on_wait);
    // Nothing runs before wait(): the web page draws its wait first.
    CHECK_FALSE(run.done());
    CHECK(run.graduated() == 0);
    run.wait();
    CHECK(run.done());
    CHECK(run.graduated() == run.pupils());
    const auto founders = run.take();
    REQUIRE(founders.size() == direct.size());
    for (std::size_t pupil = 0; pupil < direct.size(); ++pupil)
        CHECK(founders[pupil].brain.genome() == direct[pupil].brain.genome());
    // A run left before its wait() never does its job.
    const evo::school::SchoolRun left(
        [](const auto &) -> std::vector<evo::Founder> { throw std::runtime_error("x"); }, 1,
        evo::school::Start::on_wait);
    CHECK_FALSE(left.done());
}
