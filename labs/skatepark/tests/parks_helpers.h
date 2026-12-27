#pragma once

#include "kinetra_lab/scene_file.h"
#include "kinetra_lab/storage.h"
#include "skatepark/park_file.h"
#include "skatepark/unsaved_park.h"

#include <cstddef>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace skatepark::testing {

inline Part block(kinetra::Vec2 place, float side = 4) {
    return {.kind = PartKind::platform,
            .place = place,
            .sizes = {{Size::length, side}, {Size::width, side}, {Size::height, 1}}};
}

inline Park field(int blocks = 0) {
    Park park{{.kind = PartKind::ground,
               .surface = Surface::asphalt,
               .sizes = {{Size::length, 40}, {Size::width, 40}}}};
    for (int each = 0; each < blocks; ++each)
        park.push_back(block({static_cast<float>(6 * each) - 10, 12}));
    return park;
}

inline constexpr Spot field_start{.place = {-9, 0}, .turn = 0};

inline KeptPark kept_field(std::string name, int blocks = 0) {
    return {std::move(name), field(blocks), field_start};
}

inline std::string deeply_nested(std::string_view field) {
    constexpr std::size_t deep = 1'000'000;
    const std::string nested = std::string(deep, '[') + std::string(deep, ']');
    return field == "format"
               ? "{\"format\": " + nested + "}"
               : "{\"format\": \"" + std::string(park_format) + "\", \"version\": " + nested + "}";
}

inline std::string newer_park(std::string_view name) {
    return kinetra_lab::encode_scene(park_format, park_version + 1, name, "", {{"parts", "unknown"}});
}

inline const std::string hidden_floor_told =
    "This park cannot be ridden: ground lies under the grass of the terrain (parts 2 and 1)";

inline std::string file_with_a_hidden_floor(std::string name) {
    const Park park{{.kind = PartKind::terrain,
                     .surface = Surface::grass,
                     .grid = {.across = {-15, 15}, .along = {-15, 15}, .heights = {0, 1, 0, 1}}},
                    {.kind = PartKind::ground,
                     .surface = Surface::asphalt,
                     .place = {25, 0},
                     .sizes = {{Size::length, 9}, {Size::width, 9}}}};
    return write_built_park({std::move(name), park, {.place = {25, 0}, .turn = 0}}).text;
}

inline std::string copy_with_a_hidden_floor() {
    return kinetra_lab::encode_scene(unsaved_format, unsaved_version, "Hill", "",
                                     {{"entry", ""}, {"park", file_with_a_hidden_floor("Hill")}});
}

class MoodyStore final : public kinetra_lab::Store {
  public:
    enum class Mood { fine, full, refuses_writing, refuses_removing, refuses_listing, refuses_reading };
    void feels(Mood mood) { mood_ = mood; }

  private:
    std::optional<std::string> load(const std::string &name) const override {
        if (mood_ == Mood::refuses_reading)
            throw std::runtime_error("another program holds the file");
        return inner_.read(name);
    }
    bool save(const std::string &name, std::string_view text) override {
        if (mood_ == Mood::refuses_writing)
            throw std::runtime_error("the disk is read-only");
        return mood_ != Mood::full && inner_.write(name, text);
    }
    void erase(const std::string &name) override {
        if (mood_ == Mood::refuses_removing)
            throw std::runtime_error("the disk is read-only");
        inner_.remove(name);
    }
    std::vector<kinetra_lab::StoreEntry> list() const override {
        if (mood_ == Mood::refuses_listing)
            throw std::runtime_error("the folder is locked");
        return inner_.entries();
    }

    kinetra_lab::MemoryStore inner_;
    Mood mood_{};
};

}
