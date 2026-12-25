#include "ride_helpers.h"

#include "skatepark/presentation/board_turn.h"
#include "skatepark/presentation/rider_model.h"
#include "skatepark/presentation/skateboard.h"
#include "skatepark/rider_pose.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>

using namespace skatepark;
using namespace skatepark::testing;
using kinetra::Vec3;

namespace {

using Pieces = std::vector<kinetra::LitPiece>;

constexpr std::array turning{Trick::kickflip, Trick::heelflip, Trick::shove_it};

RideControls asking(Trick trick) {
    return {.direction = trick == Trick::kickflip   ? kinetra::Vec2{-1, 0}
                         : trick == Trick::heelflip ? kinetra::Vec2{1, 0}
                                                    : kinetra::Vec2{0, -1},
            .trick = true};
}

struct Shown {
    Shown(float height, float speed, Footing footing = Footing::regular)
        : ride({ground()}), motion(ride.rider.state().board),
          figure(ride.place.scene, ride.rider.state(), footing) {
        fly_at(ride, {0, 0, height}, {1, 0}, speed);
        motion.put(ride.rider.state().board);
        figure = RiderFigure(ride.place.scene, ride.rider.state(), footing);
    }
    void tick(const RideControls &controls) {
        ride.go(feel::tick_seconds, controls);
        const auto &state = ride.rider.state();
        motion.ticked(state.board, feel::tick_seconds);
        const float under = clearance_under(ride.place.scene, state.board.pose());
        asked = false;
        turn.ticked(state.tricks, [&] {
            asked = true;
            return under;
        });
        figure.step(ride.place.scene, state, moves_of(state));
    }
    SeenBoard plain() const { return motion.seen(1); }
    SeenBoard board() const { return turn.shown(plain(), 1); }
    kinetra::Quaternion turned() const {
        return kinetra::conjugate(plain().pose.rotation) * board().pose.rotation;
    }

    Ride ride;
    BoardMotion motion;
    BoardTurn turn;
    RiderFigure figure;
    bool asked{};
};

std::vector<Vec3> skin_of(const Pieces &board) {
    constexpr float apart = 0.02f;
    std::vector<Vec3> skin;
    for (const auto &piece : board) {
        const auto &mesh = piece.mesh->mesh();
        for (std::size_t i = 0; i < mesh.indices.size(); i += 3)
            for (std::size_t side = 0; side < 3; ++side) {
                const auto corner = [&](std::size_t at) {
                    return kinetra::to_world(piece.pose, mesh.vertices[mesh.indices[i + at % 3]].position);
                };
                const Vec3 from = corner(side), to = corner(side + 1);
                const float steps = std::floor(kinetra::length(to - from) / apart) + 1;
                for (float step = 0; step < steps; ++step)
                    skin.push_back(kinetra::lerp(from, to, step / steps));
            }
    }
    return skin;
}

float deepest_in_a_shoe(const Pieces &board, const Pieces &rider) {
    const auto skin = skin_of(board);
    float deepest = 0;
    for (std::size_t shoe = rider.size() - 2; shoe < rider.size(); ++shoe) {
        Vec3 low{1, 1, 1}, high{-1, -1, -1};
        for (const auto &vertex : rider[shoe].mesh->mesh().vertices) {
            const auto &at = vertex.position;
            low = {std::min(low.x, at.x), std::min(low.y, at.y), std::min(low.z, at.z)};
            high = {std::max(high.x, at.x), std::max(high.y, at.y), std::max(high.z, at.z)};
        }
        for (const Vec3 place : skin) {
            const Vec3 at = kinetra::to_local(rider[shoe].pose, place);
            deepest = std::max(deepest, std::min({at.x - low.x, high.x - at.x, at.y - low.y, high.y - at.y,
                                                  at.z - low.z, high.z - at.z}));
        }
    }
    return deepest;
}

float lowest_of(const Pieces &pieces) {
    float low = 1e9f;
    for (const auto &piece : pieces)
        for (const auto &vertex : piece.mesh->mesh().vertices)
            low = std::min(low, kinetra::to_world(piece.pose, vertex.position).z);
    return low;
}

TrickState turning_at(Trick kind, float share, bool backwards = false) {
    TrickState tricks;
    tricks.now = {kind, backwards};
    tricks.seconds = share * feel::flip_seconds;
    return tricks;
}

}

TEST_CASE("The feet stay clear of the turning board, from the start of a trick until the landing") {
    const SkateboardModel board;
    const RiderModel rider;
    for (const auto footing : {Footing::regular, Footing::goofy})
        for (const auto trick : turning)
            for (const float speed : {4.f, -4.f}) {
                CAPTURE(static_cast<int>(footing));
                CAPTURE(name({trick, speed < 0}));
                Shown shown(1.2f, speed, footing);
                float deepest = 0, standing = 0;
                int landed = 0;
                for (int tick = 0; tick < 110; tick += 2) {
                    Pieces wood, body;
                    board.show(shown.board(), 1, wood);
                    rider.show(shown.figure.pose(), 1, body);
                    const float deep = deepest_in_a_shoe(wood, body);
                    if (tick == 0)
                        standing = deep;
                    deepest = std::max(deepest, deep);
                    for (int i = 0; i < 2; ++i) {
                        shown.tick(asking(trick));
                        landed += !shown.ride.rider.airborne();
                    }
                }
                CHECK(landed > 0);
                CHECK(shown.ride.rider.state().tricks.last.kind == trick);
                CHECK(deepest < standing + 0.01f);
            }
}

TEST_CASE("The drawn board turns once in a flip, half in a shove-it, and is whole at the earliest landing") {
    for (const auto trick : turning) {
        CAPTURE(name({trick, false}));
        Shown shown(1.5f, 4);
        float furthest_over = 1, turned_aside = 1;
        while (shown.ride.rider.state().tricks.share() < 1 - feel::catch_help) {
            shown.tick(asking(trick));
            REQUIRE(shown.ride.rider.airborne());
            furthest_over = std::min(furthest_over, kinetra::rotated({0, 0, 1}, shown.turned()).z);
            turned_aside = std::min(turned_aside, kinetra::rotated({1, 0, 0}, shown.turned()).x);
        }
        const bool flips = trick != Trick::shove_it;
        CHECK((furthest_over < -0.9f) == flips);
        CHECK((turned_aside < -0.9f) != flips);
        CHECK(kinetra::rotated({0, 0, 1}, shown.turned()).z > 0.999f);
        CHECK(kinetra::rotated({1, 0, 0}, shown.turned()).x * (flips ? 1 : -1) > 0.999f);
        CHECK(kinetra::length(shown.board().pose.position - shown.plain().pose.position) < 0.001f);
    }
}

TEST_CASE("A kickflip and a heelflip turn the board opposite ways") {
    std::vector<float> sideways;
    for (const auto trick : {Trick::kickflip, Trick::heelflip}) {
        Shown shown(1.5f, 4);
        while (shown.ride.rider.state().tricks.share() < 0.25f)
            shown.tick(asking(trick));
        sideways.push_back(kinetra::rotated({0, 0, 1}, shown.turned()).y);
    }
    CHECK(std::abs(sideways[0]) > 0.3f);
    CHECK(sideways[0] * sideways[1] < 0);
}

TEST_CASE("The board stays with its rider in a grab, and a trick broken off is turned out quickly") {
    Shown shown(1.5f, 4);
    for (int tick = 0; tick < 30; ++tick) {
        shown.tick({.direction = {0, 1}, .trick = true});
        CHECK(shown.board().pose == shown.plain().pose);
    }
    TrickState tricks;
    tricks.now = {Trick::kickflip, false};
    tricks.seconds = 0.4f * feel::flip_seconds;
    BoardTurn turn;
    turn.ticked(tricks);
    const auto over = [&](float share) {
        return kinetra::rotated({0, 0, 1}, turn.shown({}, share).pose.rotation).z;
    };
    CHECK(over(1) < 0);
    CHECK(over(0) == 1);
    CHECK(over(0.5f) > over(1));
    turn.ticked({});
    CHECK(over(1) < 1);
    for (int tick = 0; tick < 12; ++tick)
        turn.ticked({});
    CHECK(turn.shown({}, 0.5f).pose == SeenBoard{}.pose);
    turn.ticked(tricks);
    turn.put();
    CHECK(turn.shown({}, 1).pose == SeenBoard{}.pose);
}

TEST_CASE("In a jump from flat ground the turning board does not touch the ground") {
    const SkateboardModel model;
    for (const auto trick : turning) {
        CAPTURE(name({trick, false}));
        Shown shown(0.1f, 4);
        for (int tick = 0; tick < 60; ++tick)
            shown.tick({});
        for (int tick = 0; tick < 40; ++tick)
            shown.tick({.pop = true});
        float lowest = 1;
        for (int tick = 0; tick < 150; ++tick) {
            shown.tick(asking(trick));
            Pieces wood;
            model.show(shown.board(), 1, wood);
            for (const auto &piece : wood)
                for (const auto &vertex : piece.mesh->mesh().vertices)
                    lowest = std::min(lowest, kinetra::to_world(piece.pose, vertex.position).z);
        }
        CHECK(shown.ride.rider.state().tricks.last.kind == trick);
        CHECK(lowest > -0.01f);
    }
}

TEST_CASE("A trick cut short by the ground never draws the board through it, with a fall and without") {
    const SkateboardModel model;
    int fell = 0, rolled_on = 0;
    for (const auto trick : turning)
        for (const float speed : {4.f, -4.f})
            for (int early = 2; early <= 36; early += 2) {
                CAPTURE(name({trick, speed < 0}));
                CAPTURE(early);
                Shown fall(0.6f, speed);
                int until_landing = 0;
                for (; fall.ride.rider.airborne(); ++until_landing)
                    fall.tick({});
                Shown shown(0.6f, speed);
                float lowest = 1, plain = 1, most_turned = 0;
                bool started = false;
                for (int tick = 0; tick < until_landing + 30; ++tick) {
                    shown.tick(tick < until_landing - early ? RideControls{} : asking(trick));
                    started = started || shown.ride.rider.state().tricks.now.kind == trick;
                    most_turned = std::max(most_turned, 1 - std::abs(shown.turned().w));
                    if (!shown.asked)
                        CHECK(kinetra::length(shown.board().pose.position - shown.plain().pose.position) <
                              0.001f);
                    if (shown.ride.rider.state().stance == Stance::fallen && tick > until_landing + 12)
                        break;
                    for (const float share : {0.5f, 1.f}) {
                        const auto low = [&](const SeenBoard &board) {
                            Pieces wood;
                            model.show(board, 1, wood);
                            float least = 1;
                            for (const auto &piece : wood)
                                for (const auto &vertex : piece.mesh->mesh().vertices)
                                    least = std::min(least, kinetra::to_world(piece.pose, vertex.position).z);
                            return least;
                        };
                        const auto flat = shown.motion.seen(share);
                        plain = std::min(plain, low(flat));
                        lowest = std::min(lowest, low(shown.turn.shown(flat, share)));
                    }
                }
                CHECK(started);
                if (early >= 12)
                    CHECK(most_turned > 0.001f);
                CHECK(lowest > std::min(plain, 0.f) - 0.01f);
                (shown.ride.rider.state().falls > 0 ? fell : rolled_on) += 1;
            }
    CHECK(fell > 0);
    CHECK(rolled_on > 0);
}

TEST_CASE("The drawn board turns without a jump, from one tick to the next and between them") {
    const auto apart = [](const SeenBoard &one, const SeenBoard &other) {
        constexpr Vec3 side{0, 0.1f, 0};
        return kinetra::length(kinetra::rotated(side, one.pose.rotation) -
                               kinetra::rotated(side, other.pose.rotation));
    };
    for (const auto trick : turning) {
        CAPTURE(static_cast<int>(trick));
        Shown shown(1.2f, 4);
        auto before = shown.board();
        float turned = 0;
        for (int tick = 0; tick < 120; ++tick) {
            CAPTURE(tick);
            shown.tick(tick < 60 ? asking(trick) : RideControls{});
            const auto from = shown.turn.shown(shown.plain(), 0), to = shown.board();
            if (shown.ride.rider.state().tricks.now.kind != Trick::none) {
                CHECK(apart(from, before) < 0.02f);
                CHECK(apart(from, to) < 0.05f);
                turned += apart(from, to);
            }
            before = to;
        }
        CHECK(turned > 0.2f);
        CHECK(shown.ride.rider.state().tricks.landed == 1);
        CHECK(shown.board().pose == shown.plain().pose);
    }
}

TEST_CASE("The height under the board is asked for only while a trick turns it") {
    const auto tricks_at = [](Trick kind, float share) {
        TrickState tricks;
        tricks.now = {kind, false};
        tricks.seconds = share * feel::flip_seconds;
        return tricks;
    };
    int asked = 0;
    const auto count = [&](BoardTurn &turn, const TrickState &tricks, float clearance) {
        const int before = asked;
        turn.ticked(tricks, [&] {
            ++asked;
            return clearance;
        });
        return asked - before;
    };
    BoardTurn turn;
    CHECK(count(turn, {}, 0) == 0);
    CHECK(count(turn, tricks_at(Trick::grab, 0.5f), 0) == 0);
    for (const auto trick : turning) {
        CAPTURE(static_cast<int>(trick));
        CHECK(count(turn, tricks_at(trick, 0.3f), 1) == 1);
        CHECK(count(turn, tricks_at(trick, 1), 0) == 0);
        CHECK(count(turn, {}, 0) == 0);
        CHECK(count(turn, tricks_at(trick, 0.3f), 1) == 1);
        int turning_out = 0;
        while (count(turn, {}, 0) > 0)
            REQUIRE(++turning_out < 60);
        CHECK(turning_out > 0);
        CHECK(count(turn, {}, 0) == 0);
        CHECK(turn.shown({}, 1).pose == SeenBoard{}.pose);
    }
}

TEST_CASE("A trick that is done draws the same board whatever lies under it") {
    for (const auto trick : turning) {
        CAPTURE(name({trick, false}));
        for (const float height : {0.6f, 1.5f}) {
            Shown shown(height, 4);
            int done = 0;
            for (int tick = 0; tick < 150; ++tick) {
                shown.tick(asking(trick));
                const auto &tricks = shown.ride.rider.state().tricks;
                if (tricks.now.kind == trick && tricks.share() >= 1 - feel::catch_help) {
                    ++done;
                    CHECK_FALSE(shown.asked);
                    CHECK(kinetra::length(shown.board().pose.position - shown.plain().pose.position) <
                          0.001f);
                } else if (tricks.now.kind == trick) {
                    CHECK(shown.asked);
                }
            }
            CHECK((done > 0 || height < 1));
        }
    }
}

TEST_CASE("Rolling, a pop, a grab, a grind and a fall without a flip never ask for the height") {
    auto lasting = rail(PartKind::square_rail);
    lasting.sizes[Size::length] = 12;
    Ride ride({ground(), lasting});
    BoardTurn turn;
    int asked = 0;
    const auto go = [&](float seconds, const RideControls &controls, const auto &seen) {
        int found = 0;
        for (long i = std::lround(seconds * static_cast<float>(feel::ticks_per_second)); i > 0; --i) {
            ride.go(feel::tick_seconds, controls);
            turn.ticked(ride.rider.state().tricks, [&] {
                ++asked;
                return 0.f;
            });
            found += seen();
        }
        return found;
    };
    const auto flying = [&] { return ride.rider.airborne(); };
    const auto grabbing = [&] { return ride.rider.state().tricks.now.kind == Trick::grab; };
    const auto grinding = [&] { return ride.rider.grinding(); };
    const auto lying = [&] { return ride.rider.state().stance == Stance::fallen; };

    fly_at(ride, {-20, 5, 0.1f}, {1, 0}, 4);
    go(0.5f, {}, flying);
    go(0.3f, {.pop = true}, flying);
    CHECK(go(0.6f, {}, flying) > 0);
    fly_at(ride, {-10, 5, 1.2f}, {1, 0}, 4);
    CHECK(go(0.3f, {.direction = {0, 1}, .trick = true}, grabbing) > 0);
    go(1, {}, flying);
    fly_at(ride, {-5, 0, rail_top + 0.1f}, {1, 0}, 4);
    CHECK(go(1, {}, grinding) > 0);
    auto state = ride.rider.state();
    state.board = kinetra::rolling_state_at(
        {{0, 10, 1}, kinetra::rotation_about({1, 0, 0}, kinetra::half_turn)}, {0, 0, feel::stand});
    state.air_seconds = 0.2f;
    state.tricks = {};
    ride.rider.state(state);
    CHECK(go(1, {}, lying) > 0);
    CHECK(asked == 0);
}

TEST_CASE("A turn that is put away asks nothing more, and one that goes over in a grab is turned out first") {
    for (const auto trick : turning) {
        CAPTURE(name({trick, false}));
        int asked = 0;
        const auto near_the_ground = [&] {
            ++asked;
            return 0.1f;
        };
        BoardTurn turn;
        turn.ticked(turning_at(trick, 0.3f), near_the_ground);
        REQUIRE(asked == 1);
        turn.put();
        turn.ticked({}, near_the_ground);
        CHECK(asked == 1);
        for (const float share : {0.f, 1.f})
            CHECK(turn.shown({}, share).pose == SeenBoard{}.pose);

        turn.ticked(turning_at(trick, 0.3f), near_the_ground);
        turn.ticked(turning_at(Trick::grab, 0.1f), near_the_ground);
        CHECK(asked == 3);
        CHECK_FALSE(turn.shown({}, 1).pose == SeenBoard{}.pose);
        for (int tick = 0; tick < feel::ticks_per_second / 4; ++tick)
            turn.ticked(turning_at(Trick::grab, 0.5f), near_the_ground);
        const int until_whole = asked;
        turn.ticked(turning_at(Trick::grab, 0.5f), near_the_ground);
        CHECK(asked == until_whole);
        CHECK(turn.shown({}, 1).pose == SeenBoard{}.pose);
    }
}

TEST_CASE("The turning board stays above the height it was told, in the trick and while turned out") {
    const SkateboardModel model;
    const auto low = [&](const SeenBoard &board) {
        Pieces wood;
        model.show(board, 1, wood);
        return lowest_of(wood);
    };
    const float flat = low({});
    for (const auto trick : turning)
        for (const bool backwards : {false, true})
            for (const float height : {0.f, 0.02f, 0.05f, 0.1f}) {
                CAPTURE(name({trick, backwards}));
                CAPTURE(height);
                BoardTurn turn, free;
                const auto told = [&] { return height; };
                float freest = flat;
                const auto look = [&](const TrickState &tricks) {
                    turn.ticked(tricks, told);
                    free.ticked(tricks);
                    freest = std::min(freest, low(free.shown({}, 1)));
                    CHECK(low(turn.shown({}, 1)) > flat - height - 0.01f);
                };
                for (int step = 1; step <= 12; ++step)
                    look(turning_at(trick, static_cast<float>(step) / 24, backwards));
                for (int tick = 0; tick < 12; ++tick)
                    look({});
                CHECK(freest < flat - 0.04f);
            }
}
