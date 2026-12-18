// Window-free tests for kinetra_capture, whose headers are in tools/capture/include/capture/: the
// PNG writer (png.h), the scene list and the menu rows the scripts click (scenes.h), the showcase
// cycle measurement (showcase.h), the busiest stretch of the captured i4sim floor (busy_stretch.h),
// the scripted Dotio player (dotio_player.h), and the tour's frame drawing (canvas.h), pointer
// motion (pointer_path.h), row lookup, part names and the creature that lasts (tour.h), chapters and spoken
// lines (narration.h), and the recorder of the shared-UI clips (clip_recorder.h); also the switch that lets a
// captured session run every due tick (stage.h). No Runtime is created; the tick case gets Demo, Dotio and
// i4sim sessions, which need none.
#include "capture/dotio_player.h"
#include "capture/png.h"
#include "capture/scenes/busy_stretch.h"
#include "capture/scenes/scenes.h"
#include "capture/scenes/showcase.h"
#include "capture/scenes/style.h"
#include "capture/stage.h"
#include "capture/stills.h"
#include "capture/tour/canvas.h"
#include "capture/tour/clip_recorder.h"
#include "capture/tour/narration.h"
#include "capture/tour/pointer_path.h"
#include "capture/tour/tour.h"

#include "demo/application.h"
#include "demo/debug/menu.h"
#include "demo/input/commands.h"
#include "demo/presentation/session.h"
#include "dotio/application.h"
#include "dotio/presentation/session.h"
#include "evo/world.h"
#include "i4sim/controller.h"
#include "i4sim/presentation/session.h"
#include "i4sim/simulation/simulation.h"
#include "launcher/png_reader.h"

#include <zlib.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <iterator>
#include <optional>
#include <random>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace {
std::filesystem::path temporary_file(const std::string &name) {
    return std::filesystem::temp_directory_path() /
           (name + "-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) +
            ".png");
}

std::vector<std::uint8_t> read_file(const std::filesystem::path &path) {
    std::ifstream in(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(in), {}};
}

std::uint32_t read_u32(const std::vector<std::uint8_t> &bytes, std::size_t at) {
    return std::uint32_t(bytes.at(at)) << 24 | std::uint32_t(bytes.at(at + 1)) << 16 |
           std::uint32_t(bytes.at(at + 2)) << 8 | std::uint32_t(bytes.at(at + 3));
}

struct Chunk {
    std::string type;
    std::vector<std::uint8_t> data;
};

/// The chunks after the signature; checks every CRC.
std::vector<Chunk> chunks(const std::vector<std::uint8_t> &file) {
    std::vector<Chunk> result;
    std::size_t at = 8;
    while (at < file.size()) {
        const auto length = read_u32(file, at);
        Chunk chunk{std::string(file.begin() + long(at + 4), file.begin() + long(at + 8)),
                    {file.begin() + long(at + 8), file.begin() + long(at + 8 + length)}};
        const auto crc = crc32(0, file.data() + at + 4, uInt(length + 4));
        CHECK_MESSAGE(read_u32(file, at + 8 + length) == crc, "bad CRC in " << chunk.type);
        result.push_back(std::move(chunk));
        at += 12 + length;
    }
    return result;
}

/// The RGB pixels of a file written by write_png: inflates IDAT and undoes the none and up
/// filters, the only two it uses.
std::vector<std::uint8_t> decode(const std::vector<Chunk> &parts, std::uint32_t width, std::uint32_t height) {
    const std::size_t stride = std::size_t(width) * 3;
    std::vector<std::uint8_t> rows((stride + 1) * height);
    uLongf size = uLongf(rows.size());
    REQUIRE(parts.at(1).type == "IDAT");
    REQUIRE(uncompress(rows.data(), &size, parts[1].data.data(), uLong(parts[1].data.size())) == Z_OK);
    REQUIRE(size == rows.size());
    std::vector<std::uint8_t> pixels(stride * height);
    for (std::uint32_t y = 0; y < height; ++y) {
        const auto filter = rows[y * (stride + 1)];
        REQUIRE((filter == 0 || filter == 2));
        for (std::size_t i = 0; i < stride; ++i) {
            const auto value = rows[y * (stride + 1) + 1 + i];
            pixels[y * stride + i] =
                filter == 0 ? value : std::uint8_t(value + (y > 0 ? pixels[(y - 1) * stride + i] : 0));
        }
    }
    return pixels;
}
} // namespace

TEST_CASE("write_png writes a valid RGB file that decodes to its pixels") {
    constexpr std::uint32_t width = 7, height = 5;
    std::vector<std::uint8_t> pixels(std::size_t{width} * height * 3);
    for (std::size_t i = 0; i < pixels.size(); ++i)
        pixels[i] = std::uint8_t(i * 37 % 251);
    // Two equal rows, which the writer stores as differences.
    std::copy_n(pixels.begin(), std::size_t{width} * 3, pixels.begin() + std::ptrdiff_t{width} * 3);
    const auto path = temporary_file("kinetra-capture-test");
    capture::write_png(path, width, height, pixels);
    const auto file = read_file(path);
    std::filesystem::remove(path);
    REQUIRE(file.size() > 8);
    CHECK(std::vector<std::uint8_t>(file.begin(), file.begin() + 8) ==
          std::vector<std::uint8_t>{0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'});
    const auto parts = chunks(file);
    REQUIRE(parts.size() == 3);
    CHECK(parts[0].type == "IHDR");
    CHECK(parts[2].type == "IEND");
    CHECK(read_u32(parts[0].data, 0) == width);
    CHECK(read_u32(parts[0].data, 4) == height);
    CHECK(parts[0].data.at(8) == 8);
    CHECK_MESSAGE(parts[0].data.at(9) == 2, "color type RGB");
    CHECK(decode(parts, width, height) == pixels);
}

TEST_CASE("simulate_vision maps every pixel to what the vision sees, and leaves normal vision alone") {
    // Pure red twice and a grey: the reds map alike, the grey stays grey under every vision.
    const std::vector<std::uint8_t> drawn{255, 0, 0, 128, 128, 128, 255, 0, 0};
    auto normal = drawn;
    capture::simulate_vision(normal, kinetra::ColorVision::normal);
    CHECK(normal == drawn);
    for (const auto vision :
         {kinetra::ColorVision::protan, kinetra::ColorVision::deutan, kinetra::ColorVision::tritan}) {
        auto seen = drawn;
        capture::simulate_vision(seen, vision);
        const auto expected = kinetra::simulate({1, 0, 0}, vision);
        CHECK(int(seen[0]) == doctest::Approx(expected.r * 255).epsilon(0.01));
        CHECK(int(seen[1]) == doctest::Approx(expected.g * 255).epsilon(0.01));
        CHECK(int(seen[2]) == doctest::Approx(expected.b * 255).epsilon(0.01));
        CHECK(std::equal(seen.begin(), seen.begin() + 3, seen.begin() + 6));
        for (std::size_t channel = 3; channel < 6; ++channel)
            CHECK(std::abs(int(seen[channel]) - 128) <= 1);
    }
}

TEST_CASE("write_png rejects empty images, wrong sizes and unwritable paths") {
    const std::vector<std::uint8_t> pixel{1, 2, 3};
    const auto path = temporary_file("kinetra-capture-invalid");
    CHECK_THROWS_AS(capture::write_png(path, 0, 1, {}), std::invalid_argument);
    CHECK_THROWS_AS(capture::write_png(path, 2, 1, pixel), std::invalid_argument);
    CHECK_THROWS_AS(
        capture::write_png(std::filesystem::path("/nonexistent-directory") / "x.png", 1, 1, pixel),
        std::runtime_error);
    CHECK_FALSE(std::filesystem::exists(path));
}

namespace {
/// RGB pixels of every kind write_png meets: noise, flat runs, repeated rows and gradients,
/// from one fixed draw so the run is the same every time.
std::vector<std::uint8_t> mixed_pixels(std::uint32_t width, std::uint32_t height) {
    std::mt19937 random(42);
    std::uniform_int_distribution<int> byte(0, 255);
    std::vector<std::uint8_t> pixels(std::size_t{width} * height * 3);
    for (std::uint32_t y = 0; y < height; ++y) {
        for (std::uint32_t x = 0; x < width; ++x) {
            const std::size_t at = (std::size_t{y} * width + x) * 3;
            for (std::size_t channel = 0; channel < 3; ++channel) {
                const int noise = byte(random);
                // Every fourth row noise, then a flat color, a gradient and the noise row again.
                pixels[at + channel] = y % 4 == 0   ? std::uint8_t(noise)
                                       : y % 4 == 1 ? std::uint8_t(40 * channel)
                                       : y % 4 == 2 ? std::uint8_t((x * 3 + y + channel) % 256)
                                                    : pixels[at + channel - std::size_t{width} * 3 * 3];
            }
        }
    }
    return pixels;
}

/// A PNG file of the RGB image `rgb`, its rows unfiltered, deflated by zlib at `level` with
/// `strategy`, so the launcher's reader meets zlib's stored, fixed and dynamic blocks.
std::vector<std::uint8_t> zlib_png(std::uint32_t width, std::uint32_t height,
                                   const std::vector<std::uint8_t> &rgb, int level, int strategy) {
    std::vector<std::uint8_t> rows;
    for (std::uint32_t y = 0; y < height; ++y) {
        rows.push_back(0);
        rows.insert(rows.end(), rgb.begin() + long(std::size_t{y} * width * 3),
                    rgb.begin() + long(std::size_t{y + 1} * width * 3));
    }
    z_stream stream{};
    REQUIRE(deflateInit2(&stream, level, Z_DEFLATED, 15, 8, strategy) == Z_OK);
    std::vector<std::uint8_t> data(deflateBound(&stream, uLong(rows.size())));
    stream.next_in = rows.data();
    stream.avail_in = uInt(rows.size());
    stream.next_out = data.data();
    stream.avail_out = uInt(data.size());
    REQUIRE(deflate(&stream, Z_FINISH) == Z_STREAM_END);
    data.resize(stream.total_out);
    deflateEnd(&stream);
    std::vector<std::uint8_t> file{0x89, 'P', 'N', 'G', '\r', '\n', 0x1a, '\n'};
    const auto put = [&file](std::uint32_t value) {
        for (int shift = 24; shift >= 0; shift -= 8)
            file.push_back(std::uint8_t(value >> shift));
    };
    const auto chunk = [&file, &put](const std::string &type, const std::vector<std::uint8_t> &body) {
        put(std::uint32_t(body.size()));
        const auto start = file.size();
        file.insert(file.end(), type.begin(), type.end());
        file.insert(file.end(), body.begin(), body.end());
        put(std::uint32_t(crc32(0, file.data() + start, uInt(file.size() - start))));
    };
    std::vector<std::uint8_t> header;
    header.reserve(13);
    for (const auto value : {width, height})
        for (int shift = 24; shift >= 0; shift -= 8)
            header.push_back(std::uint8_t(value >> shift));
    header.insert(header.end(), {8, 2, 0, 0, 0});
    chunk("IHDR", header);
    chunk("IDAT", data);
    chunk("IEND", {});
    return file;
}

/// `rgb` with an opaque alpha after every pixel, as launcher::read_png returns it.
std::vector<std::uint8_t> opaque(const std::vector<std::uint8_t> &rgb) {
    std::vector<std::uint8_t> rgba;
    for (std::size_t i = 0; i < rgb.size(); i += 3)
        rgba.insert(rgba.end(), {rgb[i], rgb[i + 1], rgb[i + 2], 255});
    return rgba;
}
} // namespace

TEST_CASE("the launcher reads back what write_png writes, at any size") {
    for (const auto &[width, height] : std::initializer_list<std::pair<std::uint32_t, std::uint32_t>>{
             {1, 1}, {1, 9}, {13, 1}, {37, 23}, {480, 270}}) {
        CAPTURE(width);
        CAPTURE(height);
        const auto pixels = mixed_pixels(width, height);
        const auto path = temporary_file("kinetra-capture-round-trip");
        capture::write_png(path, width, height, pixels);
        const auto file = read_file(path);
        std::filesystem::remove(path);
        const auto png = launcher::read_png(file);
        CHECK(png.width == int(width));
        CHECK(png.height == int(height));
        CHECK(png.rgba == opaque(pixels));
    }
}

TEST_CASE("the launcher inflates every block zlib writes: stored, fixed and dynamic, at every level") {
    constexpr std::uint32_t width = 160, height = 90;
    const auto pixels = mixed_pixels(width, height);
    for (const int level : {0, 1, 6, 9}) {
        for (const int strategy : {Z_DEFAULT_STRATEGY, Z_FILTERED, Z_HUFFMAN_ONLY, Z_RLE, Z_FIXED}) {
            CAPTURE(level);
            CAPTURE(strategy);
            CHECK(launcher::read_png(zlib_png(width, height, pixels, level, strategy)).rgba ==
                  opaque(pixels));
        }
    }
    // Over 64 KiB at level 0: more than one stored block.
    constexpr std::uint32_t wide = 200, tall = 120;
    const auto large = mixed_pixels(wide, tall);
    CHECK(launcher::read_png(zlib_png(wide, tall, large, 0, Z_DEFAULT_STRATEGY)).rgba == opaque(large));
}

/// The text of a file in the Lab source tree, Kinetra's submodule included. A Markdown or `docs/`
/// path read here must be listed in `read_anyway` of tools/release/needs_build.sh, and a Kinetra
/// path in its `kinetra_read`, or a pull request that changes only that file skips this test in CI.
static std::string source_text(const std::filesystem::path &relative) {
    std::ifstream in(std::filesystem::path(KINETRA_LAB_SOURCE_DIR) / relative);
    return {std::istreambuf_iterator<char>(in), {}};
}

/// The directory of a gallery's README, relative to the Lab source tree: Lab's own, or Kinetra's
/// in the submodule.
static std::filesystem::path gallery_root(capture::Gallery gallery) {
    return gallery == capture::Gallery::kinetra ? "external/Kinetra" : "";
}

TEST_CASE("every scene has its file in its docs/media and media guide, and every clip is in its README") {
    // A media guide lists every file of its gallery; a README shows the clips and leaves the
    // full-size application screenshots to the guide. Kinetra's guide lives on its wiki since
    // SMB-M87/Kinetra#473, so only Lab's is checked here.
    for (const auto gallery : {capture::Gallery::lab, capture::Gallery::kinetra}) {
        const auto root = gallery_root(gallery);
        const bool has_guide = gallery == capture::Gallery::lab;
        const auto readme = source_text(root / "README.md"),
                   guide = has_guide ? source_text(root / "docs/media/README.md") : std::string();
        if (has_guide)
            REQUIRE_MESSAGE(!guide.empty(), (root / "docs/media/README.md").string() << " is missing");
        for (const auto &scene : capture::scenes()) {
            if (scene.gallery != gallery)
                continue;
            const bool clip = scene.kind == capture::SceneKind::clip;
            const std::string file = std::string(scene.name) + (clip ? ".gif" : ".png");
            CAPTURE(file);
            CHECK(std::filesystem::exists(std::filesystem::path(KINETRA_LAB_SOURCE_DIR) / root /
                                          "docs/media" / file));
            if (has_guide)
                CHECK(guide.find("(" + file + ")") != std::string::npos);
            if (clip)
                CHECK(readme.find("docs/media/" + file) != std::string::npos);
        }
    }
}

TEST_CASE("every image in Lab's docs/media is a scene's, a video's picture or a design shot taken by hand") {
    // The reverse of the case above: a capture whose scene is gone (the launcher's *-preview
    // stills and Evo's LEARN and PLAY pages, #937) leaves no file behind that no refresh renders.
    // The media guide lists the files that no scene renders: Evo's clips, which its commands
    // record with `record_evo`, and in two rows of their own the videos' pictures and the
    // screenshots taken by hand for design documents.
    std::set<std::string> rendered, by_hand;
    for (const auto &scene : capture::scenes())
        if (scene.gallery == capture::Gallery::lab)
            rendered.insert(std::string(scene.name) +
                            (scene.kind == capture::SceneKind::clip ? ".gif" : ".png"));
    std::istringstream guide(source_text("docs/media/README.md"));
    int rows = 0;
    for (std::string line; std::getline(guide, line);) {
        if (const auto at = line.find("record_evo "); at != std::string::npos) {
            std::istringstream words(line.substr(at + std::string_view("record_evo ").size()));
            std::string name;
            words >> name;
            rendered.insert(name + ".gif");
            continue;
        }
        if (line.find("taken by hand") == std::string::npos &&
            line.find("-thumbnail.png](") == std::string::npos)
            continue;
        ++rows;
        for (auto at = line.find("]("); at != std::string::npos; at = line.find("](", at + 2)) {
            const auto end = line.find(')', at);
            const auto file = line.substr(at + 2, end - at - 2);
            if (file.find('/') == std::string::npos)
                by_hand.insert(file);
        }
    }
    REQUIRE(rows == 2);
    const auto media = std::filesystem::path(KINETRA_LAB_SOURCE_DIR) / "docs/media";
    for (const auto &entry : std::filesystem::directory_iterator(media)) {
        const auto file = entry.path().filename().string();
        if (file == "README.md")
            continue;
        CAPTURE(file);
        CHECK((rendered.contains(file) || by_hand.contains(file)));
    }
}

TEST_CASE("the tool writes Kinetra's scenes into their own subdirectory") {
    CHECK(capture::output_subdirectory(capture::Gallery::lab).empty());
    CHECK(capture::output_subdirectory(capture::Gallery::kinetra) == "kinetra");
}

TEST_CASE("every capture and the tour keep a store in memory, never a person's data folder") {
    // capture_options() founds every capture's run and the tour's; a lab's memory takes the
    // run's store from it (GuideMemory::store), so what a person saved never shows in a picture.
    const auto options = capture::capture_options();
    REQUIRE(options.store);
    CHECK(dynamic_cast<kinetra_lab::MemoryStore *>(options.store.get()) != nullptr);
    CHECK(options.guide == nullptr);
    CHECK(options.seed == capture::capture_seed);
}

TEST_CASE("the scenes are the expected list, each once") {
    std::set<std::string> names, gallery_names;
    for (const auto &scene : capture::scenes()) {
        CHECK_MESSAGE(names.insert(std::string(scene.name)).second, scene.name << " appears twice");
        CHECK(scene.script != nullptr);
        CHECK((scene.width > 0 && scene.height > 0));
        // Lab's clip names end in -clip, apart from the screenshots of the same view; Kinetra's
        // gallery holds only clips, named for the part of the shared UI they show.
        if (scene.gallery == capture::Gallery::lab)
            CHECK((scene.kind == capture::SceneKind::clip) == scene.name.ends_with("-clip"));
        else if (scene.gallery == capture::Gallery::kinetra)
            CHECK((scene.kind == capture::SceneKind::clip && scene.name.starts_with("ui-")));
        if (capture::in_docs_media(scene.gallery))
            gallery_names.insert(std::string(scene.name));
    }
    CHECK(gallery_names == std::set<std::string>{"launcher",
                                                 "launcher-demo-scenarios",
                                                 "launcher-difficulty",
                                                 "launcher-evo",
                                                 "demo",
                                                 "demo-debug",
                                                 "demo-aids",
                                                 "demo-clip",
                                                 "demo-debug-clip",
                                                 "demo-gravity-clip",
                                                 "demo-maze-clip",
                                                 "demo-doorway-clip",
                                                 "demo-corridor-clip",
                                                 "demo-crossing-clip",
                                                 "demo-circle-clip",
                                                 "demo-bottleneck-clip",
                                                 "demo-chaos-clip",
                                                 "demo-fleet-clip",
                                                 "demo-swarm-clip",
                                                 "dotio",
                                                 "dotio-debug",
                                                 "dotio-settings",
                                                 "dotio-aids",
                                                 "dotio-clip",
                                                 "dotio-debug-clip",
                                                 "i4sim",
                                                 "i4sim-debug",
                                                 "i4sim-aids",
                                                 "i4sim-clip",
                                                 "i4sim-debug-clip",
                                                 "i4sim-showcase-junction-crossing-clip",
                                                 "i4sim-showcase-corridor-passing-clip",
                                                 "i4sim-showcase-corridor-recovery-clip",
                                                 "i4sim-showcase-predictive-passing-clip",
                                                 "i4sim-showcase-h-crossing-clip",
                                                 "i4sim-showcase-make-way-clip",
                                                 "ui-launcher",
                                                 "ui-settings",
                                                 "ui-debug-menu",
                                                 "ui-inspector",
                                                 "ui-debug-layers"});
}

TEST_CASE("kinetra_capture --stills renders a committed still for every card of the lab pages") {
    const auto cards = capture::still_cards();
    std::set<std::string> names;
    std::set<launcher::Variant> labs;
    for (const auto &card : cards) {
        CAPTURE(card.name);
        CHECK(names.insert(card.name).second);
        labs.insert(card.variant);
        CHECK(std::filesystem::is_regular_file(std::filesystem::path(KINETRA_LAB_SOURCE_DIR) / "launcher" /
                                               "previews" / (card.name + ".png")));
    }
    CHECK(labs.size() == 4);
    CHECK_THROWS_AS(
        capture::write_stills(std::filesystem::temp_directory_path(), std::vector<std::string>{"no-card"}),
        std::invalid_argument);
}

TEST_CASE("the shorts' clips come in pairs, each named for its showcase and the rule on or off") {
    // A pair records from the same step (shorts.h), so a short can stack the two frame for frame.
    std::set<std::string> on, off;
    for (const auto &scene : capture::scenes()) {
        if (scene.gallery != capture::Gallery::shorts)
            continue;
        CAPTURE(scene.name);
        CHECK(scene.kind == capture::SceneKind::clip);
        CHECK(scene.name.starts_with("short-"));
        const std::string name(scene.name);
        if (name.ends_with("-on-clip"))
            on.insert(name.substr(0, name.size() - std::string_view("-on-clip").size()));
        else if (name.ends_with("-off-clip"))
            off.insert(name.substr(0, name.size() - std::string_view("-off-clip").size()));
        else
            FAIL_CHECK("a shorts clip is named -on-clip or -off-clip");
    }
    CHECK(on == off);
    // Every Demo showcase but Maze and Chaos, whose two steerings look alike at a glance, and
    // every i4sim showcase scene.
    CHECK(on.size() == 14);
}

TEST_CASE("the UI study's screenshots are named study-, and each is on its page with its file") {
    // The study page shows every frame it names; a scene without its frame, or a frame the page
    // does not show, means the page and the tool went apart.
    const std::filesystem::path study = "labs/evo/docs/ui-study";
    const auto page = source_text("labs/evo/docs/ui-study.md");
    REQUIRE(!page.empty());
    int scenes = 0;
    for (const auto &scene : capture::scenes()) {
        if (scene.gallery != capture::Gallery::study)
            continue;
        CAPTURE(scene.name);
        ++scenes;
        CHECK(scene.kind == capture::SceneKind::screenshot);
        CHECK(scene.name.starts_with("study-"));
        const std::string file = std::string(scene.name) + ".png";
        CHECK(std::filesystem::exists(std::filesystem::path(KINETRA_LAB_SOURCE_DIR) / study / file));
        CHECK(page.find("(ui-study/" + file + ")") != std::string::npos);
    }
    CHECK(scenes > 0);
    const std::vector<std::string> one{"study-evo"};
    CHECK(capture::select_scenes(one).size() == 1);
}

TEST_CASE("the style mockups, the labs' explain mode and Dotio's HUD grips are rendered only by name") {
    std::vector<std::string_view> names;
    for (const auto &scene : capture::scenes())
        if (scene.gallery == capture::Gallery::style) {
            const bool still = scene.name == "style-calm" || scene.name == "dotio-enemy-states" ||
                               scene.name.starts_with("evo-explain-") || scene.name.starts_with("lab-") ||
                               scene.name.starts_with("launcher-cards-");
            CHECK(scene.kind == (still ? capture::SceneKind::screenshot : capture::SceneKind::clip));
            names.push_back(scene.name);
        }
    CHECK(names == std::vector<std::string_view>{
                       "dotio-end-screen-clip", "dotio-hud-grips-clip", "style-calm", "demo-explain-clip",
                       "i4sim-explain-clip", "dotio-explain-clip", "evo-explain-brain", "evo-explain-camp",
                       "dotio-enemy-states", "lab-accents-a", "lab-accents-b", "lab-accents-c", "lab-extras",
                       "launcher-cards-a-labs", "launcher-cards-a-demo", "launcher-cards-b-labs",
                       "launcher-cards-b-demo", "launcher-cards-c-labs", "launcher-cards-c-demo"});
    CHECK_FALSE(capture::in_docs_media(capture::Gallery::style));
    // The pick is Kinetra's default_theme() since SMB-M87/Kinetra#317: slightly round corners.
    CHECK(capture::calm_theme().metrics.corner_radius > 0);
}

TEST_CASE("the launcher card mockups are six 1920 x 1080 screenshots, rendered only by name") {
    // #937's design record: layouts A, B and C, each as the first page and Demo's page, like the
    // lab-accents mockups: Gallery::style, never in a docs/media refresh, written to the output itself.
    const std::vector<std::string> names{"launcher-cards-a-labs", "launcher-cards-a-demo",
                                         "launcher-cards-b-labs", "launcher-cards-b-demo",
                                         "launcher-cards-c-labs", "launcher-cards-c-demo"};
    std::size_t listed = 0;
    for (const auto &scene : capture::scenes())
        listed += scene.name.starts_with("launcher-cards-");
    CHECK(listed == names.size());
    const auto selected = capture::select_scenes(names);
    REQUIRE(selected.size() == names.size());
    for (std::size_t i = 0; i < names.size(); ++i) {
        CAPTURE(names[i]);
        CHECK(selected[i]->name == names[i]);
        CHECK(selected[i]->kind == capture::SceneKind::screenshot);
        CHECK(selected[i]->width == 1920);
        CHECK(selected[i]->height == 1080);
        CHECK(selected[i]->gallery == capture::Gallery::style);
        CHECK(selected[i]->script != nullptr);
        CHECK(capture::output_subdirectory(selected[i]->gallery).empty());
    }
    for (const auto *scene : capture::select_scenes({}))
        CHECK_FALSE(scene->name.starts_with("launcher-cards-"));
}

TEST_CASE("select_scenes picks named scenes in order, all without names, and rejects unknown names") {
    std::size_t gallery_scenes = 0;
    for (const auto &scene : capture::scenes())
        gallery_scenes += capture::in_docs_media(scene.gallery);
    CHECK(capture::select_scenes({}).size() == gallery_scenes);
    const std::vector<std::string> shorts{"short-demo-rally-on-clip"};
    CHECK(capture::select_scenes(shorts).size() == 1);
    const std::vector<std::string> names{"i4sim", "launcher"};
    const auto selected = capture::select_scenes(names);
    REQUIRE(selected.size() == 2);
    CHECK(selected[0]->name == "i4sim");
    CHECK(selected[1]->name == "launcher");
    const std::vector<std::string> unknown{"demo", "screenshot"};
    CHECK_THROWS_AS(capture::select_scenes(unknown), std::invalid_argument);
}

/// A showcase blueprint in the Lab source tree.
static std::filesystem::path showcase_file(const std::string &name) {
    return std::filesystem::path(KINETRA_LAB_SOURCE_DIR) / "labs/i4sim/blueprints/showcase" /
           (name + ".json");
}

TEST_CASE("a showcase cycle holds the scene's pauses and is the same on every run") {
    // The pause in which the movers stand before they turn or the scene restarts, in steps.
    const auto pause = static_cast<int>(double(i4sim::steps_in(i4sim::shuttle_pause_seconds, {})) /
                                        capture::i4sim_updates_per_second / capture::Stage::step_seconds);
    // Shuttles stand twice per cycle, at the goal and back at the start; corridor recovery
    // stands once, before it restarts.
    const std::pair<const char *, int> scenes[]{{"junction-crossing", 2}, {"corridor-passing", 2},
                                                {"corridor-recovery", 1}, {"predictive-passing", 2},
                                                {"h-crossing", 2},        {"make-way", 2}};
    for (const auto &[name, pauses] : scenes) {
        CAPTURE(name);
        const int steps = capture::showcase_cycle_steps(showcase_file(name));
        CHECK(steps > pauses * pause);
        CHECK(capture::showcase_cycle_steps(showcase_file(name)) == steps);
    }
}

TEST_CASE("showcase_cycle_steps rejects a blueprint without a repeating scenario and a missing file") {
    CHECK_THROWS_AS(capture::showcase_cycle_steps(std::filesystem::path(KINETRA_LAB_SOURCE_DIR) /
                                                  "labs/i4sim/blueprints/3840x2400.json"),
                    std::invalid_argument);
    CHECK_THROWS_AS(capture::showcase_cycle_steps(showcase_file("no-such-scene")), std::runtime_error);
}

/// The captured i4sim blueprint in the Lab source tree.
static std::filesystem::path captured_floor() {
    return std::filesystem::path(KINETRA_LAB_SOURCE_DIR) / "labs/i4sim/blueprints" /
           capture::i4sim_capture_blueprint;
}

TEST_CASE("the i4sim menu clicks find their rows and choose the Reciprocal profile with plain A*") {
    i4sim::FactoryController controller(capture::capture_seed, false, capture::i4sim_updates_per_second);
    REQUIRE(controller.load(captured_floor()));
    // The session shows the controller's entries as menu rows one to one, so a click on a
    // row's label runs the action of the entry with that label.
    REQUIRE_NOTHROW(capture::apply_menu_clicks(controller, capture::i4sim_motion_clicks));
    const auto &motion = controller.simulation().motion_settings();
    CHECK(motion.profile == i4sim::SteeringProfile::reciprocal);
    CHECK(motion.path_planning);
    CHECK_FALSE(motion.heatmap);
    // The debug screenshot clicks LAYERS in the menu these clicks leave behind.
    const std::string_view layers[]{capture::i4sim_layers_click};
    CHECK_NOTHROW(capture::apply_menu_clicks(controller, layers));
    CHECK(controller.menu()[1].label == "LAYERS");
    CHECK_MESSAGE(controller.menu()[1].active(), "LAYERS did not open");
}

TEST_CASE("apply_menu_clicks rejects a label the menu does not show, and names the application") {
    i4sim::FactoryController controller(capture::capture_seed, false, capture::i4sim_updates_per_second);
    REQUIRE(controller.load(captured_floor()));
    const auto before = controller.simulation().motion_settings().profile;
    // STEERING is no row; RECIPROCAL is one only while PROFILE's list is open.
    for (const std::string_view label : {"STEERING", "RECIPROCAL"}) {
        const std::string_view clicks[]{label};
        try {
            capture::apply_menu_clicks(controller, clicks);
            FAIL("a label the menu does not show was clicked: " << label);
        } catch (const std::runtime_error &error) {
            const std::string message = error.what();
            CHECK(message.find("i4sim") != std::string::npos);
            CHECK(message.find("'" + std::string(label) + "'") != std::string::npos);
        }
    }
    CHECK(controller.simulation().motion_settings().profile == before);
}

TEST_CASE("busiest_window_start finds the window with the largest sum on the stride") {
    const std::vector<int> activity{0, 1, 5, 5, 1, 0, 4, 4, 4, 0};
    CHECK(capture::busiest_window_start(activity, 2, 1) == 2);
    CHECK(capture::busiest_window_start(activity, 3, 1) == 6);
    // Only every third index may start a window: 6 (4 + 4) beats 3 (5 + 1) and 0 (0 + 1).
    CHECK(capture::busiest_window_start(activity, 2, 3) == 6);
    // Equal sums: the earliest wins.
    CHECK(capture::busiest_window_start(std::vector<int>{2, 2, 2, 2}, 2, 1) == 0);
    CHECK(capture::busiest_window_start(activity, 10, 4) == 0);
    CHECK_THROWS_AS(capture::busiest_window_start(activity, 11, 1), std::invalid_argument);
    CHECK_THROWS_AS(capture::busiest_window_start(activity, 0, 1), std::invalid_argument);
    CHECK_THROWS_AS(capture::busiest_window_start(activity, 2, 0), std::invalid_argument);
}

TEST_CASE("driving_movers counts the captured floor's movers step by step, the same on every run") {
    constexpr int steps = 1200;
    const auto driving = capture::driving_movers(captured_floor(), steps);
    REQUIRE(driving.size() == steps);
    const auto movers = i4sim::load_blueprint(captured_floor()).movers.size();
    int busiest = 0;
    for (const int count : driving) {
        CHECK(count >= 0);
        CHECK(count <= static_cast<int>(movers));
        busiest = std::max(busiest, count);
    }
    // The workload sets movers off within the 20 s measured, but never all of them at once.
    CHECK(busiest > 0);
    CHECK(busiest < static_cast<int>(movers));
    CHECK(capture::driving_movers(captured_floor(), steps) == driving);
    CHECK(capture::driving_movers(captured_floor(), 0).empty());
    CHECK_THROWS_AS(capture::driving_movers(captured_floor(), -1), std::invalid_argument);
    CHECK_THROWS_AS(capture::driving_movers(captured_floor().parent_path() / "no-such-floor.json", 1),
                    std::runtime_error);
}

TEST_CASE("the Dotio debug clicks find their rows and turn on every layer but not the ghost camera") {
    dotio::Application application(capture::capture_seed);
    for (const auto label : capture::dotio_debug_clicks) {
        // The rows are built anew for every click, as the session does: FORCES and PATHS add rows.
        const auto menu = application.debug_entries();
        REQUIRE_NOTHROW(capture::apply_menu_click(menu, label, "Dotio"));
    }
    CHECK(application.invulnerable);
    CHECK((application.layers.selected(dotio::Layer::velocity) &&
           application.layers.selected(dotio::Layer::forces) &&
           application.layers.selected(dotio::Layer::collision_shapes) &&
           application.layers.selected(dotio::Layer::active_agents) &&
           application.layers.selected(dotio::Layer::ai_states)));
    for (const auto part :
         {dotio::Layer::paths, dotio::Layer::wander_paths, dotio::Layer::pursue_paths,
          dotio::Layer::kamikaze_paths, dotio::Layer::recover_paths, dotio::Layer::hiding_hits})
        CHECK_MESSAGE(application.layers.selected(part), "PATHS part " << int(part) << " is off");
    CHECK_FALSE(application.ghost);
    // Every check row of the LAYERS section the clicks leave open is on, but AIDS.
    bool in_layers = false;
    int layers = 0;
    for (const auto &row : application.debug_entries()) {
        if (row.depth == 0)
            in_layers = row.label == "LAYERS";
        else if (in_layers) {
            ++layers;
            CHECK_MESSAGE(
                (row.kind == kinetra::DebugEntryKind::check && row.active() == (row.label != "AIDS")),
                row.label << " is not as clicked");
        }
    }
    // VELOCITY, FORCES with its four parts, AIDS, PATHS with its four, and the four layers below.
    CHECK_MESSAGE(layers == 16, "the clicks cover every row of LAYERS");
}

TEST_CASE("the Demo debug click opens the motion section of a new session's menu") {
    demo::Application application(demo::default_agent_count, capture::capture_seed);
    demo::DebugChoices choices;
    const auto closed = demo::debug_menu(application, choices);
    REQUIRE_NOTHROW(capture::apply_menu_click(closed, capture::demo_motion_click, "Demo"));
    const auto open = demo::debug_menu(application, choices);
    REQUIRE(open.size() > 4);
    CHECK(open[2].label == "MOTION");
    CHECK(open[2].active());
    CHECK(open[3].label == "AVOIDANCE");
}

TEST_CASE("apply_menu_click runs the first row with the label, and rejects a missing one or one without an "
          "action") {
    int resets = 0, second = 0;
    float speed = 1;
    const std::vector<kinetra::DebugEntry> menu{{.label = "RESET", .action = [&] { ++resets; }},
                                                kinetra::debug_number("SPEED", speed, {0, 2, 1}),
                                                {.label = "RESET", .action = [&] { ++second; }}};
    CHECK_NOTHROW(capture::apply_menu_click(menu, "RESET", "test"));
    CHECK(resets == 1);
    CHECK(second == 0);
    CHECK_THROWS_AS(capture::apply_menu_click(menu, "RESTART", "test"), std::runtime_error);
    CHECK_THROWS_AS(capture::apply_menu_click(menu, "SPEED", "test"), std::runtime_error);
    CHECK(resets == 1);
}

namespace {
/// A Dotio world without walls or enemies, and a camera on its player at clip size and the
/// game's own zoom: one legacy pixel is one screen pixel, and the view reaches 480 legacy
/// pixels to the sides and 270 up and down.
struct OpenDotioWorld {
    dotio::Application application{capture::capture_seed};
    kinetra::Camera2D camera;

    OpenDotioWorld() {
        world().grid().fill(0);
        for (auto &enemy : world().get_enemies())
            enemy.is_active = false;
        camera.viewport = {960, 540};
        camera.pixels_per_unit = 25;
        camera.position = dotio::to_world(player().body.position);
    }
    dotio::Simulation &world() { return application.simulation(); }
    dotio::Player &player() { return world().get_player(); }
    /// Puts the enemy of pool slot `slot` at `offset` from the player, alive and simulated.
    dotio::Enemy &place(int slot, kinetra::Vec2 offset, kinetra::Vec2 velocity = {}) {
        auto &enemy = world().get_enemies()[static_cast<std::size_t>(slot)];
        enemy.reset();
        enemy.frozen = false;
        enemy.body.position = player().body.position + offset;
        enemy.body.velocity = velocity;
        return enemy;
    }
    /// Blocks the grid cell that holds the point at `offset` from the player.
    void wall(kinetra::Vec2 offset) {
        const auto point = player().body.position + offset;
        world().grid().set_cell(int(point.y / dotio::Grid::cell_size), int(point.x / dotio::Grid::cell_size),
                                1);
    }
};
} // namespace

TEST_CASE("lead_offset aims where a bolt meets a moving target, and at the target when it cannot") {
    constexpr float bolt = 6;
    SUBCASE("a resting target is aimed at directly") {
        const auto aim = capture::lead_offset({300, -40}, {}, bolt);
        CHECK(aim.x == doctest::Approx(300));
        CHECK(aim.y == doctest::Approx(-40));
    }
    SUBCASE("a crossing target is led to the point both reach at the same time") {
        const kinetra::Vec2 offset{300, 0}, velocity{0, 2};
        const auto aim = capture::lead_offset(offset, velocity, bolt);
        CHECK(aim.x == doctest::Approx(300));
        CHECK(aim.y > 0);
        // The target needs as long to its part of the way as the bolt to the whole.
        const float target_ticks = (aim.y - offset.y) / velocity.y;
        CHECK(kinetra::length(aim) / bolt == doctest::Approx(target_ticks));
    }
    SUBCASE("a target that outruns the bolt is aimed at directly") {
        const auto aim = capture::lead_offset({300, 0}, {7, 0}, bolt);
        CHECK(aim.x == doctest::Approx(300));
        CHECK(aim.y == doctest::Approx(0));
    }
    SUBCASE("a flight longer than the longest lead is not led") {
        // 5 px per tick closing speed against 600 px: 120 ticks.
        const auto aim = capture::lead_offset({600, 0}, {1, 0}, bolt);
        CHECK(600 / (bolt - 1) > capture::longest_lead_ticks);
        CHECK(aim.x == doctest::Approx(600));
    }
    SUBCASE("a target as fast as the bolt is caught only when it comes closer") {
        const auto approaching = capture::lead_offset({300, 0}, {-bolt, 0}, bolt);
        CHECK(approaching.x == doctest::Approx(150));
        const auto fleeing = capture::lead_offset({300, 0}, {bolt, 0}, bolt);
        CHECK(fleeing.x == doctest::Approx(300));
    }
}

TEST_CASE("the scripted Dotio player targets the nearest enemy it can see") {
    OpenDotioWorld world;
    CHECK(capture::dotio_target(world.application, world.camera) == nullptr);
    CHECK_FALSE(capture::dotio_aim(world.application, world.camera).has_value());

    auto &far = world.place(0, {300, 0});
    CHECK(capture::dotio_target(world.application, world.camera) == &far);
    // Nearer candidates that do not count: behind a wall, frozen, dead, and off screen.
    auto &hidden = world.place(1, {-200, 0});
    world.wall({-100, 0});
    world.place(2, {0, 120}).frozen = true;
    world.place(3, {0, -120}).is_active = false;
    world.place(4, {0, 280});
    CHECK(capture::dotio_target(world.application, world.camera) == &far);

    // Without the wall the hidden enemy is the nearest in sight.
    world.world().grid().fill(0);
    CHECK(capture::dotio_target(world.application, world.camera) == &hidden);
}

TEST_CASE("the scripted Dotio player does not shoot through a crate") {
    OpenDotioWorld world;
    // Twice as wide a view as the game's own, so the room's crate and the cell behind it fit.
    world.camera.pixels_per_unit = 12.5f;
    const auto player = world.player().body.position;
    const dotio::Simulation &read_only = world.world();
    REQUIRE_FALSE(read_only.get_objects().empty());
    kinetra::Vec2 crate{};
    float nearest = 400;
    for (const auto &object : read_only.get_objects())
        if (const auto offset = object.body.position - player; kinetra::length(offset) < nearest) {
            crate = offset;
            nearest = kinetra::length(offset);
        }
    REQUIRE_MESSAGE(nearest < 400, "the seeded world has no crate near the player's start");
    // Behind the crate on the same line, and as far away to the other side.
    world.place(0, crate * 1.4f);
    auto &open = world.place(1, crate * -1.5f);
    CHECK(capture::dotio_target(world.application, world.camera) == &open);
}

TEST_CASE("dotio_bolt_speed is the speed of the bolt the player fires") {
    OpenDotioWorld world;
    auto &player = world.player();
    for (const int kills : {1, 40}) {
        CAPTURE(kills);
        player.kills = kills;
        player.cooldown = 0;
        for (auto &bolt : world.world().get_bolts())
            bolt.is_active = false;
        player.shoot(player.body.position + kinetra::Vec2{100, 0}, true);
        float fired = 0;
        for (auto &bolt : world.world().get_bolts())
            if (bolt.is_active)
                fired = kinetra::length(bolt.body.velocity);
        CHECK(fired == doctest::Approx(capture::dotio_bolt_speed(player)));
    }
}

TEST_CASE("dotio_aim points at the target on screen, ahead of one that moves, inside the window") {
    OpenDotioWorld world;
    auto &enemy = world.place(0, {300, 0});
    auto aim = capture::dotio_aim(world.application, world.camera);
    REQUIRE(aim.has_value());
    CHECK(aim->x == doctest::Approx(480 + 300));
    CHECK(aim->y == doctest::Approx(270));

    // Legacy Y points down, as the screen's does: a target moving down is led downward.
    enemy.body.velocity = {0, 2};
    aim = capture::dotio_aim(world.application, world.camera);
    REQUIRE(aim.has_value());
    CHECK(aim->x == doctest::Approx(480 + 300));
    CHECK(aim->y > 270 + 50);

    // A lead that runs past the window's edge stops at the edge.
    enemy.body.position = world.player().body.position + kinetra::Vec2{460, 0};
    enemy.body.velocity = {0.5f, 0};
    aim = capture::dotio_aim(world.application, world.camera);
    REQUIRE(aim.has_value());
    CHECK(aim->x == doctest::Approx(960));
}

TEST_CASE("dotio_recovery_in_view finds a recovering enemy on screen, inside the margin") {
    OpenDotioWorld world;
    auto &enemy = world.place(0, {300, 0});
    CHECK_FALSE(capture::dotio_recovery_in_view(world.application, world.camera, 0));
    enemy.enter<dotio::Recover>();
    CHECK(capture::dotio_recovery_in_view(world.application, world.camera, 0));
    // 180 pixels from the right edge of the 960-pixel window.
    CHECK(capture::dotio_recovery_in_view(world.application, world.camera, 170));
    CHECK_FALSE(capture::dotio_recovery_in_view(world.application, world.camera, 190));
    enemy.body.position = world.player().body.position + kinetra::Vec2{0, 400};
    CHECK_FALSE(capture::dotio_recovery_in_view(world.application, world.camera, 0));
}

namespace {
constexpr kinetra::Color white{1, 1, 1};

/// Whether `color` is the gray `level` in every channel, within one step of eight bits.
bool is_gray(kinetra::Color color, float level) {
    const auto near = [level](float channel) { return std::abs(channel - level) <= 1.5f / 255; };
    return near(color.r) && near(color.g) && near(color.b);
}
} // namespace

TEST_CASE("a canvas fills, blends and clips at its edges") {
    capture::Canvas canvas(8, 6);
    REQUIRE(canvas.rgb.size() == 8 * 6 * 3);
    capture::fill(canvas, {2, 1}, {3, 2}, {1, 0, 0});
    CHECK(canvas.pixel(2, 1).r == 1);
    CHECK(canvas.pixel(4, 2).r == 1);
    CHECK_MESSAGE(canvas.pixel(5, 2).r == 0, "the right edge is not part of the rectangle");
    CHECK_MESSAGE(canvas.pixel(2, 3).r == 0, "the bottom edge is not part of the rectangle");
    // Half-transparent blue over the red pixel mixes the two.
    capture::fill(canvas, {2, 1}, {1, 1}, {0, 0, 1, 0.5f});
    CHECK(canvas.pixel(2, 1).r == doctest::Approx(0.5).epsilon(0.02));
    CHECK(canvas.pixel(2, 1).b == doctest::Approx(0.5).epsilon(0.02));
    CHECK_NOTHROW(capture::fill(canvas, {-5, -5}, {100, 100}, {0, 1, 0}));
    CHECK(canvas.pixel(0, 0).g == 1);
    CHECK(canvas.pixel(7, 5).g == 1);
    CHECK_THROWS_AS(canvas.pixel(8, 0), std::out_of_range);
    CHECK_THROWS_AS(canvas.pixel(0, -1), std::out_of_range);
    CHECK_THROWS_AS(capture::Canvas(0, 4), std::invalid_argument);
}

TEST_CASE("canvas text draws the bitmap font in squares of its scale") {
    capture::Canvas canvas(40, 20);
    // I is 01110 on its top row and 00100 on the next one.
    capture::draw_text(canvas, "I", {2, 3}, 2, white);
    CHECK(canvas.pixel(2, 3).r == 0);
    CHECK(canvas.pixel(2 + 2, 3).r == 1);
    CHECK(canvas.pixel(2 + 3 * 2 + 1, 3 + 1).r == 1);
    CHECK(canvas.pixel(2 + 4 * 2, 3).r == 0);
    CHECK(canvas.pixel(2 + 2, 3 + 2).r == 0);
    CHECK(canvas.pixel(2 + 2 * 2, 3 + 2).r == 1);
    CHECK(capture::text_width("AB", 2) == (2 * 6 - 1) * 2);
    CHECK(capture::text_width("", 3) == 0);
    CHECK_NOTHROW(capture::draw_text(canvas, "CLIPPED AT THE EDGE", {30, 15}, 3, white));
}

TEST_CASE("the pointer hangs from its tip: a dark outline around a light body") {
    capture::Canvas canvas(60, 60);
    capture::fill(canvas, {0, 0}, {60, 60}, {0.5f, 0.5f, 0.5f});
    capture::draw_pointer(canvas, {10, 10});
    CHECK_MESSAGE(is_gray(canvas.pixel(10, 10), 0), "the tip is outline");
    // Fifth row of the shape: outline, three cells of body, outline; two pixels per cell.
    CHECK_MESSAGE(is_gray(canvas.pixel(10 + 2, 10 + 8), 1), "the body is light");
    CHECK_MESSAGE(is_gray(canvas.pixel(10 + 8, 10 + 8), 0), "the outline closes the body");
    CHECK_MESSAGE(is_gray(canvas.pixel(9, 10), 0.5f), "nothing is drawn left of the tip");
    CHECK_MESSAGE(is_gray(canvas.pixel(10 + capture::pointer_width, 10), 0.5f), "nor beyond its width");
    CHECK_NOTHROW(capture::draw_pointer(canvas, {55, 55}));
}

TEST_CASE("a ring covers its rim and leaves its middle and its surroundings alone") {
    capture::Canvas canvas(80, 80);
    capture::draw_ring(canvas, {40, 40}, 20, 4, white);
    CHECK(canvas.pixel(40 + 18, 40).r > 0.9f);
    CHECK(canvas.pixel(40, 40 - 18).r > 0.9f);
    CHECK(canvas.pixel(40, 40).r == 0);
    CHECK(canvas.pixel(40 + 10, 40).r == 0);
    CHECK(canvas.pixel(40 + 25, 40).r == 0);
}

TEST_CASE("a keycap is as wide as its label needs and fades with its strength") {
    CHECK(capture::keycap_width("W") == capture::text_width("W", 2) + 2 * capture::keycap_padding);
    CHECK(capture::keycap_width("SHIFT") > capture::keycap_width("W"));
    capture::Canvas full(120, 60), half(120, 60), none(120, 60);
    capture::draw_keycap(full, "W", {4, 4}, 1);
    capture::draw_keycap(half, "W", {4, 4}, 0.5f);
    capture::draw_keycap(none, "W", {4, 4}, 0);
    CHECK(full.pixel(4, 4).b > half.pixel(4, 4).b);
    CHECK(half.pixel(4, 4).b > 0);
    CHECK(none.pixel(4, 4).b == 0);
    CHECK_MESSAGE(full.pixel(4 + capture::keycap_width("W"), 4).b == 0, "nothing beyond the cap's width");
    CHECK_MESSAGE(full.pixel(4, 4 + capture::keycap_height).b == 0, "nothing below its height");
}

TEST_CASE("dimming scales the brightness of every pixel") {
    capture::Canvas canvas(4, 4);
    capture::fill(canvas, {0, 0}, {4, 4}, white);
    capture::dim(canvas, 0.5f);
    CHECK(is_gray(canvas.pixel(3, 3), 0.5f));
    capture::dim(canvas, 0);
    CHECK(is_gray(canvas.pixel(0, 0), 0));
}

TEST_CASE("the minimum jerk profile starts and ends at rest and never goes back") {
    CHECK(capture::minimum_jerk(0) == 0);
    CHECK(capture::minimum_jerk(1) == 1);
    CHECK(capture::minimum_jerk(0.5) == doctest::Approx(0.5));
    CHECK_MESSAGE(capture::minimum_jerk(0.1) < 0.02, "a move starts slowly");
    CHECK_MESSAGE(capture::minimum_jerk(0.9) > 0.98, "and ends slowly");
    CHECK(capture::minimum_jerk(-1) == 0);
    CHECK(capture::minimum_jerk(2) == 1);
    double previous = 0;
    for (int i = 1; i <= 100; ++i) {
        const double progress = capture::minimum_jerk(i / 100.0);
        CHECK(progress >= previous);
        previous = progress;
    }
}

TEST_CASE("a pointer path starts and ends on its points and stays near the straight line") {
    std::mt19937 random(7);
    const kinetra::Vec2 from{100, 100}, to{900, 500};
    const auto path = capture::plan_pointer_path(from, to, random);
    CHECK(path.at(0) == from);
    CHECK(path.at(-1) == from);
    CHECK(path.at(path.duration) == to);
    CHECK(path.at(path.duration + 5) == to);
    const float distance = kinetra::length(to - from);
    const kinetra::Vec2 along = (to - from) / distance;
    float covered = 0;
    for (int i = 1; i <= 60; ++i) {
        const kinetra::Vec2 offset = path.at(path.duration * i / 60) - from;
        const float progress = kinetra::dot(offset, along);
        CHECK_MESSAGE(progress >= covered - 0.001f, "the pointer went back at step " << i);
        covered = progress;
        // A quadratic curve leaves the straight line by at most half its control point's offset.
        const float sideways = std::abs(kinetra::dot(offset, kinetra::perpendicular(along)));
        CHECK(sideways <= distance * capture::largest_bend / 2 + 0.01f);
    }
}

TEST_CASE("a longer way takes longer, within limits, and no way takes no time") {
    std::mt19937 random(7);
    const auto near = capture::plan_pointer_path({0, 0}, {50, 0}, random);
    const auto middle = capture::plan_pointer_path({0, 0}, {400, 0}, random);
    const auto far = capture::plan_pointer_path({0, 0}, {1600, 0}, random);
    CHECK(near.duration < middle.duration);
    CHECK(middle.duration < far.duration);
    for (const auto &path : {near, middle, far}) {
        CHECK(path.duration >= capture::shortest_move);
        CHECK(path.duration <= capture::longest_move);
    }
    const auto none = capture::plan_pointer_path({30, 40}, {30, 40}, random);
    CHECK(none.duration == 0);
    CHECK(none.at(0).x == 30);
    CHECK(none.at(1).y == 40);
}

TEST_CASE("pointer paths repeat for a seed and bend otherwise for another") {
    std::mt19937 first(42), again(42), other(43);
    const auto a = capture::plan_pointer_path({0, 0}, {800, 300}, first);
    const auto b = capture::plan_pointer_path({0, 0}, {800, 300}, again);
    const auto c = capture::plan_pointer_path({0, 0}, {800, 300}, other);
    CHECK(a.control == b.control);
    CHECK(a.control != c.control);
    CHECK(a.duration == c.duration);
}

/// A canvas of `width` × 2 pixels whose first pixel has red `value`, so frames can be told apart.
static capture::Canvas numbered_frame(int width, std::uint8_t value) {
    capture::Canvas frame(width, 2);
    frame.rgb[0] = value;
    return frame;
}

TEST_CASE("a clip recorder keeps every n-th frame from its start, numbered from 1, with the rate") {
    const auto directory =
        std::filesystem::temp_directory_path() /
        ("clip-recorder-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    {
        capture::ClipRecorder recorder(directory, 4, 15);
        // Read as a number: the file is text, which Windows ends with \r\n.
        int rate = 0;
        std::ifstream(directory / "framerate") >> rate;
        CHECK(rate == 15);
        for (std::uint8_t frame = 0; frame < 3; ++frame)
            recorder.record(numbered_frame(3, frame));
        CHECK_MESSAGE(recorder.written() == 0, "Frames before start() are dropped");
        recorder.start();
        for (std::uint8_t frame = 10; frame < 19; ++frame)
            recorder.record(numbered_frame(3, frame));
        CHECK(recorder.written() == 3);
        recorder.stop();
        recorder.record(numbered_frame(3, 99));
        CHECK(recorder.written() == 3);
        recorder.start();
        recorder.record(numbered_frame(3, 50));
        CHECK_MESSAGE(recorder.written() == 4, "A new start keeps its first frame");
    }
    // Frames 10, 14 and 18 after the start, then the first after the second start, as files 1 to 4.
    // The PNG writer's own case checks the pixels; the files are told apart by their bytes.
    const auto expected = [](std::uint8_t value) {
        const auto path = temporary_file("clip-recorder-expected");
        capture::write_png(path, 3, 2, numbered_frame(3, value).rgb);
        const auto bytes = read_file(path);
        std::filesystem::remove(path);
        return bytes;
    };
    const std::uint8_t kept[]{10, 14, 18, 50};
    for (int file = 1; file <= 4; ++file) {
        const auto name = "frame-000" + std::to_string(file) + ".png";
        CAPTURE(name);
        CHECK(read_file(directory / name) == expected(kept[file - 1]));
    }
    CHECK_FALSE(std::filesystem::exists(directory / "frame-0005.png"));
    CHECK_THROWS_AS(capture::ClipRecorder(directory, 0, 15), std::invalid_argument);
    CHECK_THROWS_AS(capture::ClipRecorder(directory, 4, 0), std::invalid_argument);
    std::filesystem::remove_all(directory);
}

TEST_CASE("speech_seconds leaves room for a voice of fifteen characters a second, and a second for a word") {
    CHECK(capture::speech_seconds("Hi.") == 1);
    const std::string line(150, 'a');
    // The slowest voice the tour is made for needs ten seconds for this line; a far longer wait
    // would leave the picture silent.
    CHECK(capture::speech_seconds(line) > 150 / 15.0);
    CHECK(capture::speech_seconds(line) < 150 / 13.0);
    CHECK(capture::speech_seconds(line + line) > 2 * 150 / 15.0);
}

TEST_CASE("drawable takes printable ASCII and refuses a character outside it") {
    CHECK(capture::drawable("Demo: a world that walks"));
    CHECK(capture::drawable("i4sim: profiles, planners and traffic"));
    CHECK(capture::drawable(""));
    CHECK(capture::drawable("What is next?"));
    CHECK(capture::drawable("100% deterministic"));
    CHECK_FALSE(capture::drawable("caf\xC3\xA9"));
    CHECK_FALSE(capture::drawable("two\tcolumns"));
}

TEST_CASE("a narration keeps a line's frames free for the voice and knows when it is free again") {
    capture::Narration narration(60);
    CHECK(narration.voice_free() == 0);
    const std::string text = "Three small worlds, built on one engine.";
    const long frames = narration.speak(30, text);
    CHECK(frames == static_cast<long>(std::ceil(capture::speech_seconds(text) * 60)));
    CHECK(narration.voice_free() == 30 + frames);
    CHECK_THROWS_AS(narration.speak(30 + frames - 1, "Too early."), std::logic_error);
    CHECK_NOTHROW(narration.speak(30 + frames, "On time."));

    const auto transcript = narration.partial(2000);
    REQUIRE(transcript.lines.size() == 2);
    CHECK(transcript.lines[0].frame == 30);
    CHECK(transcript.lines[0].frames == frames);
    CHECK(transcript.lines[0].text == text);
    CHECK(transcript.lines[1].frame == 30 + frames);
}

TEST_CASE("a narration rejects text a voice or the font cannot handle, and chapters out of order") {
    using capture::Audience;
    CHECK_THROWS_AS(capture::Narration(0), std::invalid_argument);
    capture::Narration narration(60);
    CHECK_THROWS_AS(narration.speak(0, ""), std::invalid_argument);
    CHECK_THROWS_AS(narration.speak(0, "caf\xC3\xA9"), std::invalid_argument);
    CHECK_THROWS_AS(narration.speak(0, "two\nlines"), std::invalid_argument);
    CHECK_THROWS_AS(narration.begin_chapter(0, "", "No title.", Audience::everyone), std::invalid_argument);
    // The chapter card draws the title with the bitmap font, which has printable ASCII only.
    CHECK_THROWS_AS(narration.begin_chapter(0, "Caf\xC3\xA9", "", Audience::everyone), std::invalid_argument);
    CHECK_THROWS_AS(narration.begin_chapter(0, "Opening", "caf\xC3\xA9", Audience::everyone),
                    std::invalid_argument);
    CHECK_MESSAGE(narration.partial(1).chapters.empty(), "A rejected chapter is not kept");

    narration.begin_chapter(600, "Opening", "What the video shows.", Audience::everyone);
    CHECK_THROWS_AS(narration.begin_chapter(599, "Earlier", "", Audience::everyone), std::logic_error);
    narration.begin_chapter(1200, "Deeper", "", Audience::programmers);
    const auto transcript = narration.partial(1800);
    REQUIRE(transcript.chapters.size() == 2);
    CHECK(transcript.chapters[0].title == "Opening");
    CHECK(transcript.chapters[0].summary == "What the video shows.");
    CHECK(transcript.chapters[0].audience == Audience::everyone);
    CHECK(transcript.chapters[1].frame == 1200);
    CHECK(transcript.chapters[1].audience == Audience::programmers);
}

/// A narration at 60 frames a second with a chapter at each of `starts`.
static capture::Narration narration_with_chapters(std::initializer_list<long> starts) {
    capture::Narration narration(60);
    for (const long start : starts)
        narration.begin_chapter(start, "Chapter", "", capture::Audience::everyone);
    return narration;
}

TEST_CASE("a finished narration makes a chapter list: three chapters from frame 0 of ten seconds each") {
    const auto transcript = narration_with_chapters({0, 600, 1200}).finish(1800);
    CHECK(transcript.frames_per_second == 60);
    CHECK(transcript.frames == 1800);
    CHECK(transcript.chapters.size() == 3);

    CHECK_THROWS_AS(narration_with_chapters({}).finish(1800), std::runtime_error);
    CHECK_THROWS_AS(narration_with_chapters({0, 600}).finish(1800), std::runtime_error);
    CHECK_THROWS_AS(narration_with_chapters({1, 601, 1201}).finish(1801), std::runtime_error);
    CHECK_THROWS_AS(narration_with_chapters({0, 599, 1200}).finish(1800), std::runtime_error);
    CHECK_THROWS_AS(narration_with_chapters({0, 600, 1200}).finish(1799), std::runtime_error);
    // A tour cut short on purpose still gets what it has.
    CHECK(narration_with_chapters({0, 600}).partial(700).chapters.size() == 2);

    auto spoken = narration_with_chapters({0, 600, 1200});
    const long frames = spoken.speak(1700, "The voice needs more than the hundred frames that are left.");
    REQUIRE(frames > 100);
    CHECK_THROWS_AS(spoken.finish(1800), std::runtime_error);
    CHECK_NOTHROW(spoken.finish(1700 + frames));
}

TEST_CASE("to_json writes the chapters and lines with their seconds, and escapes quotes and backslashes") {
    capture::Narration narration(60);
    narration.begin_chapter(0, "Opening", "It says \"hello\".", capture::Audience::everyone);
    narration.begin_chapter(90, "Deeper", "A back\\slash.", capture::Audience::programmers);
    narration.speak(30, "Hi.");
    CHECK(capture::to_json(narration.partial(120)) == R"({
  "frames_per_second": 60,
  "frames": 120,
  "chapters": [
    {"frame": 0, "seconds": 0.000, "title": "Opening", "audience": "everyone", "summary": "It says \"hello\"."},
    {"frame": 90, "seconds": 1.500, "title": "Deeper", "audience": "programmers", "summary": "A back\\slash."}
  ],
  "lines": [
    {"frame": 30, "seconds": 0.500, "slot_seconds": 1.000, "text": "Hi."}
  ]
}
)");
    CHECK(capture::to_json(capture::Narration(30).partial(1)) == R"({
  "frames_per_second": 30,
  "frames": 1,
  "chapters": [
  ],
  "lines": [
  ]
}
)");
}

TEST_CASE("the tour's parts are the expected list, and a name outside it is rejected") {
    const auto parts = capture::tour_parts();
    const std::vector<std::string> names(parts.begin(), parts.end());
    CHECK(names ==
          std::vector<std::string>{"opening", "demo", "scenarios", "dotio", "i4sim", "evo", "closing"});
    CHECK_NOTHROW(capture::require_tour_parts(names));
    CHECK_NOTHROW(capture::require_tour_parts({}));
    const std::vector<std::string> unknown{"demo", "credits"};
    CHECK_THROWS_WITH_AS(capture::require_tour_parts(unknown), "The tour has no part credits",
                         std::invalid_argument);
}

namespace {
/// Seconds of the long frame in the tick case: at Demo's real-time UPS of 120 and Dotio's of
/// 60 it owes more ticks than a new kinetra::TickBudget's first guess of 64, so the guess, and
/// not the clock, decides how many run unless the session runs every due tick.
constexpr double long_frame = 2;
/// Ticks a new kinetra::TickBudget allows before it measured any (its default first guess).
constexpr std::uint64_t first_budget = 64;

/// Ticks Demo's `session` runs in one long_frame.
std::uint64_t demo_frame_ticks(demo::Session &session) {
    kinetra::Camera2D camera;
    session.advance(long_frame, {}, camera);
    return session.application().ticks_run();
}

/// Ticks Dotio's `session` runs in one long_frame.
std::uint64_t dotio_frame_ticks(dotio::Session &session) {
    kinetra::Camera2D camera;
    session.advance(long_frame, {}, camera);
    return session.application().ticks_run();
}
} // namespace

TEST_CASE("lasting_evo_creature takes the highest ranked creature that outlives the given time") {
    // A meadow in which living costs nothing, so its founders all reach old age, run until
    // they are near the end of their lives with the children of those that ate beside them.
    evo::WorldSettings settings;
    settings.rest_cost = settings.speed_cost = settings.call_cost = 0;
    std::mt19937 random(7);
    const std::vector<evo::Founder> founders{{.brain = evo::Brain::random(random, 0.6f)}};
    evo::World world(settings, 7, founders);
    constexpr float lived = 80, explained = 30;
    const auto ticks = [&](float seconds) { return static_cast<int>(seconds / settings.tick_seconds); };
    for (int tick = 0; tick < ticks(lived); ++tick)
        world.tick();
    const auto by_age = [](const evo::Creature &creature) { return std::optional(creature.age); };
    const auto creature = [&](std::uint32_t id) -> const evo::Creature * {
        const auto found = std::ranges::find(world.creatures(), id, &evo::Creature::id);
        return found == world.creatures().end() ? nullptr : &*found;
    };

    // With no time to outlive, the highest ranked creature is taken: a founder.
    const auto oldest = capture::lasting_evo_creature(world, 0, by_age);
    REQUIRE(oldest);
    REQUIRE(creature(*oldest));
    CHECK(creature(*oldest)->age + explained > settings.lifespan);
    // Asked for one that lasts, it passes that founder over, which dies of age first.
    const auto lasting = capture::lasting_evo_creature(world, explained, by_age);
    REQUIRE(lasting);
    REQUIRE(creature(*lasting));
    CHECK(*lasting != *oldest);
    CHECK(creature(*lasting)->age + explained < settings.lifespan);
    // It is the highest ranked of those that last: nothing older is alive at the end.
    const float chosen_age = creature(*lasting)->age;
    std::vector<std::uint32_t> older;
    for (const auto &other : world.creatures())
        if (other.age > chosen_age)
            older.push_back(other.id);
    CHECK_FALSE(older.empty());

    // The world itself, run on, bears the forecast out; asking changed nothing in it.
    for (int tick = 0; tick < ticks(explained); ++tick)
        world.tick();
    CHECK(creature(*lasting));
    CHECK_FALSE(creature(*oldest));
    for (const auto id : older)
        CHECK_FALSE(creature(id));

    CHECK_FALSE(capture::lasting_evo_creature(world, 5,
                                              [](const evo::Creature &) { return std::optional<float>(); }));
    CHECK_THROWS_AS(capture::lasting_evo_creature(world, -1, by_age), std::invalid_argument);
}

TEST_CASE("a captured session runs every tick that falls due, not what its tick budget guesses") {
    // The budget is the ticks that fit in a share of the frame at the cost earlier ticks took
    // in wall-clock time, which differs per run; the capture tool turns it off, so a picture
    // does not depend on how busy the machine is.
    const auto due = static_cast<std::uint64_t>(long_frame * double(demo::real_time_ups));
    REQUIRE(due > first_budget);

    const auto budgeted = demo::create_session(4, capture::capture_seed, demo::Scenario::terrain);
    CHECK_FALSE(budgeted->runs_every_due_tick());
    CHECK(demo_frame_ticks(*budgeted) == first_budget);
    const auto captured = demo::create_session(4, capture::capture_seed, demo::Scenario::terrain);
    capture::run_every_due_tick(captured.get());
    CHECK(captured->runs_every_due_tick());
    CHECK(demo_frame_ticks(*captured) == due);
    CHECK(demo_frame_ticks(*captured) == due);

    // Dotio's world is a singleton: one session at a time.
    std::uint64_t dotio_budgeted = 0;
    {
        const auto session = dotio::create_session(capture::capture_seed, dotio::default_difficulty);
        dotio_budgeted = dotio_frame_ticks(*session);
    }
    CHECK(dotio_budgeted == first_budget);
    const auto dotio = dotio::create_session(capture::capture_seed, dotio::default_difficulty);
    capture::run_every_due_tick(dotio.get());
    CHECK(dotio_frame_ticks(*dotio) ==
          static_cast<std::uint64_t>(long_frame * double(dotio::Application::real_time_ups)));

    // i4sim's session shows no tick count; the flag is what the capture tool sets.
    const auto directory = i4sim::default_blueprint_directory();
    const auto factory = i4sim::create_session(capture::capture_seed, directory,
                                               directory / std::string(capture::i4sim_capture_blueprint));
    capture::run_every_due_tick(factory.get());
    CHECK(factory->runs_every_due_tick());

    // The tour asks with no session while the launcher's menu shows.
    CHECK_NOTHROW(capture::run_every_due_tick(nullptr));
}
