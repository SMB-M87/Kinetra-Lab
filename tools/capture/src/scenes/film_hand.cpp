#include "capture/scenes/film_takes.h"
#include "capture/stage.h"

#include <kinetra/view/motion.h>

#include <stdexcept>

namespace capture {
namespace {
using kinetra::Vec2;

constexpr Vec2 outside{1240, 1140}, leaves_to{1000, 1160};

float share_of(int picture, int from, int to) {
    return kinetra::smoothstep(static_cast<float>(picture - from) / static_cast<float>(to - from));
}
}

Hand::Hand() : land_(lead_seconds, Dive::larger) {
    land_.dive_into(Dive::creature);
    pointer_ = outside;
}

Vec2 Hand::creature() const {
    return land_.in_the_picture(land_.shown_at(), land_.world().settings().creature_radius);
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
        return towards(creature(), stands_still, points_at_it);
    if (picture <= takes_it)
        return towards(line("evo.hand.move"), opens + 6, on_move);
    if (picture <= puts_it_down)
        return towards(land_.in_the_picture(far_from_home), takes_it + 6, over_the_far_side);
    if (picture <= opens_again)
        return towards(land_.in_the_picture(beside_the_fire), puts_it_down + 12, back_at_the_camp);
    if (picture <= floods)
        return towards(line("evo.hand.flood"), opens_again + 6, on_flood);
    return towards(leaves_to, floods + 8, gone);
}

void Hand::play(int picture) {
    const auto look = [&] {
        const float out = share_of(picture, moves_out, stands_still);
        land_.look(land_.on_the_way_in(home_and_beyond, 1 - out, how_deep),
                   kinetra::lerp(Dive::larger, larger, out));
    };
    look();
    for (const int moment : {stands_still, opens, takes_it, puts_it_down, opens_again, floods})
        if (picture == moment)
            left_from_ = pointer_;
    pointer_ = way(picture);
    land_.point_at(pointer_);
    if (picture == stands_still)
        land_.application().clear_selection();
    if (picture == opens || picture == opens_again)
        land_.press(kinetra::MouseButton::right);
    if (picture == takes_it || picture == puts_it_down || picture == floods)
        land_.press();
    for (int step = 0; step < Stage::film_steps_per_frame; ++step)
        land_.step();
    look();
}
}
