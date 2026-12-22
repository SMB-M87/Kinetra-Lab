#include "dotio/application.h"
#include "dotio/presentation/presentation.h"
#include "sketches.h"
#include <kinetra/runtime/engine.h>
#include <cstdlib>
#include <iostream>

int main(int argc, char **argv) {
    setenv("SDL_VIDEODRIVER", "offscreen", 0);
    setenv("LIBGL_ALWAYS_SOFTWARE", "1", 0);
    setenv("SDL_AUDIODRIVER", "dummy", 0);
    try {
        const std::filesystem::path out = argc > 1 ? argv[1] : ".";
        std::filesystem::create_directories(out);
        if (argc > 2 && std::string(argv[2]) == "maze") {
            dotio::Application app(42);
            for (int row = 62; row < 100; ++row) {
                std::cout << row << ' ';
                for (int column = 60; column < 102; ++column)
                    std::cout << (app.simulation().terrain_cell(row, column) ? '#' : (row == 80 && column == 80 ? 'P' : '.'));
                std::cout << '\n';
            }
            return 0;
        }
        for (const auto &sketch : sketches::all()) {
            if (argc > 2 && sketch.name.find(argv[2]) == std::string::npos)
                continue;
            sketches::draw(sketch, out / (sketch.name + ".png"));
            std::cout << sketch.name << '\n';
        }
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
