#include "dotio/presentation/feedback.h"
#include "dotio/moments.h"

#include <algorithm>
#include <limits>

namespace dotio {

Feedback::Feedback(std::uint32_t seed)
    : seed_(seed),
      shake_(seed, kinetra::feedback_playful.shake_offset, kinetra::feedback_playful.shake_fade_seconds) {
}

void Feedback::clear() {
    *this = Feedback(seed_);
}

void Feedback::ring(kinetra::Vec2 at, kinetra::Color color, float size) {
    auto &next = rings_[next_ring_];
    next_ring_ = (next_ring_ + 1) % rings_.size();
    next.at = at;
    next.color = color;
    next.size = size;
    next.pulse.trigger();
}

void Feedback::show(std::string_view text, double seconds) {
    text_ = text;
    text_left_ = seconds;
    pop_.start();
}

void Feedback::join_wave(Hunter hunter) {
    if (std::ranges::find(wave_, hunter) == wave_.end())
        wave_.push_back(hunter);
}

bool Feedback::wave_cleared(Simulation &simulation) {
    bool cleared = false;
    for (const auto &moment : simulation.moments()) {
        if (!moment.hunting || moment.kind == MomentKind::enemy_hit)
            continue;
        join_wave({moment.slot, moment.generation});
        if (moment.hunters_left > 0)
            continue;
        cleared = cleared || (moment.kind == MomentKind::kill && wave_.size() >= wave_enemies);
        wave_.clear();
    }
    bool hunted = false;
    std::size_t slot = 0;
    for (const auto &enemy : simulation.get_enemies()) {
        const Hunter hunter{slot++, enemy.generation()};
        if (!hunting(enemy))
            continue;
        hunted = true;
        join_wave(hunter);
    }
    if (!hunted)
        wave_.clear();
    return cleared;
}

void Feedback::advance(double elapsed, Simulation &simulation, const kinetra::ui::Motion &motion) {
    if (simulation.reset_count() != resets_) {
        clear();
        resets_ = simulation.reset_count();
    }
    shake_.advance(elapsed);
    flash_.advance(elapsed);
    swell_.advance(elapsed);
    pop_.advance(elapsed);
    for (auto &shown : rings_)
        shown.pulse.advance(elapsed);
    text_left_ -= std::max(elapsed, 0.0);
    if (pop_.started() && text_left_ <= 0) {
        pop_.stop();
        text_ = {};
    }
    gift_.pop.advance(elapsed);
    gift_.left -= std::max(elapsed, 0.0);
    if (gift_.left <= 0)
        gift_.pop.stop();
    cage_.pop.advance(elapsed);
    cage_.left -= std::max(elapsed, 0.0);
    if (cage_.left <= 0)
        cage_.pop.stop();
    const auto offset = simulation.world_offset();
    for (const auto &moment : simulation.moments()) {
        const auto at = moment.at + offset;
        switch (moment.kind) {
        case MomentKind::player_hit:
            shake_.add(kinetra::feedback_playful.shake_trauma);
            flash_.trigger(motion);
            break;
        case MomentKind::enemy_hit:
            ring(at, feedback_color::enemy_hit, moment.size);
            break;
        case MomentKind::kill:
            ring(at, moment.color, moment.size);
            break;
        case MomentKind::touch:
            ring(at, feedback_color::touch, moment.size);
            swell_.trigger();
            break;
        case MomentKind::gift:
            ring(at, moment.color, moment.size);
            gift_.at = at;
            if (!gift_.pop.started())
                gift_.taken = {};
            gift_.taken[static_cast<std::size_t>(moment.gift)] += moment.portions;
            gift_.left = gift_text_seconds;
            gift_.pop.start();
            break;
        case MomentKind::ally_freed:
            ring(at, moment.color, moment.size);
            break;
        case MomentKind::ally_fallen:
            ring(at, moment.color, moment.size);
            if (!simulation.round_over())
                show(ally_down_text, wave_text_seconds);
            break;
        case MomentKind::cage_closed:
            cage_.at = at;
            cage_.left = cage_text_seconds;
            if (!cage_.pop.started())
                cage_.pop.start();
            break;
        case MomentKind::hunter_called:
            break;
        case MomentKind::death:
            shake_.add(1);
            flash_.trigger(motion);
            show(round_text, std::numeric_limits<double>::infinity());
            break;
        }
    }
    if (simulation.round_over())
        wave_.clear();
    else if (wave_cleared(simulation))
        show(wave_text, wave_text_seconds);
}

}
