#pragma once

#include <cstddef>

namespace skatepark {

struct FrameLoad {
    std::size_t park{}, surroundings{}, rider{};
};

struct FrameRoom {
    std::size_t riders{};
    bool surroundings{};
    friend bool operator==(const FrameRoom &, const FrameRoom &) = default;
};

FrameRoom room_for(const FrameLoad &load, std::size_t wanted);
FrameRoom room_to_grow(const FrameLoad &load, std::size_t first);

}
