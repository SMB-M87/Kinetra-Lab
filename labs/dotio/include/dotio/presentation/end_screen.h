#pragma once

#include "dotio/record.h"
#include "dotio/round.h"

#include <kinetra/runtime/ui/end_screen.h>
#include <kinetra/simulation/math.h>
#include <kinetra/view/slowdown.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace dotio {

inline constexpr double end_slowdown_seconds = 1.0;
inline constexpr double end_hold_seconds = 0.3;
inline constexpr double end_lock_seconds = 0.5;
inline constexpr std::string_view end_screen_card = "dotio.hud.end_screen";

struct RoundTime {
    bool slowed{};
    bool stepped{};
};

struct RecordShown {
    std::optional<Record> before;
    bool new_record{};
    bool save_failed{};
};

kinetra::Slowdown end_slowdown(bool calm);
kinetra::ui::EndScreenState end_screen_state(bool calm);

std::string hit_side(kinetra::Vec2 from);
std::string survival_time(float seconds);
std::vector<std::string> not_counted_reasons(const RoundEnd &end, RoundTime time);
bool counts(const RoundEnd &end, RoundTime time);
inline constexpr std::size_t seed_digits = 10;
inline constexpr std::string_view seed_label = "SEED";
inline constexpr std::string_view seed_tip = "Same seed, same maze. Empty or NEW: a new maze.";
inline constexpr std::string_view seed_refusal = "Not a seed: a whole number from 0 to 4294967295.";

struct SeedEntry {
    enum class Kind { random, seed, refused };
    Kind kind{Kind::random};
    std::uint32_t seed{};
};
SeedEntry parse_seed_entry(std::string_view text);
std::optional<std::size_t> seed_section(const kinetra::ui::EndScreen &screen);
void show_seed_refused(kinetra::ui::EndScreen &screen, bool refused);

struct SeedEntryLayout {
    kinetra::ui::Rect row, field, fresh;
};
std::optional<SeedEntryLayout> seed_entry_layout(const kinetra::ui::Frame &frame, kinetra::ui::Rect area,
                                                 const kinetra::ui::EndScreen &screen);

inline constexpr std::string_view launcher_label = "LAUNCHER";
kinetra::ui::Rect launcher_layout(const kinetra::ui::Frame &frame, kinetra::ui::Rect area,
                                  const kinetra::ui::EndScreen &screen);

kinetra::ui::EndScreen end_screen_of(const RoundEnd &end, RoundTime time, const RecordShown &record = {},
                                     std::optional<std::uint32_t> seed = {});

}
