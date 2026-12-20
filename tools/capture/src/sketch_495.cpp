#include "capture/png.h"
#include "i4sim/blueprint/blueprint.h"
#include "i4sim/blueprint/scenario.h"
#include "i4sim/presentation/detail/world_view.h"
#include "i4sim/simulation/run_report.h"
#include "i4sim/simulation/simulation.h"

#include <kinetra/runtime/bitmap_text.h>
#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/overlay_style.h>
#include <kinetra/view/ui/theme.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace {
using kinetra::Color;
using kinetra::Vec2;
namespace fs = std::filesystem;

struct Half {
    i4sim::Simulation simulation;
    std::string label;
    kinetra::Camera2D camera{};
};

i4sim::Simulation make(const fs::path &blueprint, std::uint32_t seed, bool guarantee) {
    i4sim::Simulation simulation(i4sim::load_blueprint(blueprint), seed);
    if (const auto scenario = i4sim::load_scenario(blueprint))
        i4sim::apply_scenario(*scenario, simulation);
    auto settings = simulation.motion_settings();
    settings.profile = i4sim::SteeringProfile::reciprocal;
    settings.geometry.guaranteed_avoidance = guarantee;
    simulation.configure_motion(settings);
    simulation.updates_per_second(200);
    simulation.run();
    return simulation;
}

std::size_t fingerprint(const i4sim::Simulation &simulation) {
    std::ostringstream out;
    simulation.store(out);
    return std::hash<std::string>{}(out.str());
}

void probe(const fs::path &blueprint, std::uint64_t ticks) {
    auto a = make(blueprint, 42, false), b = make(blueprint, 42, true);
    auto alone_a = make(blueprint, 42, false), alone_b = make(blueprint, 42, true);
    using clock = std::chrono::steady_clock;
    auto started = clock::now();
    for (std::uint64_t i = 0; i < ticks; ++i)
        alone_a.tick();
    const double one = std::chrono::duration<double>(clock::now() - started).count();
    for (std::uint64_t i = 0; i < ticks; ++i)
        alone_b.tick();
    started = clock::now();
    for (std::uint64_t i = 0; i < ticks; ++i) {
        a.tick();
        b.tick();
    }
    const double two = std::chrono::duration<double>(clock::now() - started).count();
    std::cout << blueprint.filename().string() << ": same as alone A " << (fingerprint(a) == fingerprint(alone_a))
              << " B " << (fingerprint(b) == fingerprint(alone_b)) << ", A!=B "
              << (fingerprint(a) != fingerprint(b)) << "; one sim " << 1000 * one / double(ticks)
              << " ms/tick, both " << 1000 * two / double(ticks) << " ms/tick; at 200 ups both cost "
              << 200 * 1000 * two / double(ticks) / 60 << " ms per 60 Hz frame; completed " << a.production().completed()
              << "/" << b.production().completed() << " collisions " << i4sim::run_report(a).collisions << "/"
              << i4sim::run_report(b).collisions << " ticks " << a.ticks() << " running " << a.running() << "\n";
}

const kinetra::ui::Palette &palette() {
    static const kinetra::ui::Palette colors = kinetra::ui::default_theme().colors;
    return colors;
}

void text(kinetra::Runtime &runtime, std::string_view line, Vec2 at, float scale, Color color) {
    kinetra::draw_text(runtime, line, kinetra::overlay::snapped(at), scale, color);
}
float width(std::string_view line, float scale) {
    return kinetra::text_width(line) * scale;
}
void box(kinetra::Runtime &runtime, Vec2 corner, Vec2 size, Color fill, Color edge) {
    kinetra::overlay::draw_rectangle(runtime, corner, size, fill);
    kinetra::overlay::draw_outline(runtime, corner, size, 1, edge);
}
void button(kinetra::Runtime &runtime, Vec2 corner, Vec2 size, std::string_view label, bool lit,
            float scale = 1) {
    kinetra::overlay::draw_text_button(runtime, corner, size, label, scale, lit);
}

void fit(kinetra::Camera2D &camera, Vec2 viewport, Vec2 floor, float reserved) {
    camera.viewport = viewport;
    camera.position = {floor.x / 2, -floor.y / 2};
    camera.pixels_per_unit = std::min(viewport.x / floor.x, (viewport.y - reserved) / floor.y) * 0.94f;
}

void draw_half(kinetra::Runtime &runtime, Half &half, kinetra::ui::Rect rect, float reserved) {
    fit(half.camera, rect.size, half.simulation.blueprint().dimension, reserved);
    runtime.draw_into(rect, half.camera, [&] {
        runtime.begin(i4sim::world_background);
        i4sim::draw_world(runtime, half.simulation, i4sim::ViewLayers::none(), std::nullopt);
    });
}

struct Numbers {
    std::string name;
    double a{}, b{};
    bool lower_better{true};
};

std::vector<Numbers> numbers(const Half &a, const Half &b) {
    const auto ra = i4sim::run_report(a.simulation), rb = i4sim::run_report(b.simulation);
    return {{"COMPLETED", double(ra.completed), double(rb.completed), false},
            {"COLLISIONS", double(ra.collisions), double(rb.collisions)},
            {"CONTACT TICKS", double(ra.contact_ticks), double(rb.contact_ticks)},
            {"SAFETY STOPS", double(ra.safety_stops), double(rb.safety_stops)},
            {"WAITING %", 100 * ra.waiting_share, 100 * rb.waiting_share}};
}
std::string shown(double value) {
    char out[32];
    std::snprintf(out, sizeof out, value == double(std::uint64_t(value)) ? "%.0f" : "%.1f", value);
    return out;
}

Color side_a() {
    return palette().categories[0];
}
Color side_b() {
    return palette().categories[1];
}

void column(kinetra::Runtime &runtime, Vec2 corner, Vec2 size, const std::vector<Numbers> &rows,
            std::string_view time) {
    box(runtime, corner, size, palette().surface, palette().border);
    float y = corner.y + 10;
    text(runtime, "SAME SEED 42", {corner.x + 10, y}, 1, palette().dim);
    y += 16;
    text(runtime, time, {corner.x + 10, y}, 1, palette().bright);
    y += 24;
    for (const auto &row : rows) {
        text(runtime, row.name, {corner.x + 10, y}, 1, palette().dim);
        y += 16;
        const double most = std::max({row.a, row.b, 1.0});
        const float bar = size.x - 20 - 44;
        for (int side = 0; side < 2; ++side) {
            const double value = side == 0 ? row.a : row.b;
            const bool best = row.a != row.b && ((value < (side == 0 ? row.b : row.a)) == row.lower_better);
            kinetra::overlay::draw_rectangle(runtime, {corner.x + 10, y + 2},
                                             {std::max(2.f, float(value / most) * bar), 9},
                                             side == 0 ? side_a() : side_b());
            text(runtime, shown(value), {corner.x + size.x - 50, y}, 1, best ? palette().bright : palette().text);
            y += 14;
        }
        y += 10;
        if (y > corner.y + size.y - 20)
            break;
    }
}

void band(kinetra::Runtime &runtime, Vec2 corner, Vec2 size, const std::vector<Numbers> &rows,
          std::string_view time) {
    box(runtime, corner, size, palette().surface, palette().border);
    const std::size_t shown_rows = size.x < 500 ? 3 : rows.size();
    const float cell = (size.x - 20) / float(shown_rows);
    text(runtime, time, {corner.x + 10, corner.y + 6}, 1, palette().dim);
    for (std::size_t i = 0; i < shown_rows; ++i) {
        const float x = corner.x + 10 + cell * float(i);
        text(runtime, rows[i].name, {x, corner.y + 22}, 1, palette().dim);
        text(runtime, shown(rows[i].a), {x, corner.y + 38}, 1, side_a());
        text(runtime, "|", {x + 36, corner.y + 38}, 1, palette().dim);
        text(runtime, shown(rows[i].b), {x + 48, corner.y + 38}, 1, side_b());
    }
}

void tag(kinetra::Runtime &runtime, Vec2 at, std::string_view letter, std::string_view label, Color color) {
    const Vec2 size{width(label, 1) + 34, 22};
    box(runtime, at, size, palette().surface, color);
    kinetra::overlay::draw_rectangle(runtime, at, {22, 22}, color);
    text(runtime, letter, at + Vec2{7, 4}, 1, palette().surface);
    text(runtime, label, at + Vec2{28, 4}, 1, palette().bright);
}

using Shot = std::function<void(kinetra::Runtime &, Half &, Half &, Vec2)>;

void shoot(const fs::path &path, int w, int h, Half &a, Half &b, const Shot &shot) {
    kinetra::Runtime runtime("sketch", w, h);
    runtime.reader().read_back(true);
    runtime.poll(false);
    runtime.camera.viewport = {float(w), float(h)};
    runtime.begin(i4sim::world_background);
    shot(runtime, a, b, {float(w), float(h)});
    runtime.end();
    const auto &frame = runtime.reader().frame();
    std::vector<std::uint8_t> rgb(std::size_t(frame.width) * std::size_t(frame.height) * 3);
    for (std::size_t p = 0; p < std::size_t(frame.width) * std::size_t(frame.height); ++p)
        std::copy_n(frame.rgba.data() + p * 4, 3, rgb.data() + p * 3);
    capture::write_png(path, std::uint32_t(frame.width), std::uint32_t(frame.height), rgb);
    std::cout << path.string() << '\n';
}

std::string clock_line(const Half &half) {
    return "T " + shown(double(half.simulation.ticks()) / 200.0) + " S";
}

void split_a(kinetra::Runtime &runtime, Half &a, Half &b, Vec2 v) {
    const auto rows = numbers(a, b);
    const bool upright = v.y > v.x;
    const float bar = 34;
    if (upright) {
        const float middle = 170, half = (v.y - bar - middle) / 2;
        draw_half(runtime, a, {{0, bar}, {v.x, half}}, 0);
        draw_half(runtime, b, {{0, bar + half + middle}, {v.x, half}}, 0);
        band(runtime, {0, bar + half}, {v.x, middle}, rows, clock_line(a));
        tag(runtime, {8, bar + 6}, "A", "NO GUARANTEE", side_a());
        tag(runtime, {8, bar + half + middle + 6}, "B", "GUARANTEE ON", side_b());
    } else {
        const float middle = v.x < 1000 ? 150 : 190, half = (v.x - middle) / 2;
        draw_half(runtime, a, {{0, bar}, {half, v.y - bar}}, 0);
        draw_half(runtime, b, {{half + middle, bar}, {half, v.y - bar}}, 0);
        column(runtime, {half, bar}, {middle, v.y - bar}, rows, clock_line(a));
        tag(runtime, {8, bar + 6}, "A", "NO GUARANTEE", side_a());
        tag(runtime, {half + middle + 8, bar + 6}, "B", "GUARANTEE ON", side_b());
    }
    box(runtime, {0, 0}, {v.x, bar}, palette().title_bar, palette().border);
    text(runtime, upright ? "COMPARE" : "COMPARE  FACTORY 3840X2400", {10, 11}, 1, palette().bright);
    const float end_w = 116;
    button(runtime, {v.x - end_w - 6, 4}, {end_w, 26}, "END  ESC", false);
    button(runtime, {v.x - end_w - 6 - 76, 4}, {70, 26}, "PAUSE", false);
}

void start_a(kinetra::Runtime &runtime, Half &a, Half &, Vec2 v) {
    draw_half(runtime, a, {{0, 0}, v}, 60);
    text(runtime, "FACTORY 3840X2400   SEED 42   200 UPS", {12, 12}, 1, palette().bright);
    button(runtime, {v.x - 236, v.y - 44}, {110, 34}, "REPORT  P", false);
    button(runtime, {v.x - 120, v.y - 44}, {110, 34}, "COMPARE  C", true);
    const Vec2 size{330, 236}, at{v.x - size.x - 10, v.y - 54 - size.y};
    box(runtime, at, size, palette().surface, palette().accent);
    text(runtime, "COMPARE WITH THIS RUN", at + Vec2{12, 10}, 1, palette().bright);
    text(runtime, "B STARTS FROM TICK 0, SAME SEED", at + Vec2{12, 28}, 1, palette().dim);
    const char *options[]{"GUARANTEED AVOIDANCE  ON", "STEERING  IMPROVED", "JUNCTION TRAFFIC  OFF",
                          "PREDICTIVE PASSING  ON"};
    for (int i = 0; i < 4; ++i)
        button(runtime, at + Vec2{12, 52 + 34 * float(i)}, {size.x - 24, 28}, options[i], i == 0);
    button(runtime, at + Vec2{12, size.y - 42}, {size.x - 24, 32}, "START SIDE BY SIDE  ENTER", true);
}

void split_b(kinetra::Runtime &runtime, Half &a, Half &b, Vec2 v) {
    const auto rows = numbers(a, b);
    const bool upright = v.y > v.x;
    const float bottom = upright ? 70 : 62, bar = 34;
    if (upright) {
        const float half = (v.y - bar - bottom) / 2;
        draw_half(runtime, a, {{0, bar}, {v.x, half - 1}}, 0);
        draw_half(runtime, b, {{0, bar + half + 1}, {v.x, half - 1}}, 0);
        tag(runtime, {8, bar + 6}, "A", "NO GUARANTEE", side_a());
        tag(runtime, {8, bar + half + 7}, "B", "GUARANTEE ON", side_b());
    } else {
        const float half = v.x / 2;
        draw_half(runtime, a, {{0, bar}, {half - 1, v.y - bar - bottom}}, 0);
        draw_half(runtime, b, {{half + 1, bar}, {half - 1, v.y - bar - bottom}}, 0);
        tag(runtime, {8, bar + 6}, "A", "NO GUARANTEE", side_a());
        tag(runtime, {half + 9, bar + 6}, "B", "GUARANTEE ON", side_b());
    }
    band(runtime, {0, v.y - bottom}, {v.x, bottom}, rows, clock_line(a) + "   ONE CAMERA: DRAG OR PINCH MOVES BOTH");
    box(runtime, {0, 0}, {v.x, bar}, palette().title_bar, palette().border);
    button(runtime, {6, 4}, {84, 26}, "< BACK", false);
    text(runtime, "SIDE BY SIDE", {100, 11}, 1, palette().bright);
    button(runtime, {v.x - 76, 4}, {70, 26}, "RUN", true);
}

void start_b(kinetra::Runtime &runtime, Half &, Half &, Vec2 v) {
    text(runtime, "BLUEPRINTS", {24, 22}, 2, palette().bright);
    const char *names[]{"CORRIDOR PASSING", "JUNCTION CROSSING", "MAKE WAY", "PREDICTIVE PASSING", "FACTORY 3840X2400"};
    for (int i = 0; i < 5; ++i) {
        const Vec2 at{24, 70 + 46 * float(i)};
        box(runtime, at, {420, 38}, palette().surface, i == 4 ? palette().accent : palette().border);
        text(runtime, names[i], at + Vec2{12, 13}, 1, palette().bright);
        button(runtime, at + Vec2{236, 6}, {70, 26}, "OPEN", false);
        button(runtime, at + Vec2{312, 6}, {100, 26}, "COMPARE  C", i == 4);
    }
    const Vec2 at{480, 70}, size{v.x - 504, 420};
    box(runtime, at, size, palette().surface, palette().accent);
    text(runtime, "SIDE BY SIDE: FACTORY 3840X2400", at + Vec2{14, 12}, 1, palette().bright);
    text(runtime, "SEED 42 (BOTH)   200 UPS", at + Vec2{14, 30}, 1, palette().dim);
    const float col = (size.x - 42) / 2;
    tag(runtime, at + Vec2{14, 56}, "A", "LEFT", side_a());
    tag(runtime, at + Vec2{28 + col, 56}, "B", "RIGHT", side_b());
    const char *rows[]{"STEERING", "GUARANTEE", "JUNCTION TRAFFIC", "PREDICTIVE PASSING", "SAFETY STOP"};
    const char *left[]{"RECIPROCAL", "OFF", "ON", "OFF", "ON"};
    const char *right[]{"RECIPROCAL", "ON", "ON", "OFF", "ON"};
    for (int i = 0; i < 5; ++i) {
        const float y = at.y + 92 + 46 * float(i);
        text(runtime, rows[i], {at.x + 14, y}, 1, palette().dim);
        button(runtime, {at.x + 14, y + 14}, {col, 26}, left[i], false);
        button(runtime, {at.x + 28 + col, y + 14}, {col, 26}, right[i], std::string_view(left[i]) != right[i]);
    }
    button(runtime, {at.x + 14, at.y + size.y - 46}, {size.x - 28, 34}, "RUN BOTH  ENTER", true);
    text(runtime, "ESC OR BACK ENDS THE COMPARISON AND RETURNS HERE", {24, v.y - 30}, 1, palette().dim);
}

void split_c(kinetra::Runtime &runtime, Half &a, Half &b, Vec2 v) {
    const auto rows = numbers(a, b);
    const bool upright = v.y > v.x;
    const float bottom = upright ? 70 : 62, bar = 34;
    const kinetra::ui::Rect area{{0, bar}, {v.x, v.y - bar - bottom}};
    const float divider = upright ? area.corner.y + area.size.y * 0.5f : v.x * 0.5f;
    a.camera = {};
    fit(a.camera, area.size, a.simulation.blueprint().dimension, 0);
    fit(b.camera, area.size, b.simulation.blueprint().dimension, 0);
    const auto shift = [&](Half &half, kinetra::ui::Rect rect) {
        kinetra::Camera2D cam = half.camera;
        cam.viewport = rect.size;
        const Vec2 offset = (rect.corner + rect.size / 2) - (area.corner + area.size / 2);
        cam.position = cam.position + Vec2{offset.x, -offset.y} / cam.pixels_per_unit;
        runtime.draw_into(rect, cam, [&] {
            runtime.begin(i4sim::world_background);
            i4sim::draw_world(runtime, half.simulation, i4sim::ViewLayers::none(), std::nullopt);
        });
    };
    if (upright) {
        shift(a, {area.corner, {v.x, divider - area.corner.y}});
        shift(b, {{0, divider}, {v.x, area.corner.y + area.size.y - divider}});
        kinetra::overlay::draw_rectangle(runtime, {0, divider - 2}, {v.x, 4}, palette().bright);
        button(runtime, {v.x / 2 - 22, divider - 14}, {44, 28}, "=", true);
        tag(runtime, {8, bar + 6}, "A", "NO GUARANTEE", side_a());
        tag(runtime, {8, divider + 18}, "B", "GUARANTEE ON", side_b());
    } else {
        shift(a, {area.corner, {divider, area.size.y}});
        shift(b, {{divider, bar}, {v.x - divider, area.size.y}});
        kinetra::overlay::draw_rectangle(runtime, {divider - 2, bar}, {4, area.size.y}, palette().bright);
        button(runtime, {divider - 14, bar + area.size.y / 2 - 22}, {28, 44}, "||", true);
        tag(runtime, {8, bar + 6}, "A", "NO GUARANTEE", side_a());
        tag(runtime, {divider + 10, bar + 6}, "B", "GUARANTEE ON", side_b());
    }
    band(runtime, {0, v.y - bottom}, {v.x, bottom}, rows, clock_line(a) + "   DRAG THE DIVIDER, A/D OR ARROWS");
    box(runtime, {0, 0}, {v.x, bar}, palette().title_bar, palette().border);
    text(runtime, "FACTORY 3840X2400", {10, 11}, 1, palette().bright);
    button(runtime, {v.x - 120, 4}, {114, 26}, "A|B  ON  TAB", true);
}

void start_c(kinetra::Runtime &runtime, Half &a, Half &, Vec2 v) {
    draw_half(runtime, a, {{0, 34}, {v.x, v.y - 34}}, 60);
    box(runtime, {0, 0}, {v.x, 34}, palette().title_bar, palette().border);
    text(runtime, "FACTORY 3840X2400   SEED 42", {10, 11}, 1, palette().bright);
    button(runtime, {v.x - 120, 4}, {114, 26}, "A|B  TAB", false);
    const Vec2 size{300, 150}, at{v.x - size.x - 8, 40};
    box(runtime, at, size, palette().surface, palette().accent);
    text(runtime, "A|B: WIPE BETWEEN TWO RUNS", at + Vec2{12, 10}, 1, palette().bright);
    text(runtime, "B = THIS RUN WITH ONE CHANGE:", at + Vec2{12, 30}, 1, palette().dim);
    button(runtime, at + Vec2{12, 50}, {size.x - 24, 28}, "< GUARANTEE ON >", true);
    button(runtime, at + Vec2{12, size.y - 42}, {size.x - 24, 32}, "SHOW A|B  ENTER", true);
}
}

int main(int argc, char **argv) {
    const fs::path out = argc > 1 ? argv[1] : "sketches";
    const fs::path root = argc > 2 ? argv[2] : "labs/i4sim/blueprints";
    fs::create_directories(out);
    for (const auto *name : {"showcase/junction-crossing.json", "3840x2400.json", "8640x4800.json"})
        probe(root / name, 4000);
    const fs::path blueprint = root / (argc > 3 ? argv[3] : "3840x2400.json");
    Half a{make(blueprint, 42, false), "A", {}}, b{make(blueprint, 42, true), "B", {}};
    for (int i = 0; i < (argc > 4 ? std::stoi(argv[4]) : 12000); ++i) {
        a.simulation.tick();
        b.simulation.tick();
    }
    struct Size {
        const char *name;
        int w, h;
    };
    const Size sizes[]{{"web-1280x800", 1280, 800}, {"phone-upright-390x844", 390, 844},
                       {"phone-side-844x390", 844, 390}};
    const std::pair<const char *, Shot> splits[]{{"a-split", split_a}, {"b-split", split_b}, {"c-wipe", split_c}};
    for (const auto &[name, shot] : splits)
        for (const auto &size : sizes)
            shoot(out / (std::string(name) + "-" + size.name + ".png"), size.w, size.h, a, b, shot);
    shoot(out / "a-start-web-1280x800.png", 1280, 800, a, b, start_a);
    shoot(out / "b-start-web-1280x800.png", 1280, 800, a, b, start_b);
    shoot(out / "c-start-web-1280x800.png", 1280, 800, a, b, start_c);
    {
        kinetra::Runtime runtime("timing", 1280, 800);
        const Vec2 v{1280, 800};
        const auto frames = [&](const Shot &shot) {
            const auto started = std::chrono::steady_clock::now();
            for (int i = 0; i < 60; ++i) {
                runtime.poll(false);
                runtime.camera.viewport = v;
                runtime.begin(i4sim::world_background);
                shot(runtime, a, b, v);
                runtime.end();
            }
            return 1000 * std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count() / 60;
        };
        const Shot one = [](kinetra::Runtime &r, Half &x, Half &, Vec2 size) { draw_half(r, x, {{0, 0}, size}, 0); };
        std::cout << "draw ms/frame (software GL): one view " << frames(one) << ", split " << frames(split_a)
                  << ", wipe " << frames(split_c) << "\n";
    }
    return 0;
}
