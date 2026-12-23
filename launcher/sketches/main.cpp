#include "capture/png.h"
#include "demo/presentation/scene_file.h"
#include "demo/world/scene_layout.h"
#include "launcher/applications.h"
#include "launcher/png_reader.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/launcher.h>

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>

int main(int argc, char **argv) {
    if (argc < 3)
        return 1;
    setenv("SDL_VIDEODRIVER", "offscreen", 0);
    setenv("LIBGL_ALWAYS_SOFTWARE", "1", 0);
    setenv("SDL_AUDIODRIVER", "dummy", 0);
    const std::filesystem::path out = argv[1];
    std::ifstream file(argv[2], std::ios::binary);
    const std::vector<std::uint8_t> bytes{std::istreambuf_iterator<char>(file), {}};
    const auto png = launcher::read_png(bytes);
    const auto picture = std::make_shared<const kinetra::RgbaImage>(png.width, png.height, png.rgba);
    kinetra::Runtime runtime("Menu sketches", 1280, 720);
    runtime.poll(false);
    runtime.reader().read_back(true);
    for (const bool files : {false, true}) {
        launcher::Options options{12, 42, 1};
        options.store = std::make_shared<kinetra_lab::MemoryStore>();
        options.scene_files = files;
        (void)options.store->write("demo/scenes/my-station.json",
                                   demo::scene_json(demo::builtin_layout(demo::Scenario::doorway), "My station", "Two doors."));
        auto choice = launcher::applications(options)[std::size_t(launcher::Variant::demo)].choice;
        const auto index = choice.configurations.size();
        choice.configurations.push_back("RUSH HOUR");
        kinetra::LaunchEntry card{.configuration = index,
                                  .text = "Groups arrive in waves from two sides, and a second door opens now and then.",
                                  .preview = picture};
        const auto terrain = std::ranges::find_if(choice.entries, [](const auto &entry) { return entry.configuration == std::size_t(0); });
        choice.entries.insert(terrain, card);
        choice.default_configuration = index;
        kinetra::LaunchMenu menu({choice});
        menu.show_configurations({0, files ? 0 : index});
        runtime.camera.viewport = {1280, 720};
        menu.advance(5, {});
        runtime.begin();
        menu.draw(runtime);
        runtime.end();
        const auto &frame = runtime.reader().frame();
        std::vector<std::uint8_t> rgb(std::size_t(frame.width) * std::size_t(frame.height) * 3);
        for (std::size_t i = 0; i < rgb.size() / 3; ++i)
            std::copy_n(frame.rgba.data() + i * 4, 3, rgb.data() + i * 3);
        capture::write_png(out / (files ? "3-b.png" : "3-a.png"), std::uint32_t(frame.width), std::uint32_t(frame.height), rgb);
    }
}
