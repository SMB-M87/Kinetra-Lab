#pragma once

#include "build_helpers.h"

#include "skatepark/builder.h"
#include "skatepark/park.h"
#include "skatepark/park_file.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <cstddef>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

namespace skatepark::testing {

class Site {
  public:
    Site() = default;
    explicit Site(Park park) : builder_(std::move(park)) {}

    Site &floor(int across, int along, kinetra::Vec2 middle = {}) {
        constexpr float tile = 10;
        for (int x = 0; x < across; ++x)
            for (int y = 0; y < along; ++y)
                put(PartKind::ground, middle.x + tile * (static_cast<float>(x) - half(across - 1)),
                    middle.y + tile * (static_cast<float>(y) - half(along - 1)));
        return *this;
    }
    Site &put(PartKind kind, float x, float y, int turn = 0) {
        CAPTURE(std::string(name(kind)));
        CAPTURE(x);
        CAPTURE(y);
        const auto attempt = builder_.place(part(kind, x, y, turn));
        CHECK_MESSAGE(attempt.allowed(), attempt.refusal);
        return *this;
    }
    Site &fill(std::initializer_list<PartKind> kinds, float reach, float apart, std::size_t most) {
        std::size_t turn = 0;
        for (float y = -reach; y <= reach; y += apart)
            for (float x = -reach; x <= reach; x += apart) {
                if (builder_.park().size() >= most)
                    return *this;
                const auto kind = *(kinds.begin() + turn % kinds.size());
                builder_.place(part(kind, x, y, static_cast<int>(turn * 3 % turns)));
                ++turn;
            }
        return *this;
    }
    Site &remove(PartKind kind) {
        const auto &park = builder_.park();
        const auto found = std::ranges::find(park, kind, &Part::kind);
        REQUIRE(found != park.end());
        builder_.remove(static_cast<std::size_t>(found - park.begin()));
        return *this;
    }
    KeptPark named(std::string name, kinetra::Vec2 start, int turn = 0) const {
        return {std::move(name), builder_.park(), {.place = start, .turn = turn}};
    }

  private:
    static float half(int count) { return static_cast<float>(count) / 2; }
    static Part part(PartKind kind, float x, float y, int turn) {
        auto part = offered(kind);
        part.place = on_grid({x, y});
        part.turn = turn;
        return part;
    }

    Builder builder_;
};

inline std::vector<KeptPark> built_parks() {
    using enum PartKind;
    std::vector<KeptPark> parks;
    parks.push_back(Site().floor(2, 2).put(kicker, -4, 0).put(ledge, 5, 5).named("Yard", {-8, -8}));
    parks.push_back(Site()
                        .floor(8, 1)
                        .put(kicker, -26, 0)
                        .put(pad, -16, 1)
                        .put(round_rail, -6, -1)
                        .put(ledge, 4, 1)
                        .put(funbox, 15, 0)
                        .put(kicker, 28, 0, 4)
                        .named("Long line", {-36, 0}));
    parks.push_back(Site()
                        .floor(4, 3)
                        .put(platform, 0, 0)
                        .put(stairs, 3, 0)
                        .put(down_rail, 3, 1)
                        .put(bank, -3, 0, 4)
                        .put(ledge, 10, 8)
                        .put(ledge, 10, -8)
                        .put(pad, -12, 8)
                        .put(square_rail, -12, -8)
                        .named("Plaza", {-17, 0}));
    parks.push_back(Site()
                        .floor(4, 4)
                        .put(quarter, 17, 0)
                        .put(quarter, 17, 6)
                        .put(quarter, -17, 0, 4)
                        .put(quarter, -17, -6, 4)
                        .put(quarter, 0, 17, 2)
                        .put(quarter, 0, -17, 6)
                        .put(speed_bump, 0, 0)
                        .put(speed_bump, 6, 6, 2)
                        .named("Quarters all around", {-10, 10}));
    parks.push_back(Site()
                        .floor(3, 3)
                        .put(kicker, -8, -8, 1)
                        .put(kicker, 8, 8, 5)
                        .put(ledge, -7, 7, 3)
                        .put(round_rail, 7, -7, 3)
                        .put(pad, 0, 0, 1)
                        .put(bank, 11, 0, 1)
                        .named("Everything aslant", {0, -11}));
    parks.push_back(Site()
                        .floor(2, 2, {-15, 0})
                        .floor(2, 2, {15, 0})
                        .put(kicker, -15, 0)
                        .put(pad, -20, 5)
                        .put(funbox, 15, 0)
                        .put(ledge, 21, 7)
                        .named("Two yards", {-22, -7}));
    parks.push_back(Site()
                        .floor(4, 4)
                        .put(bowl, 0, 0)
                        .put(quarter, 17, 10)
                        .put(ledge, -14, -12)
                        .named("Bowl", {-16, 12}));
    parks.push_back(Site(reference_park())
                        .remove(stairs)
                        .remove(ledge)
                        .remove(round_rail)
                        .named("Standard park with holes", reference_start().place, reference_start().turn));
    parks.push_back(Site()
                        .floor(6, 6)
                        .fill({kicker, quarter, ledge, bank, round_rail, pad, funbox, speed_bump}, 24, 6, 110)
                        .named("Crowded square", {-28.5f, -28.5f}));
    parks.push_back(Site()
                        .floor(6, 6)
                        .fill({quarter, pad, ledge, square_rail}, 27, 3.5f, most_parts)
                        .named("As big as it gets", {-29.5f, -29}));
    return parks;
}

}
