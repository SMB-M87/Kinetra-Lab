#include "capture/png.h"
#include "dotio/application.h"
#include "dotio/difficulty.h"
#include "dotio/presentation/presentation.h"
#include "dotio/presentation/session.h"
#include "dotio/zoom.h"
#include "kinetra_lab/session.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/view/synthetic_input.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <numbers>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {
using kinetra::Key;
using kinetra::Vec2;

constexpr Vec2 shown{1600, 900}, rest{1594, 894};

struct Play {
    std::unique_ptr<dotio::Session> session;
    kinetra::Camera2D camera;
    kinetra::SyntheticInput input;
    int frame{};
    Key held{};
    int turn_seconds;
    std::uint32_t seed;

    Play(std::uint32_t from, std::size_t difficulty, int strength, int turn)
        : session(dotio::create_session(from, difficulty, std::make_shared<kinetra_lab::GuideMemory>())),
          turn_seconds(turn), seed(from) {
        camera.viewport = shown;
        camera.pixels_per_unit = dotio::initial_zoom;
        auto &application = session->application();
        application.simulation().set_after_death(dotio::AfterDeath::restart);
        application.simulation().enemy_tuning().strength = strength;
        input.move_to(rest);
        if (auto *lab = dynamic_cast<kinetra_lab::Session *>(session.get()))
            lab->run_every_due_tick();
    }
    void step() {
        constexpr std::array keys{Key::d, Key::s, Key::a, Key::w};
        const int leg = frame / (60 * turn_seconds);
        const auto key = keys[(std::size_t(leg) * 7 + seed + std::size_t(leg / 3)) % 4];
        if (frame % (60 * turn_seconds) == 0) {
            if (frame > 0)
                input.release(held);
            input.press(key);
            held = key;
        }
        session->advance(1.0 / 60, input.next_frame(), camera);
        ++frame;
    }
};

double score(dotio::Application &application, std::string &note) {
    const auto &group = application.simulation().pursuit_group();
    if (!group || group->slots.size() < 2 || group->goals.size() < 2)
        return 0;
    auto &enemies = application.simulation().get_enemies();
    const auto prey = application.simulation().get_player().body.position;
    std::vector<double> at;
    double worst = 0, walk = 0;
    for (std::size_t i = 0; i < group->hunters.size(); ++i) {
        const auto &points = group->hunters[i].points;
        const auto d = enemies[group->hunters[i].slot].body.position - prey;
        worst = std::max(worst, double(std::max(std::abs(d.x) / 1.4f, std::abs(d.y))));
        const auto &enemy = enemies[group->hunters[i].slot];
        if (!enemy.is_active || enemy.route.route().empty() ||
            !(enemy.is<dotio::Pursue>() || enemy.is<dotio::Kamikaze>()))
            return 0;
        if (d.x < -440 || d.x > 700 || std::abs(d.y) > 380 || (d.x > 430 && d.y < -130))
            return 0;
        double moved = 0;
        std::size_t from = 1;
        for (std::size_t p = 0; p < points.size(); ++p)
            if (dotio::Grid::cell_of(points[p].at) == dotio::Grid::cell_of(enemy.body.position)) {
                from = p + 1;
                break;
            }
        for (std::size_t p = from; p < points.size(); ++p)
            moved += kinetra::length(points[p].at - points[p - 1].at) > 1;
        walk = i == 0 ? moved : std::min(walk, moved);
        at.push_back(std::atan2(d.y, d.x));
    }
    std::sort(at.begin(), at.end());
    double gap = at.front() + 2 * std::numbers::pi - at.back();
    for (std::size_t i = 1; i < at.size(); ++i)
        gap = std::max(gap, at[i] - at[i - 1]);
    double prey_moves = 0;
    for (std::size_t p = 1; p < group->prey.size(); ++p)
        prey_moves += kinetra::length(group->prey[p].at - group->prey[p - 1].at) > 1;
    if (walk < 2 || prey_moves < 2)
        return 0;
    const double spread = 2 * std::numbers::pi - gap;
    char text[200];
    std::snprintf(text, sizeof text, "n=%zu spread=%.0f depth=%zu walk=%.0f prey=%.0f far=%.0f mc=%d",
                  group->slots.size(), spread * 57.3, group->depth, walk, prey_moves, worst,
                  int(group->monte_carlo));
    note = text;
    return spread * (1 + 0.1 * std::min(walk, 4.0)) * (group->slots.size() > 2 ? 1.5 : 1);
}

void find(int strength, std::size_t difficulty, std::uint32_t from, std::uint32_t to) {
    for (auto seed = from; seed < to; ++seed) {
        Play play(seed, difficulty, strength, 2);
        double best = 0;
        std::string note, kept;
        int at = 0;
        for (int frame = 0; frame < 60 * 60; ++frame) {
            play.step();
            const double value = score(play.session->application(), note);
            if (value > best) {
                best = value;
                kept = note;
                at = play.frame;
            }
        }
        std::printf("%.2f seed=%u frame=%d %s\n", best, seed, at, kept.c_str());
        std::fflush(stdout);
    }
}

void save(kinetra::Runtime &runtime, const std::string &path,
          kinetra::ColorVision vision = kinetra::ColorVision::normal) {
    const auto &frame = runtime.reader().frame();
    std::vector<std::uint8_t> rgb;
    rgb.reserve(std::size_t(frame.width) * std::size_t(frame.height) * 3);
    for (std::size_t i = 0; i + 4 <= frame.rgba.size(); i += 4)
        rgb.insert(rgb.end(), {frame.rgba[i], frame.rgba[i + 1], frame.rgba[i + 2]});
    capture::simulate_vision(rgb, vision);
    capture::write_png(path, std::uint32_t(frame.width), std::uint32_t(frame.height), rgb);
}

void shoot(int strength, std::size_t difficulty, std::uint32_t seed, int frame, const std::string &out,
           int explained) {
    kinetra::Runtime runtime("plan sketch", 1600, 900);
    runtime.reader().read_back(true);
    Play play(seed, difficulty, strength, 2);
    while (play.frame < frame)
        play.step();
    auto &application = play.session->application();
    application.time().set_paused(true);
    std::string note;
    score(application, note);
    std::printf("%s\n", note.c_str());
    const auto &group = *application.simulation().pursuit_group();
    const auto print = [](const char *name, const std::vector<dotio::SketchPoint> &points) {
        std::printf("%s", name);
        for (const auto &point : points)
            std::printf(" %zu:(%.1f,%.1f)", point.round, point.at.x / 100, point.at.y / 100);
        std::printf("\n");
    };
    print("player", group.prey);
    for (std::size_t i = 0; i < group.slots.size(); ++i) {
        const auto &enemy = application.simulation().get_enemies()[group.slots[i]];
        std::printf("goal of %zu: (%.1f,%.1f), body (%.1f,%.1f), route", group.slots[i],
                    group.goals.at(i).x / 100, group.goals.at(i).y / 100, enemy.body.position.x / 100,
                    enemy.body.position.y / 100);
        for (const auto point : enemy.route.route())
            std::printf(" (%.1f,%.1f)", point.x / 100, point.y / 100);
        std::printf("\n");
    }
    for (const auto &hunter : group.hunters)
        print(("enemy " + std::to_string(hunter.slot)).c_str(), hunter.points);
    application.debug = true;
    kinetra::SyntheticInput input;
    input.move_to(rest);
    const auto draw = [&](const std::string &name,
                          kinetra::ColorVision vision = kinetra::ColorVision::normal) {
        play.session->advance(0, input.next_frame(), play.camera);
        runtime.camera = play.camera;
        play.session->render(runtime);
        save(runtime, out + "/" + name + ".png", vision);
    };
    const auto click = [&](std::string_view card, bool press) {
        for (const auto &entry : play.session->explained().entries())
            if (!entry.world && entry.card == card) {
                input.move_to(entry.rect.center());
                if (press)
                    input.click();
                play.session->advance(1.0 / 60, input.next_frame(), play.camera);
                if (press) {
                    input.move_to(rest);
                    play.session->advance(1.0 / 60, input.next_frame(), play.camera);
                }
                return;
            }
        throw std::runtime_error("no card " + std::string(card));
    };
    play.session->advance(1.0 / 60, input.next_frame(), play.camera);
    click("dotio.settings.debug_button", true);
    click("dotio.menu.layers", true);
    draw("0-without");
    application.layers.select(dotio::Layer::plan);
    const std::array names{"1-lines", "2-cells", "3-net"};
    for (int style = 1; style <= 3; ++style) {
        application.plan_sketch = style;
        draw(names[std::size_t(style - 1)]);
        draw(std::string(names[std::size_t(style - 1)]) + "-deutan", kinetra::ColorVision::deutan);
        application.layers.select(dotio::Layer::paths);
        application.layers.select(dotio::Layer::pursue_paths);
        application.layers.select(dotio::Layer::velocity);
        draw(std::string(names[std::size_t(style - 1)]) + "-beside");
        application.layers.deselect(dotio::Layer::paths);
        application.layers.deselect(dotio::Layer::velocity);
    }
    application.plan_sketch = explained;
    click("dotio.hud.help", true);
    click("dotio.layer.plan", false);
    for (int i = 0; i < 60; ++i)
        play.session->advance(1.0 / 60, input.next_frame(), play.camera);
    draw(names[std::size_t(explained - 1)] + std::string("-menu-and-card"));
}
}

int main(int argc, char **argv) {
    const std::string mode = argc > 1 ? argv[1] : "";
    const auto number = [&](int i) { return std::atoi(argv[i]); };
    if (mode == "find" && argc == 6)
        find(number(2), std::size_t(number(3)), std::uint32_t(number(4)), std::uint32_t(number(5)));
    else if (mode == "shoot" && argc == 8)
        shoot(number(2), std::size_t(number(3)), std::uint32_t(number(4)), number(5), argv[6], number(7));
    else
        return 2;
}
