#include "sketches.h"
#include "capture/png.h"
#include "dotio/application.h"
#include "dotio/presentation/presentation.h"

#include <kinetra/runtime/debug_shapes.h>
#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/ui/draw.h>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace sketches {
using kinetra::Color;
using kinetra::Vec2;
namespace {
constexpr int width = 1280, height = 720;
constexpr Color mana{0.25f, 0.55f, 1}, life{0.95f, 0.3f, 0.4f}, power{1, 0.8f, 0.25f}, ink{0, 0, 0}, white{1, 1, 1},
    gold{1, 0.78f, 0.2f}, friendly{0.75f, 1, 0.55f}, hunter{0.85f, 0.05f, 0.2f};
constexpr float tau = 2 * std::numbers::pi_v<float>;
Vec2 at(float row, float column) { return {(column + 0.5f) * 100, (row + 0.5f) * 100}; }
Vec2 polar(float turn) { return {std::cos(turn * tau), std::sin(turn * tau)}; }
Color faded(Color color, float alpha) { color.a = alpha; return color; }
}
struct Scene {
    kinetra::Runtime &runtime;
    dotio::Application app;
    float zoom{dotio::initial_zoom};
    std::size_t used{};

    Scene(kinetra::Runtime &made, std::uint32_t seed) : runtime(made), app(seed, dotio::Difficulty::hard) {}
    dotio::Simulation &world() { return app.simulation(); }
    void player(float row, float column, float health = 70, float mana_left = 45, int kills = 24) {
        auto &body = world().get_player();
        body.body.position = at(row, column);
        body.health = health;
        body.mana = mana_left;
        body.kills = kills;
    }
    dotio::Enemy &enemy(float row, float column, int state = 1, float scale = 1) {
        auto &made = world().get_enemies()[used++];
        made.body.position = at(row, column);
        made.is_active = true;
        made.frozen = false;
        made.body.radius = 20 * scale;
        if (state == 4)
            made.enter<dotio::Kamikaze>();
        else
            made.enter<dotio::Attack>();
        return made;
    }
    void arrow(float row, float column, float to_row, float to_column) {
        world().add_arrow(at(row, column), kinetra::normalized(at(to_row, to_column) - at(row, column)) * 13);
    }
    void bolt(float row, float column) { world().add_bolt(at(row, column), {8, 0}); }

    Vec2 w(Vec2 point) const { return dotio::to_world(point); }
    void circle(Vec2 point, float radius, Color color) { runtime.renderer().circle(w(point), radius / 25, color); }
    void ring(Vec2 point, float radius, Color color, float from = 0, float to = 1, float thick = 3) {
        const int parts = 48;
        for (int i = 0; i < parts; ++i) {
            const float a = from + (to - from) * float(i) / parts, b = from + (to - from) * float(i + 1) / parts;
            runtime.renderer().line(w(point + polar(a - 0.25f) * radius), w(point + polar(b - 0.25f) * radius),
                                    thick / 25, color);
        }
    }
    void line(Vec2 from, Vec2 to, Color color, float thick = 3) {
        runtime.renderer().line(w(from), w(to), thick / 25, color);
    }
    void diamond(Vec2 p, float size, Color color) {
        const std::array<Vec2, 4> corners{w(p + Vec2{0, -size}), w(p + Vec2{size * 0.72f, 0}), w(p + Vec2{0, size}),
                                          w(p + Vec2{-size * 0.72f, 0})};
        runtime.renderer().polygon(corners, color);
    }
    void glow(Vec2 p, float radius, Color color) {
        for (int i = 6; i > 0; --i)
            circle(p, radius * float(i) / 6, faded(color, 0.07f));
    }
    void triangle(Vec2 p, float size, float turn, Color color) {
        const std::array<Vec2, 3> corners{w(p + polar(turn) * size), w(p + polar(turn + 0.36f) * size),
                                          w(p + polar(turn - 0.36f) * size)};
        runtime.renderer().polygon(corners, color);
    }
    void cross(Vec2 p, float size, Color color) {
        line(p - Vec2{size, 0}, p + Vec2{size, 0}, color, size * 0.7f);
        line(p - Vec2{0, size}, p + Vec2{0, size}, color, size * 0.7f);
    }
    void enemy_mark(Vec2 p, float radius, Color color) {
        circle(p, radius, color);
        line(p + Vec2{-0.32f, -0.32f} * radius, p + Vec2{0.32f, 0.32f} * radius, ink, radius * 0.2f);
        line(p + Vec2{-0.32f, 0.32f} * radius, p + Vec2{0.32f, -0.32f} * radius, ink, radius * 0.2f);
    }
    Vec2 screen(Vec2 point) const { return runtime.camera.world_to_screen(w(point)); }
    void text(std::string_view words, Vec2 on_screen, Color color, float scale = 1.5f, bool centered = true) {
        const auto role = kinetra::ui::TextRole::heading;
        const auto &theme = runtime.theme();
        const float wide = kinetra::ui::drawn_text_width(runtime, theme, role, words) * scale;
        const Vec2 origin{on_screen.x - (centered ? wide / 2 : 0), on_screen.y};
        for (const Vec2 off : {Vec2{-2, 0}, Vec2{2, 0}, Vec2{0, -2}, Vec2{0, 2}})
            kinetra::ui::draw_text(runtime, theme, role, words, origin + off, scale, ink);
        kinetra::ui::draw_text(runtime, theme, role, words, origin, scale, color);
    }
    void label(std::string_view words, Vec2 point, Color color, float above = 34) {
        text(words, screen(point) - Vec2{0, above + 20}, color);
    }
};
namespace {
void crowd(Scene &s) {
    s.player(81, 79.5f);
    s.enemy(82, 84.4f);
    s.enemy(79, 81.6f);
    s.arrow(82, 82.9f, 81, 79.5f);
}
void own_player(Scene &s) { s.circle(s.world().get_player().body.position, 20, dotio::player_color); }
void ally(Scene &s, Vec2 p, float health, Color color = friendly) {
    s.circle(p, 18, color);
    s.triangle(p, 9, 0, ink);
    s.ring(p, 24, color, 0, health, 3);
}
void cage(Scene &s, Vec2 p, Color bars, bool open = false) {
    s.ring(p, 38, bars, 0, 1, 4);
    if (!open)
        for (int i = -2; i <= 2; ++i) {
            const float x = float(i) * 14, y = std::sqrt(38.f * 38 - x * x);
            s.line(p + Vec2{x, -y}, p + Vec2{x, y}, bars, 3);
        }
}
}
std::vector<Sketch> all() {
    std::vector<Sketch> list;
    list.push_back({"478-a", crowd, [](Scene &s) {
                        s.glow(at(79, 75), 34, mana);
                        s.diamond(at(79, 75), 15, mana);
                        const Vec2 dropped = at(81.9f, 81.4f);
                        s.glow(dropped, 34, mana);
                        s.diamond(dropped, 15, mana);
                        s.ring(at(81, 79.5f), 34, faded(mana, 0.9f));
                        s.label("+30 MANA", at(81, 79.5f), mana);
                    }});
    list.push_back({"478-b", crowd, [](Scene &s) {
                        const auto gift = [&](Vec2 p, Color c, float left, bool heart) {
                            s.circle(p, 17, faded(c, 0.3f));
                            if (heart)
                                s.cross(p, 9, c);
                            else
                                s.diamond(p, 12, c);
                            s.ring(p, 23, c, 0, left, 3);
                        };
                        gift(at(79, 75), mana, 1, false);
                        gift(at(81.9f, 81.4f), mana, 0.6f, false);
                        gift(at(82, 77.6f), life, 0.25f, true);
                        const Vec2 crate = at(82, 82);
                        s.circle(crate, 24, {0.65f, 0.45f, 0.2f});
                        s.line(crate + Vec2{-14, -12}, crate + Vec2{3, 2}, ink, 3);
                        s.line(crate + Vec2{3, 2}, crate + Vec2{-4, 14}, ink, 3);
                        s.line(crate + Vec2{3, 2}, crate + Vec2{16, -5}, ink, 3);
                        s.diamond(crate + Vec2{0, 0}, 7, mana);
                    }});
    list.push_back({"478-c", crowd, [](Scene &s) {
                        const Vec2 p = at(81, 79.5f);
                        for (int i = 0; i < 3; ++i) {
                            const Vec2 q = p + Vec2{95.f - 22 * float(i), 62.f - 14 * float(i)};
                            s.diamond(q, 13 - 3 * float(i), faded(mana, 1 - 0.25f * float(i)));
                        }
                        s.diamond(at(79, 75), 15, mana);
                        const Vec2 star = at(82, 77.3f);
                        s.glow(star, 44, power);
                        s.circle(star, 18, power);
                        for (int i = 0; i < 3; ++i)
                            s.line(star + Vec2{-9, -7 + 7.f * float(i)}, star + Vec2{9, -7 + 7.f * float(i)}, ink, 3);
                        s.ring(p, 30, power, 0, 0.7f, 4);
                        for (int i = 1; i <= 4; ++i)
                            s.circle(p + Vec2{38, 11} * float(i) * 1.05f, 7, {1, 0.3f, 0});
                        s.label("RAPID FIRE 6 S", p, power);
                    }});
    const auto elites = [](Scene &s) {
        s.player(81, 79.5f);
        s.enemy(82, 85);
        s.enemy(80, 75.6f);
        s.arrow(82, 82.9f, 81, 79.5f);
    };
    list.push_back({"479-elite-a", elites, [](Scene &s) {
                        const Vec2 p = at(80.7f, 81.6f);
                        s.enemy_mark(p, 32, dotio::state_color::attack);
                        s.ring(p, 36, gold, 0, 1, 4);
                        for (int i = 0; i < 9; ++i)
                            s.circle(p + polar(float(i) / 9 - 0.25f) * 48, 5.5f, i < 6 ? gold : Color{0.3f, 0.3f, 0.3f});
                    }});
    list.push_back({"479-elite-b", elites, [](Scene &s) {
                        const Vec2 p = at(80.7f, 81.6f);
                        s.enemy_mark(p, 28, dotio::state_color::attack);
                        s.ring(p, 40, {0.75f, 0.85f, 0.95f}, 0.58f, 0.96f, 9);
                        const Vec2 spark = p + polar(0.52f) * 47;
                        for (int i = 0; i < 5; ++i)
                            s.line(spark, spark + polar(0.38f + 0.07f * float(i)) * 20, white, 2.5f);
                        s.circle(spark, 7, {1, 0.3f, 0});
                    }});
    list.push_back({"479-elite-c", [elites](Scene &s) {
                        elites(s);
                        s.enemy(79.6f, 82.4f);
                        s.enemy(81.8f, 80.7f);
                    }, [](Scene &s) {
                        const Vec2 p = at(80.7f, 81.6f);
                        s.circle(p, 165, faded(gold, 0.13f));
                        s.ring(p, 165, faded(gold, 0.75f), 0, 1, 3);
                        s.enemy_mark(p, 28, dotio::state_color::attack);
                        for (int i = -1; i <= 1; ++i)
                            s.triangle(p + Vec2{13.f * float(i), -36}, 11, 0.75f, gold);
                        for (const Vec2 q : {at(79.6f, 82.4f), at(81.8f, 80.7f)}) {
                            s.enemy_mark(q, 20, dotio::state_color::attack);
                            s.ring(q, 25, gold, 0, 1, 3);
                            for (int i = 1; i <= 2; ++i)
                                s.line(q + Vec2{24.f + 9 * float(i), -8}, q + Vec2{24.f + 9 * float(i), 8}, gold, 3);
                        }
                    }});
    const auto alone = [](Scene &s) {
        s.player(81, 79.5f, 85, 70);
        s.enemy(82, 85);
    };
    const auto the_hunter = [](Scene &s, Vec2 p) {
        s.glow(p, 60, hunter);
        s.circle(p, 27, hunter);
        s.triangle(p, 15, 0.f, white);
        s.ring(p, 33, white, 0, 0.8f, 3);
    };
    list.push_back({"479-hunter-a", alone, [](Scene &s) {
                        s.text("A HUNTER IS COMING", {640, 150}, {1, 0.35f, 0.4f}, 2.4f);
                        s.text("12 S", {640, 200}, white, 1.8f);
                        const Vec2 edge = s.world().get_player().body.position + Vec2{-600, 60};
                        s.triangle(edge, 26, 0.47f, hunter);
                    }});
    list.push_back({"479-hunter-b", [alone](Scene &s) { alone(s); }, [the_hunter](Scene &s) {
                        const Vec2 p = at(81, 74.4f);
                        const std::array<Vec2, 5> route{p, at(81, 76), at(81, 77.2f), at(81, 78.2f), at(81, 79)};
                        for (std::size_t i = 0; i + 1 < route.size(); ++i)
                            for (int dash = 0; dash < 4; ++dash) {
                                const auto a = route[i] + (route[i + 1] - route[i]) * (0.25f * float(dash));
                                s.line(a, a + (route[i + 1] - route[i]) * 0.13f, faded(hunter, 0.9f), 5);
                            }
                        the_hunter(s, p);
                        s.label("HUNTER", p, {1, 0.45f, 0.5f}, 40);
                        s.text("BREAK ITS LINE OF SIGHT FOR 8 S AND IT LOSES YOU", {760, 640}, white, 1.4f);
                    }});
    list.push_back({"479-hunter-c", alone, [](Scene &s) {
                        const Vec2 middle = s.w(s.world().get_player().body.position);
                        for (int i = 0; i < 16; ++i) {
                            const float d = 15.f * float(16 - i) / s.zoom;
                            s.runtime.renderer().box(middle + Vec2{-640.f / s.zoom + d / 2, 0}, {d / 2, 360.f / s.zoom},
                                                     0, faded(hunter, 0.055f));
                        }
                    }});
    const auto fight = [](Scene &s) {
        s.player(81, 79.5f);
        s.enemy(82, 84.4f);
        s.enemy(79, 82);
        s.arrow(82, 83, 81.5f, 80.5f);
    };
    list.push_back({"480-a", fight, [](Scene &s) {
                        const Vec2 held = at(79, 75);
                        cage(s, held, {0.7f, 0.7f, 0.75f}, false);
                        s.circle(held, 16, faded(friendly, 0.55f));
                        const Vec2 a = at(81.35f, 78.5f);
                        ally(s, a, 0.75f);
                        for (int i = 1; i <= 3; ++i)
                            s.circle(a + kinetra::normalized(at(82, 84) - a) * (75.f * float(i) + 10), 6, friendly);
                    }});
    list.push_back({"480-b", fight, [](Scene &s) {
                        const Vec2 held = at(79, 75);
                        cage(s, held, {0.75f, 0.5f, 0.25f});
                        s.circle(held, 16, faded(friendly, 0.7f));
                        s.line(held + Vec2{20, -20}, held + Vec2{34, 8}, white, 3);
                        s.line(held + Vec2{34, 8}, held + Vec2{22, 24}, white, 3);
                        const std::array<Vec2, 3> line{at(81.1f, 78.7f), at(81.2f, 78), at(81.1f, 77.3f)};
                        const std::array<float, 3> health{0.9f, 0.5f, 0.3f};
                        for (std::size_t i = 0; i < line.size(); ++i)
                            ally(s, line[i], health[i]);
                        for (int i = 1; i <= 2; ++i)
                            s.circle(line[0] + kinetra::normalized(at(82, 84) - line[0]) * (90.f * float(i)), 6, friendly);
                        s.line(at(79.4f, 81.3f), at(79.55f, 81.0f), {1, 0.8f, 0.8f}, 2);
                    }});
    list.push_back({"480-c", [](Scene &s) {
                        s.player(79.35f, 74.4f, 70, 38);
                        s.enemy(82, 79);
                    }, [](Scene &s) {
                        const Vec2 held = at(79, 75);
                        s.ring(held, 58, faded(white, 0.25f), 0, 1, 5);
                        s.ring(held, 58, mana, 0, 0.6f, 6);
                        cage(s, held, {0.7f, 0.7f, 0.75f});
                        s.circle(held, 16, faded(friendly, 0.7f));
                        own_player(s);
                        s.label("STAY: 24 / 40 MANA", held, mana, 74);
                    }});
    const auto run = [](Scene &s) {
        s.player(81, 79.5f);
        s.enemy(82, 84.4f);
        s.enemy(79, 82);
    };
    const auto shade = [](Scene &s, Vec2 p, float strength) { s.circle(p, 20, faded({0.72f, 0.6f, 1}, strength)); };
    list.push_back({"1120-a", run, [shade](Scene &s) { shade(s, at(81.6f, 81.2f), 0.45f); }});
    list.push_back({"1120-b", run, [shade](Scene &s) {
                        const Vec2 p = at(81.6f, 81.2f);
                        const std::array<Vec2, 6> trail{at(81, 77.8f), at(81.1f, 78.5f), at(81.45f, 79.2f),
                                                        at(81.6f, 79.9f), at(81.6f, 80.6f), p};
                        for (std::size_t i = 0; i + 1 < trail.size(); ++i)
                            s.line(trail[i], trail[i + 1], faded({0.72f, 0.6f, 1}, 0.12f + 0.07f * float(i)), 9);
                        shade(s, p, 0.45f);
                        s.ring(p, 25, faded(white, 0.6f), 0, 1, 2);
                        for (int i = 1; i <= 2; ++i)
                            s.circle(p + Vec2{70, 12} * float(i), 7, faded({1, 0.5f, 0.3f}, 0.4f));
                        s.label("BEST 2:41", p, {0.8f, 0.72f, 1}, 30);
                        s.text("3 KILLS AHEAD OF YOUR BEST", {640, 92}, friendly, 1.7f);
                    }});
    list.push_back({"1120-c", run, [](Scene &s) {
                        const Vec2 edge = s.world().get_player().body.position + Vec2{600, 90};
                        s.triangle(edge, 24, 0.f, {0.72f, 0.6f, 1});
                        s.label("BEST", edge - Vec2{60, 0}, {0.8f, 0.72f, 1}, 24);
                        s.text("3 KILLS BEHIND YOUR BEST", {640, 92}, {1, 0.6f, 0.5f}, 1.7f);
                    }});
    return list;
}
void draw(const Sketch &sketch, const std::filesystem::path &path) {
    static kinetra::Runtime runtime("Dotio sketches", width, height);
    runtime.pacer().limit_frames(false);
    runtime.poll(false);
    runtime.reader().read_back(true);
    Scene scene(runtime, 42);
    runtime.camera.pixels_per_unit = scene.zoom;
    runtime.camera.viewport = {width, height};
    scene.app.advance(0, {}, runtime.camera);
    sketch.stage(scene);
    scene.app.advance(1e-9, {}, runtime.camera);
    runtime.camera.pixels_per_unit = scene.zoom;
    runtime.camera.position = dotio::to_world(scene.world().get_player().body.position);
    kinetra::SettingsOverlay settings({}, {});
    kinetra::DebugMenu menu;
    dotio::render(runtime, scene.app, settings, menu, nullptr, [&](const kinetra::Camera2D &) { sketch.over(scene); });
    const auto &frame = runtime.reader().frame();
    std::vector<std::uint8_t> rgb(std::size_t(frame.width) * std::size_t(frame.height) * 3);
    for (std::size_t i = 0; i < rgb.size() / 3; ++i)
        std::copy_n(frame.rgba.data() + i * 4, 3, rgb.data() + i * 3);
    capture::write_png(path, std::uint32_t(frame.width), std::uint32_t(frame.height), rgb);
}
}
