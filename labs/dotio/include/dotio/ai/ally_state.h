#pragma once

#include <kinetra/simulation/state_machine.h>
#include <kinetra/view/input.h>

namespace dotio {
class Ally;

namespace ally_color {
inline constexpr kinetra::Color ally{0.75f, 1, 0.55f}, held{0.41f, 0.55f, 0.3f}, cage{0.7f, 0.7f, 0.75f};
}

struct Held {
    static constexpr const char *label = "HELD";
    void decide(Ally &ally);
    void execute(Ally &ally, float delta);
};

struct Follow {
    static constexpr const char *label = "FOLLOW";
    void decide(Ally &ally);
    void execute(Ally &ally, float delta);
};

struct Fight {
    static constexpr const char *label = "FIGHT";
    void decide(Ally &ally);
    void execute(Ally &ally, float delta);
};

struct Fall {
    static constexpr const char *label = "FALL";
    static constexpr int ticks = 30;
    int ticks_left{ticks};
    void decide(Ally &ally);
    void execute(Ally &ally, float delta);
};

using AllyStates = kinetra::StateMachine<Held, Follow, Fight, Fall>;
}
