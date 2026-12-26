#include "evo/presentation/recording.h"

#include "evo/application.h"
#include "evo/scene_run.h"

#include <kinetra/film/gif.h>

#include <optional>
#include <stdexcept>

namespace evo {

std::size_t film_scene(kinetra::Runtime &runtime, Session &session, const ListedScene &listed,
                       int frames_per_second, const std::function<void()> &picture) {
    constexpr auto steps_per_second = static_cast<int>(SceneRun::steps_per_second);
    if (frames_per_second < 1 || steps_per_second % frames_per_second != 0)
        throw std::invalid_argument("A film of a scene has a whole number of steps in a picture");
    session.run_every_due_tick();
    runtime.reader().read_back(true);
    SceneFilm film(session.application(), listed);
    std::size_t pictures = 0;
    while (!film.over()) {
        if (!runtime.poll(false))
            throw std::runtime_error("The window closed before the scene was filmed");
        film.aim(runtime.camera);
        session.show(film.shown(), runtime.camera);
        session.render(runtime);
        picture();
        ++pictures;
        for (int step = 0; step < steps_per_second / frames_per_second; ++step)
            film.step();
    }
    return pictures;
}

std::size_t record_scene(kinetra::Runtime &runtime, Session &session, const ListedScene &listed,
                         const SceneRecording &recording, std::ostream &out) {
    if (recording.shrink < 1 || recording.shrink > 8 || recording.frames_per_second > 50)
        throw std::invalid_argument("Invalid recording of a scene");
    std::optional<kinetra::GifWriter> gif;
    const auto pictures = film_scene(runtime, session, listed, recording.frames_per_second, [&] {
        const auto &pixels = runtime.reader().frame();
        if (!gif)
            gif.emplace(out, pixels.width / recording.shrink, pixels.height / recording.shrink,
                        100 / recording.frames_per_second);
        gif->frame(kinetra::shrunk(pixels.rgba, pixels.width, pixels.height, recording.shrink));
    });
    if (gif)
        gif->finish();
    runtime.reader().read_back(false);
    return pictures;
}

}
