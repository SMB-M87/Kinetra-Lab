#include "skatepark/frame_room.h"

#include "skatepark/watch_look.h"

#include <algorithm>

namespace skatepark {

FrameRoom room_for(const FrameLoad &load, std::size_t wanted) {
    const auto fits = [&load](const FrameRoom &room) {
        const std::size_t around = room.surroundings ? load.surroundings : 0;
        return load.park + around + room.riders * load.rider <= look::most_triangles;
    };
    for (std::size_t riders = wanted;;) {
        for (const bool surroundings : {true, false})
            if (const FrameRoom room{riders, surroundings}; fits(room))
                return room;
        const auto fewer = std::ranges::find_if(look::rider_choices,
                                                [riders](std::size_t choice) { return choice < riders; });
        if (fewer == look::rider_choices.end())
            return {riders, false};
        riders = *fewer;
    }
}

FrameRoom room_to_grow(const FrameLoad &load, std::size_t first) {
    const auto opens = room_for(load, first);
    for (const auto choice : look::rider_choices)
        if (const auto room = room_for(load, choice);
            room.surroundings == opens.surroundings && room.riders >= opens.riders)
            return room;
    return opens;
}

}
