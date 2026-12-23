#include "capture/png.h"
#include "demo/application.h"
#include "demo/presentation/renderer.h"
#include "demo/presentation/theme.h"
#include "demo/world/scene_layout.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/ui/draw.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <functional>
#include <iostream>
#include <numbers>
#include <optional>
#include <string>
#include <vector>

using demo::Wall;
using kinetra::Color;
using kinetra::Vec2;

namespace {
constexpr int width = 1280, height = 720;
constexpr float dt = 1.f / 60;
constexpr float agent_radius = 0.45f;
constexpr Color ink{0, 0, 0}, white{1, 1, 1}, west{0.35f, 0.8f, 1}, east{1, 0.62f, 0.25f},
    open_color{0.5f, 1, 0.45f}, shut_color{1, 0.4f, 0.35f};

struct Wave {
    Vec2 from;
    std::vector<Vec2> stops;
    float at, every;
    int count;
    Color color;
};

struct Rider {
    kinetra::BodyHandle body;
    std::size_t wave, next;
};

enum class Door { none, timed, waiting };

struct World {
    demo::Application app;
    std::vector<Wave> waves;
    std::vector<Rider> riders;
    std::vector<int> owed, met;
    Door door;
    bool open{};
    float opened{}, clock{};
    int waited{}, arrived{};

    static demo::SceneLayout layout(Door door) {
        demo::SceneLayout made;
        made.player = {-3.5f, 11.5f};
        made.walls = walls(door, false);
        return made;
    }
    static std::vector<Wall> walls(Door door, bool open) {
        std::vector<Wall> made{Wall::box({0, 10.75f}, {0.6f, 3.25f}), Wall::box({0, -0.25f}, {0.6f, 3.75f}),
                               Wall::box({0, -11.25f}, {0.6f, 2.75f})};
        if (door == Door::none)
            made.push_back(Wall::box({0, -6.25f}, {0.6f, 2.25f}));
        else if (!open)
            made.push_back(Wall::box({0, -6.25f}, {0.35f, 2.25f}));
        return made;
    }

    World(Door which, std::vector<Wave> list)
        : app(7, layout(which), "Rush hour"), waves(std::move(list)), owed(waves.size()), met(waves.size()), door(which) {}
    demo::Simulation &sim() { return const_cast<demo::Simulation &>(app.simulation()); }

    void enter() {
        for (std::size_t w = 0; w < waves.size(); ++w) {
            auto &wave = waves[w];
            const int due = clock < wave.at ? 0 : 1 + int((clock - wave.at) / wave.every);
            if (due > met[w]) {
                met[w] = due;
                owed[w] += wave.count;
            }
            for (int slot = 0; owed[w] > 0 && slot < 15; ++slot) {
                const Vec2 at = wave.from + Vec2{1.3f * float(slot / 5 - 1), 1.5f * float(slot % 5 - 2)};
                if (!sim().sketch_enter(at, agent_radius, 7))
                    continue;
                --owed[w];
                const auto body = sim().population().agents().back().body();
                riders.push_back({body, w, 0});
                sim().command_agent(sim().population().agents().size() - 1, goal(riders.back()));
            }
        }
    }
    Vec2 goal(const Rider &rider) const {
        return waves[rider.wave].stops[rider.next];
    }
    void walk() {
        std::vector<kinetra::BodyHandle> leaving;
        const auto agents = sim().population().agents();
        for (auto &rider : riders) {
            const Vec2 at = sim().bodies().body(rider.body).position;
            const bool last = rider.next + 1 == waves[rider.wave].stops.size();
            const bool gated = door == Door::waiting && rider.wave == 0 && rider.next == 0;
            if (kinetra::length(at - goal(rider)) < (last ? 2.2f : gated ? 3.4f : 1.6f) && (!gated || open)) {
                if (last) {
                    leaving.push_back(rider.body);
                    ++arrived;
                    continue;
                }
                ++rider.next;
            } else {
                const auto agent = std::ranges::find(agents, rider.body, &demo::Agent::body);
                if (agent == agents.end() || !agent->wandering())
                    continue;
            }
            const auto agent = std::ranges::find(agents, rider.body, &demo::Agent::body);
            sim().command_agent(std::size_t(agent - agents.begin()), goal(rider));
        }
        std::erase_if(riders, [&](const Rider &rider) { return std::ranges::count(leaving, rider.body) > 0; });
        sim().sketch_leave(leaving);
    }
    void tick() {
        clock += dt;
        waited = 0;
        for (const auto &rider : riders) {
            const Vec2 at = sim().bodies().body(rider.body).position;
            waited += rider.wave == 0 && rider.next == 0 && kinetra::length(at - goal(rider)) < 3.4f;
        }
        bool in_door = false;
        for (const auto &agent : sim().population().agents()) {
            const Vec2 at = sim().bodies().body(agent.body()).position;
            in_door = in_door || (std::abs(at.x) < 0.9f && std::abs(at.y + 6.25f) < 2.25f);
        }
        bool wanted = open;
        if (door == Door::timed)
            wanted = std::fmod(clock, 24.f) >= 12;
        if (door == Door::waiting)
            wanted = open ? clock - opened < 5 : waited >= 12;
        wanted = wanted || (open && in_door);
        if (wanted != open) {
            open = wanted;
            opened = clock;
            sim().sketch_walls(walls(door, open));
        }
        enter();
        walk();
        sim().update(dt, {});
    }
    float next(std::size_t w) const {
        const auto &wave = waves[w];
        return clock < wave.at ? wave.at - clock : wave.every - std::fmod(clock - wave.at, wave.every);
    }
};

struct Pen {
    kinetra::Runtime &runtime;
    World &world;
    static Color faded(Color color, float alpha) {
        color.a = alpha;
        return color;
    }
    void line(Vec2 from, Vec2 to, Color color, float thick) { runtime.renderer().line(from, to, thick, color); }
    void ring(Vec2 at, float radius, Color color, float part, float thick) {
        constexpr int parts = 60;
        for (int i = 0; i < int(parts * part); ++i) {
            const auto point = [&](int k) {
                const float turn = 0.25f - float(k) / parts;
                return at + Vec2{std::cos(turn * 2 * std::numbers::pi_v<float>), std::sin(turn * 2 * std::numbers::pi_v<float>)} * radius;
            };
            line(point(i), point(i + 1), color, thick);
        }
    }
    void tints() {
        for (const auto &rider : world.riders)
            runtime.renderer().circle(world.sim().bodies().body(rider.body).position, agent_radius * 0.62f,
                                      world.waves[rider.wave].color);
    }
    void door() {
        if (world.door == Door::none)
            return;
        const Color color = world.open ? open_color : shut_color;
        for (const float side : {-1.f, 1.f})
            line({0.95f * side, -8.4f}, {0.95f * side, -4.1f}, faded(color, 0.9f), 0.16f);
    }
    void arrow(Vec2 at, float side, Color color) {
        const std::array<Vec2, 3> tip{at + Vec2{side * 0.9f, 0}, at + Vec2{-side * 0.4f, 0.75f}, at + Vec2{-side * 0.4f, -0.75f}};
        runtime.renderer().polygon(tip, color);
    }
    void text(std::string_view words, Vec2 screen, Color color, float scale = 1.5f, bool centered = true) {
        const auto role = kinetra::ui::TextRole::heading;
        const auto &theme = runtime.theme();
        const float wide = kinetra::ui::drawn_text_width(runtime, theme, role, words) * scale;
        const Vec2 origin{screen.x - (centered ? wide / 2 : 0), screen.y};
        for (const Vec2 off : {Vec2{-2, 0}, Vec2{2, 0}, Vec2{0, -2}, Vec2{0, 2}})
            kinetra::ui::draw_text(runtime, theme, role, words, origin + off, scale, ink);
        kinetra::ui::draw_text(runtime, theme, role, words, origin, scale, color);
    }
    void label(std::string_view words, Vec2 at, Color color, float scale = 1.5f) {
        text(words, runtime.camera.world_to_screen(at) - Vec2{0, 10}, color, scale);
    }
    void box(Vec2 corner, Vec2 size, Color color) {
        const auto to_world = [&](Vec2 point) { return runtime.camera.screen_to_world(point); };
        const std::array<Vec2, 4> corners{to_world(corner + Vec2{0, size.y}), to_world(corner + size), to_world(corner + Vec2{size.x, 0}), to_world(corner)};
        runtime.renderer().polygon(corners, color);
    }
};

std::string seconds(float left) { return std::to_string(int(std::ceil(left))); }

void rings(Pen &pen, bool words) {
    for (std::size_t w = 0; w < pen.world.waves.size(); ++w) {
        const auto &wave = pen.world.waves[w];
        const float left = pen.world.next(w), side = wave.from.x < 0 ? 1.f : -1.f;
        if (left > 5)
            continue;
        const Vec2 at = wave.from + Vec2{side * 3.2f, 0};
        pen.ring(at, 1.5f, Pen::faded(white, 0.25f), 1, 0.12f);
        pen.ring(at, 1.5f, wave.color, left / 5, 0.24f);
        pen.arrow(at, side, wave.color);
        if (words)
            pen.label(std::to_string(wave.count) + " IN " + seconds(left), at + Vec2{side * 0.4f, 2.6f}, wave.color, 2.2f);
    }
}

void strip(Pen &pen) {
    const Vec2 corner{190, 598};
    const Vec2 size{900, 74};
    constexpr float span = 40;
    pen.box(corner - Vec2{2, 2}, size + Vec2{4, 4}, Pen::faded(white, 0.3f));
    pen.box(corner, size, {0.05f, 0.07f, 0.1f, 0.92f});
    const float start = std::max(0.f, pen.world.clock - 10);
    const auto x = [&](float time) { return corner.x + 14 + (size.x - 28) * (time - start) / span; };
    for (std::size_t w = 0; w < pen.world.waves.size(); ++w) {
        const auto &wave = pen.world.waves[w];
        const float row = corner.y + 12 + 20 * float(w);
        for (float at = wave.at; at < start + span; at += wave.every)
            if (at >= start)
                pen.box({x(at) - 4, row}, {8, 14}, Pen::faded(wave.color, at < pen.world.clock ? 0.45f : 1));
    }
    for (float at = 12; at < start + span; at += 24) {
        const float from = std::max(at, start), to = std::min(at + 12, start + span);
        if (to > from)
            pen.box({x(from), corner.y + 53}, {x(to) - x(from), 10}, Pen::faded(open_color, 0.85f));
    }
    pen.text("WAVES", {corner.x - 62, corner.y + 14}, white, 1.7f);
    pen.text("DOOR", {corner.x - 62, corner.y + 46}, open_color, 1.7f);
    pen.box({x(pen.world.clock) - 1.5f, corner.y - 8}, {3, size.y + 16}, white);
}

void status(Pen &pen) {
    std::size_t first = 0;
    for (std::size_t w = 1; w < pen.world.waves.size(); ++w)
        if (pen.world.next(w) < pen.world.next(first))
            first = w;
    pen.text("NEXT  " + std::to_string(pen.world.waves[first].count) + " FROM THE " + (first ? "RIGHT" : "LEFT") + " IN " +
                 seconds(pen.world.next(first)) + "    THROUGH  " + std::to_string(pen.world.arrived),
             {640, 40}, white, 2.2f);
}
}

int main(int argc, char **argv) {
    setenv("SDL_VIDEODRIVER", "offscreen", 0);
    setenv("LIBGL_ALWAYS_SOFTWARE", "1", 0);
    setenv("SDL_AUDIODRIVER", "dummy", 0);
    const std::filesystem::path out = argc > 1 ? argv[1] : ".";
    std::filesystem::create_directories(out);
    const std::vector<Wave> waves{{{-19, -3}, {{-3, 5.75f}, {19, -2}}, 2, 7, 10, west},
                                  {{19, 3}, {{3, 5.75f}, {-19, 6}}, 4, 7, 6, east}};
    auto both = waves;
    kinetra::Runtime runtime("Demo sketches", width, height);
    runtime.pacer().limit_frames(false);
    runtime.poll(false);
    runtime.reader().read_back(true);
    runtime.set_theme(demo::theme());
    struct Sketch {
        std::string name;
        Door door;
        float until;
        std::function<void(Pen &)> over;
    };
    const std::vector<Sketch> all{
        {"1-a", Door::none, 30, [](Pen &) {}},
        {"1-b", Door::timed, 30, [](Pen &) {}},
        {"1-c", Door::waiting, 30,
         [](Pen &pen) {
             pen.label(pen.world.open ? "OPEN" : std::to_string(pen.world.waited) + " / 12 WAITING", {-4.4f, -10.6f},
                       pen.world.open ? open_color : shut_color, 2.2f);
         }},
        {"2-a", Door::timed, 30, [](Pen &pen) { rings(pen, true); }},
        {"2-b", Door::timed, 30, [](Pen &pen) { rings(pen, false); strip(pen); }},
        {"2-c", Door::timed, 30, [](Pen &pen) { status(pen); }},
    };
    const auto shot = [&](World &world, const Sketch &sketch, const std::filesystem::path &path) {
        runtime.camera.pixels_per_unit = 24;
        runtime.camera.position = {};
        world.app.advance(1e-9, {}, runtime.camera);
        demo::FrameOverlays overlays;
        Pen pen{runtime, world};
        overlays.on_top = [&](const kinetra::Camera2D &) {
            pen.tints();
            pen.door();
            sketch.over(pen);
        };
        demo::render(runtime, world.app, {}, overlays);
        const auto &frame = runtime.reader().frame();
        std::vector<std::uint8_t> rgb(std::size_t(frame.width) * std::size_t(frame.height) * 3);
        for (std::size_t i = 0; i < rgb.size() / 3; ++i)
            std::copy_n(frame.rgba.data() + i * 4, 3, rgb.data() + i * 3);
        capture::write_png(path, std::uint32_t(frame.width), std::uint32_t(frame.height), rgb);
    };
    for (const auto &sketch : all) {
        if (argc > 2 && sketch.name != argv[2])
            continue;
        World world(sketch.door, waves);
        if (sketch.door == Door::timed)
            world.waves[0].stops.erase(world.waves[0].stops.begin());
        if (sketch.door == Door::waiting)
            world.waves[0].stops[0] = {-4, -6.25f};
        runtime.camera.viewport = {width, height};
        world.app.advance(0, {}, runtime.camera);
        std::filesystem::create_directories(out / sketch.name);
        for (int tick = 0, picture = 0; world.clock < sketch.until; ++tick) {
            world.tick();
            if (tick % 6 == 0) {
                const auto number = std::to_string(1000 + picture++);
                shot(world, sketch, out / sketch.name / (number + ".png"));
            }
        }
        std::cout << sketch.name << ": " << world.riders.size() << " inside, " << world.arrived << " through, open "
                  << world.open << ", waiting " << world.waited << '\n';
    }
}
