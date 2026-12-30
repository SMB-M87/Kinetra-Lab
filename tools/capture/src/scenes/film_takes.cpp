#include "capture/scenes/film_takes.h"

#include "capture/stage.h"

#include "launcher/applications.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/view/input.h>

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
    constexpr double slow = 0.25;
    stage.film();
    Chase chase;
    stage.record_drawn(film_frames(15), [&](int frame) {
        if (frame == film_frames(5))
            chase.show_aim();
        const bool slowed = frame >= film_frames(5) && frame < film_frames(13);
        for (int step = 0; step < Stage::film_steps_per_frame; ++step)
            chase.step(slowed ? slow : 1);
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

void night(Stage &stage) {
    stage.film();
    Night night;
    stage.record_drawn(film_frames(12), [&](int) {
        step_frame(night);
        night.draw(stage.runtime(), Night::round_the_fire);
    });
}

void left_alone(Stage &stage) {
    stage.film();
    LeftAlone launcher;
    stage.record_drawn(film_frames(16), [&](int frame) {
        if (frame == film_frames(4))
            launcher.wait_for(0);
        if (frame == film_frames(10))
            launcher.wait_for(1);
        step_frame(launcher);
        launcher.draw(stage.runtime());
    });
}

void second_cut(Stage &stage) {
    stage.film();
    stage.start(launcher::Variant::skatepark);
    stage.step();
    stage.press(kinetra::Key::v);
    stage.wait(0.75);
    stage.record(film_frames(4), [](int) {});
}

Scene take(std::string_view name, void (*script)(Stage &)) {
    return {name, SceneKind::clip, 1920, 1080, script, Gallery::film};
}
}

std::vector<Scene> film_takes() {
    return {take("film-wrong-guess-clip", wrong_guess),       take("film-chase-clip", chase),
            take("film-closed-machine-clip", closed_machine), take("film-night-clip", night),
            take("film-left-alone-clip", left_alone),         take("film-second-cut-clip", second_cut)};
}
}
