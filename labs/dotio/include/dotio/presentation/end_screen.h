#pragma once
// The end of a Dotio round on screen (SMB-M87/Kinetra-Lab#476): the slow-down after the death,
// and the card that kinetra::ui::end_screen() draws from a RoundEnd. Headless: the session
// (session.cpp) runs them, tests read them without a window.

#include "dotio/record.h"
#include "dotio/round.h"

#include <kinetra/runtime/ui/end_screen.h>
#include <kinetra/simulation/math.h>
#include <kinetra/view/slowdown.h>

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
/// The card for `end`: the cause with its side, the figures (time survived, kills, highest
/// bullet speed, difficulty), each but the difficulty compared with `record.before` when there
/// is one (`39 s short of 4:21`, `+11 s`, `record 61`), the badge NEW RECORD for a new record,
/// the health of the last 5 seconds, the reasons the round does not count, if any, and a note
/// when the record could not be saved.
kinetra::ui::EndScreen end_screen_of(const RoundEnd &end, RoundTime time, const RecordShown &record = {});

} // namespace dotio
