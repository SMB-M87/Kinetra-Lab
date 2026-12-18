#pragma once
// The end of a Dotio round on screen (SMB-M87/Kinetra-Lab#476): the slow-down after the death,
// and the card that kinetra::ui::end_screen() draws from a RoundEnd. Headless: the session
// (session.cpp) runs them, tests read them without a window.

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

/// Real seconds over which the run slows to a stop after the death (the user's choice, 1.0 s),
/// and how long the picture then stands still before the card fades in.
inline constexpr double end_slowdown_seconds = 1.0;
inline constexpr double end_hold_seconds = 0.3;
/// Seconds after the card shows during which no input continues: a player who died while
/// firing does not skip the card unseen.
inline constexpr double end_lock_seconds = 0.5;
/// The explain card of the end screen (labs/dotio/docs/cards.md).
inline constexpr std::string_view end_screen_card = "dotio.hud.end_screen";

/// What the session adds to RoundEnd::counts(): whether, at any moment of the round, time ran
/// slower than real time (a slower speed or a lower UPS) or a single tick was stepped. Pausing
/// is allowed.
struct RoundTime {
    bool slowed{};
    bool stepped{};
};

/// What the card shows of the record (#476 step 3): the record of the round's difficulty as it
/// was before the round, whether the round became the new record, and whether a changed book
/// could not be saved (no room, a newer build's book).
struct RecordShown {
    std::optional<Record> before;
    bool new_record{};
    bool save_failed{};
};

/// The slow-down after a death: end_slowdown_seconds then end_hold_seconds, or in calm mode a
/// freeze at once followed by the same hold.
kinetra::Slowdown end_slowdown(bool calm);
/// A fresh state for the card when it shows: the lock of end_lock_seconds, and no fade in calm
/// mode.
kinetra::ui::EndScreenState end_screen_state(bool calm);

/// The side the hit came from, in legacy coordinates (+Y down) as RoundEnd::from holds it:
/// `the left`, `the right`, `above` or `below` by its larger component; empty for zero.
std::string hit_side(kinetra::Vec2 from);
/// `m:ss` for whole seconds, rounded down; negative and non-finite read as zero, and the time is
/// capped at 100 000 hours.
std::string survival_time(float seconds);
/// Why the round does not count for the record, one line each, in a fixed order: INVULNERABLE,
/// a changed balance, a slower speed, a single step. Empty when it counts.
std::vector<std::string> not_counted_reasons(const RoundEnd &end, RoundTime time);
/// Whether the round of `end` counts for the record: RoundEnd::counts() and the session's
/// `time` neither slowed nor stepped.
bool counts(const RoundEnd &end, RoundTime time);
/// The seed entry of the end screen (#477): the most digits a seed has (4294967295), which the
/// field takes, the label of its figure, the line under it, and the line that replaces it when
/// an entry is refused.
inline constexpr std::size_t seed_digits = 10;
inline constexpr std::string_view seed_label = "SEED";
inline constexpr std::string_view seed_tip = "Same seed, same maze. Empty or NEW: a new maze.";
inline constexpr std::string_view seed_refusal = "Not a seed: a whole number from 0 to 4294967295.";

/// What a typed seed asks for: a random seed (an empty entry, spaces only), that seed, or
/// nothing because it is no seed.
struct SeedEntry {
    enum class Kind { random, seed, refused };
    Kind kind{Kind::random};
    /// The seed for Kind::seed, zero otherwise.
    std::uint32_t seed{};
};
/// Reads `text` as a seed entry: spaces around it ignored, empty is Kind::random, one to
/// seed_digits decimal digits up to 4294967295 (leading zeros allowed) are Kind::seed, and
/// anything else (a sign, a letter, a space inside, a larger number, more digits) is
/// Kind::refused.
SeedEntry parse_seed_entry(std::string_view text);
/// The section of `screen` that shows the seed: the figures whose only figure is seed_label;
/// nothing when it shows none.
std::optional<std::size_t> seed_section(const kinetra::ui::EndScreen &screen);
/// Shows on `screen` whether the last entry was refused: seed_refusal in the bad-news color under
/// the seed, or seed_tip again. Does nothing to a screen without a seed.
void show_seed_refused(kinetra::ui::EndScreen &screen, bool refused);

/// Where the session draws the seed field and NEW on `screen` over `area` in `frame`: `row`
/// over the value of the seed's figure, under its label; `field` its left part, as wide as
/// seed_digits digits where the card allows, and `fresh` (NEW) right after it. Nothing when `screen` shows no
/// seed or the card left no room for the row (the card's own figure shows the seed then).
struct SeedEntryLayout {
    kinetra::ui::Rect row, field, fresh;
};
std::optional<SeedEntryLayout> seed_entry_layout(const kinetra::ui::Frame &frame, kinetra::ui::Rect area,
                                                 const kinetra::ui::EndScreen &screen);

/// The end screen's second way on (#1056): LAUNCHER, back to the launcher's front page. The
/// settings panel takes no input while the card shows, so the card itself offers the ways on:
/// PLAY AGAIN (the card's action), NEW and LAUNCHER (also Escape, once the lock is over and the
/// seed field is not being edited).
inline constexpr std::string_view launcher_label = "LAUNCHER";
/// Where the session draws LAUNCHER on `screen` over `area` in `frame`: in the action's row, left
/// of PLAY AGAIN, within the card's padding, as high as the action and as wide as its label
/// needs or the room left of the action allows.
kinetra::ui::Rect launcher_layout(const kinetra::ui::Frame &frame, kinetra::ui::Rect area,
                                  const kinetra::ui::EndScreen &screen);

/// The card for `end`: the cause with its side, the figures (time survived, kills, highest
/// bullet speed, difficulty), each but the difficulty compared with `record.before` when there
/// is one (`39 s short of 4:21`, `+11 s`, `record 61`), the badge NEW RECORD for a new record,
/// the health of the last 5 seconds, the world's `seed` with seed_tip under it when given (the
/// session draws its field over the value), the reasons the round does not count, if any, and a
/// note when the record could not be saved.
kinetra::ui::EndScreen end_screen_of(const RoundEnd &end, RoundTime time, const RecordShown &record = {},
                                     std::optional<std::uint32_t> seed = {});

} // namespace dotio
