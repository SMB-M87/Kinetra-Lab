#include "capture/scenes/film_takes.h"

#include "capture/stage.h"

#include <kinetra/runtime/engine.h>

#include <algorithm>
#include <array>
#include <string_view>

namespace capture {
namespace {
constexpr int film_frames(double seconds) {
    return static_cast<int>(seconds * Stage::film_fps);
}

template <class Take> void step_frame(Take &take) {
    for (int step = 0; step < Stage::film_steps_per_frame; ++step)
        take.step();
}

void wrong_guess(Stage &stage) {
    constexpr std::array unfolded{film_frames(4.5), film_frames(6.5)};
    stage.film();
    Guess guess;
    stage.record_drawn(film_frames(17), [&](int frame) {
        if (std::ranges::find(unfolded, frame) != unfolded.end())
            guess.unfold();
        if (frame == film_frames(12))
            guess.leave_the_line();
        step_frame(guess);
        guess.draw(stage.runtime(), Guess::on_the_line);
    });
}

void chase(Stage &stage) {
    stage.film();
    Chase chase;
    stage.record_drawn(film_frames(15), [&](int frame) {
        if (frame == film_frames(5))
            chase.show_plan();
        step_frame(chase);
        chase.draw(stage.runtime(), Chase::from_above);
    });
}

void closed_machine(Stage &stage) {
    stage.film();
    ClosedMachine floor;
    stage.record_drawn(film_frames(20), [&](int frame) {
        if (frame == film_frames(6))
            floor.close();
        step_frame(floor);
        floor.draw(stage.runtime(), ClosedMachine::around_the_machine);
    });
}

Scene take(std::string_view name, void (*script)(Stage &)) {
    return {name, SceneKind::clip, 1920, 1080, script, Gallery::film};
}
}

std::vector<Scene> film_takes() {
    return {take("film-wrong-guess-clip", wrong_guess), take("film-chase-clip", chase),
            take("film-closed-machine-clip", closed_machine)};
}
}
