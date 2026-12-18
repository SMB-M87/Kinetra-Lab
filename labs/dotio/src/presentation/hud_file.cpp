#include "dotio/presentation/hud_file.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <exception>
#include <stdexcept>
#include <string>

namespace dotio {
namespace {

namespace ui = kinetra::ui;

/// The anchors' names in the file, in ui::Anchor's order.
constexpr std::array<const char *, ui::anchor_count> anchor_keys{
    "top_left", "top", "top_right", "left", "center", "right", "bottom_left", "bottom", "bottom_right"};

void check_opacity(float opacity) {
    if (!(opacity >= least_hud_opacity && opacity <= 1))
        throw std::invalid_argument("A HUD element's opacity lies between 0.3 and 1");
}

nlohmann::json place_data(const HudPlace &place) {
    check_opacity(place.opacity);
    nlohmann::json data{{"opacity", place.opacity}};
    if (place.placement) {
        data["anchor"] = anchor_keys[static_cast<std::size_t>(place.placement->anchor)];
        data["offset"] = {place.placement->offset.x, place.placement->offset.y};
    }
    return data;
}

nlohmann::json hud_data(const HudPlaces &places) {
    auto map = place_data(places.map);
    map["minimized"] = places.map_minimized;
    return {{"map", std::move(map)}, {"bars", place_data(places.bars)}};
}

/// The place in `data`, an object; throws std::invalid_argument for what it does not know.
HudPlace place_from(const nlohmann::json &data) {
    if (!data.is_object())
        throw std::invalid_argument("A HUD element's place is an object");
    HudPlace place;
    if (const auto found = data.find("opacity"); found != data.end()) {
        if (!found->is_number())
            throw std::invalid_argument("A HUD element's opacity is a number");
        place.opacity = found->get<float>();
        check_opacity(place.opacity);
    }
    const auto anchor = data.find("anchor");
    const auto offset = data.find("offset");
    if ((anchor == data.end()) != (offset == data.end()))
        throw std::invalid_argument("A moved HUD element has an anchor and an offset");
    if (anchor == data.end())
        return place;
    if (!anchor->is_string())
        throw std::invalid_argument("A HUD element's anchor is a name");
    std::size_t index = 0;
    while (index < anchor_keys.size() && anchor->get<std::string>() != anchor_keys[index])
        ++index;
    if (index == anchor_keys.size())
        throw std::invalid_argument("Unknown HUD anchor");
    if (!offset->is_array() || offset->size() != 2 || !(*offset)[0].is_number() || !(*offset)[1].is_number())
        throw std::invalid_argument("A HUD element's offset is [x, y]");
    const kinetra::Vec2 at{(*offset)[0].get<float>(), (*offset)[1].get<float>()};
    if (!std::isfinite(at.x) || !std::isfinite(at.y))
        throw std::invalid_argument("A HUD element's offset is finite");
    place.placement = ui::Placement{static_cast<ui::Anchor>(index), at};
    return place;
}

/// The saved places, and whether the file did not decode.
struct Loaded {
    HudPlaces places;
    bool unreadable{};
};

Loaded load(kinetra_lab::Store &store) {
    const auto result = hud_format().read(store, hud_entry, nlohmann::json::object());
    if (result.status == kinetra_lab::Document::Read::unreadable)
        return {{}, true};
    try {
        if (!result.data.is_object())
            throw std::invalid_argument("Dotio's HUD places are an object");
        HudPlaces places;
        if (const auto map = result.data.find("map"); map != result.data.end()) {
            places.map = place_from(*map);
            if (const auto minimized = map->find("minimized"); minimized != map->end()) {
                if (!minimized->is_boolean())
                    throw std::invalid_argument("Whether the map is minimized is true or false");
                places.map_minimized = minimized->get<bool>();
            }
        }
        if (const auto bars = result.data.find("bars"); bars != result.data.end())
            places.bars = place_from(*bars);
        return {places, false};
    } catch (const std::exception &) {
        // Without room for the copy the entry stays where it is; save_hud then keeps it.
        (void)kinetra_lab::Document::set_aside(store, hud_entry);
        return {{}, true};
    }
}

} // namespace

const kinetra_lab::Document &hud_format() {
    static const kinetra_lab::Document format("dotio.hud");
    return format;
}

HudPlaces saved_hud(kinetra_lab::Store &store, kinetra_lab::SavedSet which) {
    if (!which.has(kinetra_lab::SavedSetting::dotio_hud))
        return {};
    return load(store).places;
}

bool save_hud(kinetra_lab::Store &store, const HudPlaces &places, kinetra_lab::SavedSet which) {
    const auto data = hud_data(places);
    if (!which.has(kinetra_lab::SavedSetting::dotio_hud))
        return false;
    const auto loaded = load(store);
    // An absent file reads as the automatic places, which need no file either.
    if (loaded.places == places && !loaded.unreadable)
        return false;
    // A file that does not decode is set aside first; one the store had no room to set aside
    // is still there, and is never written over. Document::write keeps a newer build's file.
    if (loaded.unreadable && store.read(hud_entry))
        return false;
    return hud_format().write(store, hud_entry, data);
}

} // namespace dotio
