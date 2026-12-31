#include "capture/scenes/film_takes.h"
#include "capture/stage.h"

#include <kinetra/view/motion.h>

#include <stdexcept>

namespace capture {
namespace {
using kinetra::Vec2;

constexpr Vec2 outside{1240, 1140}, leaves_to{700, 1160}, rests_at{1840, 330};

float share_of(int picture, int from, int to) {
    return kinetra::smoothstep(static_cast<float>(picture - from) / static_cast<float>(to - from));
}
}

Hand::Hand() : land_(lead_seconds, Dive::larger) {
    for (int tick = 0; tick < ticks_more; ++tick)
        land_.step();
    land_.dive_into(Dive::creature);
    pointer_ = outside;
}

double Hand::speed(int picture) {
    return slowest + (1 - slowest) * static_cast<double>(share_of(picture, slow_until, real_time_in));
}

Vec2 Hand::creature() const {
    return land_.in_the_picture(land_.shown_at(), land_.world().settings().creature_radius);
}

std::optional<Vec2> Hand::caller() const {
    const auto place = land_.caller_shown_at();
    if (!place)
        return std::nullopt;
    return land_.seen_at(*place, land_.world().settings().creature_radius);
}

Vec2 Hand::line(std::string_view card) const {
    const auto place = land_.on_hand(card);
    if (!place)
        throw std::logic_error("The film's hand is not open");
    return *place;
}

Vec2 Hand::way(int picture) const {
    const auto towards = [&](Vec2 to, int begin, int end) {
        return kinetra::lerp(left_from_, to, share_of(picture, begin, end));
    };
    if (picture <= opens)
        return towards(creature(), pointer_comes, points_at_it);
    if (picture <= takes_it)
        return towards(line("evo.hand.move"), opens + 4, on_move);
    if (picture <= puts_it_down)
        return towards(land_.in_the_picture(far_from_home), takes_it + 4, over_the_far_side);
    if (picture <= opens_again)
        return towards(land_.in_the_picture(beside_the_fire), puts_it_down + 4, back_at_the_camp);
    if (picture <= floods)
        return towards(line("evo.hand.flood"), opens_again + 4, on_flood);
    if (picture <= comes_back)
        return towards(leaves_to, floods + 8, gone);
    if (picture <= opens_kindly)
        return towards(land_.in_the_picture(land_.shown_at() + beside_it_by), comes_back, beside_it);
    if (picture <= feeds)
        return towards(line("evo.hand.food"), opens_kindly + 2, opens_kindly + 12);
    return towards(rests_at, feeds + 4, lets_it_eat);
}

WorldStaging Hand::seen_in(int picture) const {
    auto seen =
        land_.on_the_way_in(home_and_beyond, 1 - share_of(picture, moves_out, stands_still), how_deep);
    const float still_to_go = 1 - share_of(picture, turns_to_it, stands_near);
    const float nearer = kinetra::exp(-how_near * (1 - still_to_go));
    seen.middle = kinetra::lerp(seen.middle, across_the_river, (1 - nearer) / (1 - kinetra::exp(-how_near)));
    seen.world_high *= nearer;
    return seen;
}

void Hand::play(int picture) {
    const auto look = [&] {
        land_.look(seen_in(picture),
                   kinetra::lerp(Dive::larger, larger, share_of(picture, moves_out, stands_still)));
    };
    look();
    for (const int moment :
         {pointer_comes, opens, takes_it, puts_it_down, opens_again, floods, comes_back, opens_kindly, feeds})
        if (picture == moment)
            left_from_ = pointer_;
    if (picture >= stands_still)
        land_.application().clear_selection();
    pointer_ = way(picture);
    land_.point_at(pointer_);
    if (picture == opens || picture == opens_again || picture == opens_kindly)
        land_.press(kinetra::MouseButton::right);
    if (picture == takes_it || picture == puts_it_down || picture == floods || picture == feeds ||
        picture == lets_it_eat)
        land_.press();
    for (int step = 0; step < Stage::film_steps_per_frame; ++step)
        land_.step(speed(picture));
    if (picture >= stands_still)
        land_.dive_into(Dive::creature);
    look();
}
}
