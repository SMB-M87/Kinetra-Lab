#include "demo/debug/choices.h"

#include <utility>

namespace demo {
void DebugChoices::apply(FrameCommands &commands, bool debug_mode, bool pointer_captured, float wheel) {
    // The ghost camera is a debug view; leaving debug mode returns the camera to the player.
    if (!debug_mode)
        ghost = false;
    const auto shown = drawn_layers(debug_mode);
    commands.debug = debug_mode;
    commands.ghost = ghost;
    commands.forces = shown.selected(Layer::forces);
    commands.aids = !shown.selected(Layer::aids)     ? kinetra::AidedBodies::none
                    : shown.shows(Layer::all_bodies) ? kinetra::AidedBodies::all
                                                     : kinetra::AidedBodies::selected;
    commands.trails = shown.shows(Layer::trail);
    commands.reciprocal_avoidance = reciprocal_avoidance;
    commands.passing = passing;
    commands.ups = ups;
    // The ZOOM row's steps are taken even outside debug mode, so none is left over for the
    // frame that switches it on.
    commands.zoom_steps = (debug_mode && !pointer_captured ? wheel : 0) + zoom.take_steps();
    if (std::exchange(pause_requested, false))
        commands.toggle_pause = !commands.toggle_pause;
    commands.single_step = std::exchange(step_requested, false);
    if (pointer_captured)
        commands.pointer.reset();
    else if (commands.pointer && debug_mode && click_sets_goal &&
             commands.pointer->action == PointerAction::walk)
        commands.pointer->action = PointerAction::target_agents;
}

void DebugChoices::reset_parameters() {
    reciprocal_avoidance = true;
    passing = false;
    ups = real_time_ups;
}
} // namespace demo
