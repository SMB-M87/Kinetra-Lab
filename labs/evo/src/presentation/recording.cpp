#include "evo/presentation/recording.h"

#include "evo/application.h"
#include "evo/film/gif.h"

#include <kinetra/view/synthetic_input.h>

#include <cmath>
#include <optional>
#include <stdexcept>

namespace evo {
namespace {
/// The living creature with the most children, the oldest among equals; none in an empty meadow.
const Creature *most_children(const World &world) {
    const Creature *best = nullptr;
    for (const auto &creature : world.creatures())
        if (!best || creature.children > best->children)
            best = &creature;
    return best;
}
} // namespace

std::size_t record(kinetra::Runtime &runtime, Session &session, const Recording &recording,
                   std::ostream &out) {
    if (!(recording.seconds > 0) || !std::isfinite(recording.seconds) || recording.speed < 1 ||
        recording.speed > 1000 || recording.frames_per_second < 1 || recording.frames_per_second > 100 ||
        recording.shrink < 1 || recording.shrink > 8)
        throw std::invalid_argument("Invalid recording");
    auto &application = session.application();
    // Every frame runs all of its ticks, however long they take: the film, not the clock, counts.
    session.run_every_due_tick();
    application.ups = Application::real_time_ups * static_cast<std::uint64_t>(recording.speed);
    runtime.reader().read_back(true);
    const double frame_seconds = 1.0 / recording.frames_per_second;
    const auto frames =
        static_cast<std::size_t>(recording.seconds * recording.frames_per_second / recording.speed);
    kinetra::SyntheticInput input;
    std::optional<film::GifWriter> gif;
    std::size_t written = 0;
    for (std::size_t frame = 0; frame <= frames; ++frame) {
        if (!runtime.poll(false))
            break;
        if (recording.brain && !application.selected())
            if (const auto *creature = most_children(application.world()))
                input.move_to(runtime.camera.world_to_screen(creature->position)).click();
        // The first frame shows the meadow as it starts.
        session.advance(frame == 0 ? 0 : frame_seconds, input.next_frame(), runtime.camera);
        session.render(runtime);
        const auto &pixels = runtime.reader().frame();
        const int width = pixels.width / recording.shrink, height = pixels.height / recording.shrink;
        if (!gif)
            gif.emplace(out, width, height, 100 / recording.frames_per_second);
        gif->frame(film::shrunk(pixels.rgba, pixels.width, pixels.height, recording.shrink));
        ++written;
    }
    if (gif)
        gif->finish();
    runtime.reader().read_back(false);
    return written;
}

} // namespace evo
