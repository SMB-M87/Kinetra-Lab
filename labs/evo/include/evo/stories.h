#pragma once

#include "evo/world.h"

#include <kinetra/simulation/math.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace evo {

enum class StoryKind : std::uint8_t {
    camp_founded,
    craft_found,
    fire_lit,
    fire_out,
    built,
    camp_left,
    night_lit,
    night_dark,
    died_in_night,
    crossed,
    reached,
    store_built,
    caught,
    starved,
    old_age,
    newcomer,
    birth,
    count
};
inline constexpr auto story_kinds = static_cast<std::size_t>(StoryKind::count);

inline constexpr double story_memory_seconds = 300, story_fade_seconds = 10;
inline constexpr std::uint32_t many_children = 5;

StoryKind story_of(EventKind kind);
std::string_view story_name(StoryKind kind);
double drama_of(StoryKind kind);

struct Story {
    std::uint64_t tick{}, told_at{};
    StoryKind kind{StoryKind::birth};
    kinetra::Vec2 place;
    std::optional<std::uint32_t> subject, other;
    std::uint8_t tribe{};
    Role role{Role::grazer};
    std::optional<Craft> craft;
    std::optional<Region> region;
    std::uint32_t children{};
    bool first{}, named{}, guessed{};
    double score{};
    std::optional<std::uint32_t> second{};

    bool operator==(const Story &) const = default;
};

class Stories {
  public:
    void observe(const World &world, std::span<const std::uint32_t> named = {});
    std::span<const Story> recent() const { return recent_; }
    std::span<const Story> fresh() const { return recent().subspan(kept_); }
    double score(const Story &story, std::uint64_t tick) const;
    const Story *best(std::uint64_t tick) const;
    void clear() { *this = {}; }

    struct Seen {
        std::uint32_t id{};
        kinetra::Vec2 position;
        std::uint8_t tribe{};
        Role role{Role::grazer};
        std::uint32_t eaten{};
        std::uint8_t know_how{};
        bool stone_across{};
    };

  private:
    bool same_world(const World &world) const;
    void begin(const World &world);
    void remember(const World &world);
    void tell(Story story, std::span<const std::uint32_t> named);
    void pass_over(const Story &story);
    bool &told(const Story &story);

    static constexpr std::size_t variants = 8;
    std::vector<Story> recent_;
    std::size_t kept_{};
    std::array<std::array<bool, variants>, story_kinds> told_{};
    std::array<std::deque<std::uint64_t>, story_kinds> ticks_told_;
    std::vector<Seen> creatures_;
    std::vector<Camp> camps_;
    std::array<bool, newcomer_lines> arrived_{};
    std::size_t chronicle_read_{};
    Event last_event_;
    std::uint64_t hand_fires_{};
    std::uint32_t last_id_{}, seed_{};
    std::uint64_t tick_{}, memory_{}, fade_{};
    bool observed_{};
};

}
