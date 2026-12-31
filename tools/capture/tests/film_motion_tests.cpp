#include "capture/scenes/film_takes.h"
#include "capture/stage.h"
#include "kinetra_lab/testing/temporary_path.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/simulation/math.h>

#include <doctest/doctest.h>

#include <array>
#include <cstddef>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace {
struct Take {
    std::filesystem::path output = kinetra_lab::testing::unique_temporary_path("capture-film-take");
    kinetra::Runtime runtime{"Film take check", 64, 36};
    capture::Stage stage{runtime, output, "scene"};

    explicit Take(const capture::Scene &scene) { scene.script(stage); }
    ~Take() {
        std::error_code ignored;
        std::filesystem::remove_all(output, ignored);
    }
    Take(const Take &) = delete;
    Take &operator=(const Take &) = delete;

    std::string file(const std::string &name) const {
        std::ifstream in(output / "scene" / name, std::ios::binary);
        return {std::istreambuf_iterator<char>(in), {}};
    }
    std::string picture(int number) const { return file(picture_name(number)); }
    int pictures() const {
        int count = 0;
        while (std::filesystem::exists(output / "scene" / picture_name(count + 1)))
            ++count;
        return count;
    }
    static std::string picture_name(int number) {
        std::array<char, 32> name{};
        std::snprintf(name.data(), name.size(), "frame-%04d.png", number);
        return name.data();
    }
};
}

TEST_CASE("the film's takes run to their end and move, and the four quick ones are the same again (#644)") {
    struct Length {
        std::string_view scene;
        int pictures;
        bool filmed_again;
    };
    const std::array lengths{Length{"film-wrong-guess-clip", 360, true}, Length{"film-chase-clip", 240, true},
                             Length{"film-closed-machine-clip", 330, true},
                             Length{"film-night-clip", 180, false},
                             Length{"film-left-alone-clip", 255, true}};
    const auto scenes = capture::film_takes();
    REQUIRE(scenes.size() == lengths.size());
    for (std::size_t at = 0; at < scenes.size(); ++at) {
        CAPTURE(scenes[at].name);
        CHECK(scenes[at].name == lengths[at].scene);
        const auto shown = [&] {
            const Take film(scenes[at]);
            CHECK(std::stoi(film.file("framerate")) == 30);
            CHECK(film.pictures() == lengths[at].pictures);
            return std::array{film.picture(1), film.picture(film.pictures() / 2),
                              film.picture(film.pictures()), film.file("places.txt")};
        };
        const auto first = shown();
        CHECK(first.front() != first[2]);
        if (lengths[at].filmed_again)
            CHECK(shown() == first);
    }
}

TEST_CASE("the place the film's words follow is where the slowed player is drawn, picture after picture "
          "(#644)") {
    kinetra::Runtime runtime{"Film chase check", 960, 540};
    runtime.reader().read_back(true);
    capture::Chase chase;
    const auto drawn = [&] {
        const auto &frame = runtime.reader().frame();
        kinetra::Vec2 sum{};
        int count = 0;
        for (int y = 0; y < frame.height; ++y)
            for (int x = 0; x < frame.width; ++x)
                if (const auto pixel = frame.pixel(x, y);
                    pixel[2] > 150 && pixel[1] < 60 && 2 * pixel[0] < pixel[2] + 40) {
                    sum += kinetra::Vec2{float(x), float(y)};
                    ++count;
                }
        REQUIRE(count > 100);
        return sum / float(count);
    };
    std::vector<kinetra::Vec2> apart;
    for (int picture = 0; picture < 12; ++picture) {
        for (int step = 0; step < capture::Stage::film_steps_per_frame; ++step)
            chase.step(capture::Chase::slowest);
        const auto place = chase.draw(runtime, capture::Chase::round_the_player);
        apart.push_back(drawn() - place);
        CAPTURE(picture);
        CHECK(kinetra::distance(apart.back(), apart.front()) < 0.6f);
    }
}
