#include "dotio/ghost.h"

#include <algorithm>
#include <iterator>
#include <utility>

namespace dotio {

void Ghost::begin(OpenedReplay replay) {
    hide();
    player_ = std::make_unique<ReplayPlayer>(std::move(replay), ReplaySnapshots::none);
    samples_.clear();
    sample(player_->tick(), player_->shown().moving_positions());
    radius_ = player_->shown().simulation().get_player().body.radius;
    seen_ = 0;
    shown_tick_ = 0;
    kills_before_ = 0;
    stopped_ = false;
}

void Ghost::start(OpenedReplay replay) {
    best_seconds_ =
        static_cast<float>(double(replay.last_tick - replay.first_tick) * Application::tick_seconds);
    begin(std::move(replay));
}

void Ghost::clear() {
    hide();
    player_.reset();
    samples_.clear();
}

void Ghost::hide() {
    shown_ = false;
    bolts_.clear();
    trail_.clear();
}

void Ghost::sample(std::uint64_t tick, const std::vector<std::optional<kinetra::Vec2>> &moving) {
    if (moving.empty() || (!samples_.empty() && samples_.back().tick >= tick))
        return;
    const auto bolts = std::min(player_->shown().simulation().get_bolts().get_size(), moving.size() - 1);
    Sample taken{tick, {moving.front()}};
    taken.places.insert(taken.places.end(), std::prev(moving.end(), static_cast<std::ptrdiff_t>(bolts)),
                        moving.end());
    samples_.push_back(std::move(taken));
}

void Ghost::run_to(std::uint64_t tick, std::uint64_t frames) {
    for (std::uint64_t ran = 0; ran < frames && player_->tick() < tick && !player_->finished(); ++ran) {
        const auto before = player_->tick();
        kills_before_ = player_->shown().simulation().round_kills();
        player_->step();
        const auto now = player_->tick();
        if (now == before)
            continue;
        sample(now - 1, player_->shown().before_tick());
        sample(now, player_->shown().after_tick());
        while (samples_.size() > 2 && samples_[1].tick + 1 <= std::min(tick, now))
            samples_.erase(samples_.begin());
    }
}

void Ghost::place_at(double tick) {
    const auto next =
        std::ranges::find_if(samples_, [tick](const Sample &sample) { return double(sample.tick) >= tick; });
    const auto &to = next == samples_.end() ? samples_.back() : *next;
    const auto &from = next == samples_.end() || next == samples_.begin() ? to : *std::prev(next);
    const auto span = double(to.tick - from.tick);
    const auto blend = span > 0 ? static_cast<float>((tick - double(from.tick)) / span) : 1.f;
    const auto between = [blend](const std::optional<kinetra::Vec2> &was,
                                 const std::optional<kinetra::Vec2> &is) -> std::optional<kinetra::Vec2> {
        if (!was || !is)
            return is;
        return kinetra::lerp(*was, *is, blend);
    };
    bolts_.clear();
    for (std::size_t i = 0; i < to.places.size(); ++i)
        if (const auto place = between(from.places[i], to.places[i])) {
            if (i == 0)
                position_ = *place;
            else
                bolts_.push_back(*place);
        }
}

void Ghost::follow(Application &live) {
    if (!player_)
        return;
    const auto tick = live.ticks_total();
    if (tick < seen_)
        begin(player_->replay());
    const auto live_ran = shown_ ? tick - seen_ : 0;
    seen_ = tick;
    if (stopped_)
        return;
    run_to(tick, std::max(most_frames, live_ran));
    const bool behind = player_->tick() < tick;
    if (player_->divergence() || (player_->finished() && behind)) {
        stopped_ = true;
        return hide();
    }
    if (behind)
        return hide();
    shown_ = true;
    shown_tick_ = std::max(shown_tick_, double(tick) - 1 + live.interpolation());
    place_at(shown_tick_);
    trail_.add(shown_tick_ * Application::tick_seconds, position_);
    const int best_kills =
        player_->tick() > tick ? kills_before_ : player_->shown().simulation().round_kills();
    kills_ahead_ = live.simulation().round_kills() - best_kills;
}

}
