#include "kinetra_lab/gif_button.h"
#include "kinetra_lab/guide.h"
#include "kinetra_lab/testing/touch_session.h"
#include "ride_helpers.h"

#include "skatepark/look.h"
#include "skatepark/pieces.h"
#include "skatepark/presentation/appearance.h"
#include "skatepark/presentation/park_model.h"
#include "skatepark/presentation/ride_camera.h"
#include "skatepark/presentation/ride_screen.h"
#include "skatepark/presentation/rider_model.h"
#include "skatepark/presentation/screen_parts.h"
#include "skatepark/presentation/session.h"
#include "skatepark/presentation/skateboard.h"
#include "skatepark/presentation/watch_screen.h"

#include <kinetra/runtime/frame_time_graph.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/ui/draw.h>
#include <kinetra/runtime/ui/explain_mode.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <iterator>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using kinetra::Key;
using kinetra::Vec2;
using kinetra::Vec3;
using skatepark::RideAction;
using skatepark::RideView;

namespace {

constexpr Vec2 desktop{1280, 800}, phone{390, 844}, phone_on_its_side{844, 390};
constexpr auto gif_button = kinetra::SettingsOverlay::gif_cell(kinetra::GifButton::shown);

skatepark::Park small_park() {
    return {skatepark::testing::ground(24, 24)};
}

std::shared_ptr<kinetra_lab::GuideMemory> with_gif_button() {
    auto guide = std::make_shared<kinetra_lab::GuideMemory>();
    guide->gif = std::make_shared<kinetra_lab::GifPress>();
    return guide;
}

struct Player {
    explicit Player(Vec2 viewport = desktop, const skatepark::Park &park = small_park(),
                    const skatepark::Spot &start = {.place = {-9, 0}},
                    const std::shared_ptr<kinetra_lab::GuideMemory> &guide = {})
        : session(skatepark::create_session(park, start, guide)), touch{*session, {}} {
        touch.camera.viewport = viewport;
        touch.frames();
    }

    void ride(double seconds) { touch.frames(static_cast<int>(seconds * 60)); }
    void hold(Key key, double seconds) {
        touch.input.press(key);
        ride(seconds);
        touch.input.release(key);
        touch.frames(1);
    }
    void tap(Key key) {
        touch.input.tap(key);
        touch.frames();
    }
    void click(Vec2 at) {
        touch.input.move_to(at).click();
        touch.frames();
    }
    void finger(Vec2 at) {
        touch.input.touch_tap(3, at);
        touch.frames();
    }
    Vec2 middle_of(std::string_view card) const {
        for (const auto &entry : session->explained().entries())
            if (entry.card == card)
                return entry.rect.center();
        FAIL("nothing on the screen has the card " << card);
        return {};
    }
    Vec2 button(RideAction action) const {
        return skatepark::button_rect(action, touch.camera.viewport).center();
    }
    std::size_t unexplained() const {
        return kinetra::ui::unexplained(session->explained(), session->cards()).size();
    }
    const skatepark::RiderState &state() const { return session->rider().state(); }
    Vec3 board() const { return state().board.pose().position; }
    float turned() const {
        const auto ahead = state().board.forward();
        return kinetra::atan2(ahead.y, ahead.x);
    }

    std::unique_ptr<skatepark::RideSession> session;
    kinetra_lab::testing::TouchSession touch;
};

struct Pad {
    Key up, down, left, right;
};

constexpr std::array ways{Pad{Key::w, Key::s, Key::a, Key::d}, Pad{Key::up, Key::down, Key::left, Key::right},
                          Pad{Key::pad_up, Key::pad_down, Key::pad_left, Key::pad_right}};

struct Apart {
    std::size_t stray{}, bare{}, compared{};
};

struct Drawn {
    explicit Drawn(const std::vector<kinetra::LitPiece> &pieces) {
        for (const auto &piece : pieces) {
            const auto &mesh = piece.mesh->mesh();
            const auto at = [&](std::size_t corner) {
                return piece.pose.position +
                       kinetra::rotated(mesh.vertices[mesh.indices[corner]].position, piece.pose.rotation);
            };
            for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3)
                triangles.push_back({at(i), at(i + 1), at(i + 2)});
        }
    }

    std::vector<std::array<Vec3, 3>> over(const kinetra::Aabb3 &box) const {
        std::vector<std::array<Vec3, 3>> found;
        std::ranges::copy_if(triangles, std::back_inserter(found), [&](const auto &corners) {
            const auto &[a, b, c] = corners;
            return std::max({a.x, b.x, c.x}) >= box.min.x && std::min({a.x, b.x, c.x}) <= box.max.x &&
                   std::max({a.y, b.y, c.y}) >= box.min.y && std::min({a.y, b.y, c.y}) <= box.max.y;
        });
        return found;
    }

    static float top(const std::vector<std::array<Vec3, 3>> &triangles, Vec2 at) {
        constexpr float edge = 1e-4f;
        float highest = -1e9f;
        for (const auto &[a, b, c] : triangles) {
            const auto across = [&](Vec3 from, Vec3 to) {
                return kinetra::cross(Vec2{to.x - from.x, to.y - from.y}, at - Vec2{from.x, from.y});
            };
            const float whole = across(a, b) + across(b, c) + across(c, a);
            if (whole <= 0)
                continue;
            const float for_a = across(b, c) / whole, for_b = across(c, a) / whole,
                        for_c = across(a, b) / whole;
            if (std::min({for_a, for_b, for_c}) > -edge)
                highest = std::max(highest, a.z * for_a + b.z * for_b + c.z * for_c);
        }
        return highest;
    }

    std::vector<std::array<Vec3, 3>> triangles;
};

Apart drawn_apart(const skatepark::Park &park, const std::vector<kinetra::LitPiece> &pieces) {
    constexpr float close = 0.02f, above = 20, level = 0.3f, inside = 0.47f;
    constexpr Vec2 beside_a_joint{0.004f, 0.002f};
    constexpr int points = 13;
    auto real = skatepark::land_around(park);
    for (const auto &part : park)
        for (const auto &each : skatepark::solids(part))
            real.push_back(each.solid);
    const auto place = skatepark::park_scene(park);
    Apart found;
    for (const auto &piece : pieces)
        for (const auto &vertex : piece.mesh->mesh().vertices)
            if (!place.scene.nearest(
                    piece.pose.position + kinetra::rotated(vertex.position, piece.pose.rotation), close))
                ++found.stray;
    const Drawn drawn(pieces);
    for (const auto &solid : real) {
        const auto box = kinetra::bounds(solid);
        const auto near = drawn.over(box);
        const Vec3 step = (box.max - box.min) / static_cast<float>(points);
        for (int row = 0; row < points; ++row)
            for (int column = 0; column < points; ++column) {
                const Vec2 at{box.min.x + step.x * (static_cast<float>(column) + inside),
                              box.min.y + step.y * (static_cast<float>(row) + inside)};
                const auto same = [&](Vec2 here) -> std::optional<bool> {
                    const auto hit = place.scene.cast({{here.x, here.y, above}, {0, 0, -1}}, 2 * above);
                    if (!hit || hit->surface.normal.z < level ||
                        std::ranges::find(place.around, hit->solid) != place.around.end())
                        return std::nullopt;
                    return std::abs(Drawn::top(near, here) - hit->point().z) < close / hit->surface.normal.z;
                };
                const auto straight = same(at);
                if (!straight)
                    continue;
                ++found.compared;
                if (!*straight && !same(at + beside_a_joint).value_or(false) &&
                    !same(at - beside_a_joint).value_or(false))
                    ++found.bare;
            }
    }
    return found;
}

float away(Vec3 one, Vec3 other) {
    return kinetra::length(one - other);
}

}

TEST_CASE("Push, brake and lean answer the letters, the arrows and the controller alike") {
    for (const auto &way : ways) {
        CAPTURE(int(way.up));
        Player player;
        player.hold(way.up, 1);
        const float pushed = player.session->rider().speed();
        CHECK(pushed > 3);
        player.hold(way.down, 0.4);
        CHECK(player.session->rider().speed() < pushed - 0.5f);

        player.hold(way.up, 0.5);
        const float straight = player.turned();
        player.hold(way.left, 0.5);
        const float to_the_left = player.turned();
        CHECK(to_the_left > straight + 0.1f);
        player.hold(way.right, 1);
        CHECK(player.turned() < to_the_left - 0.1f);
    }
}

TEST_CASE("Holding pop crouches and letting go jumps, on the space bar and on the controller's A") {
    for (const auto key : {Key::space, Key::pad_a}) {
        CAPTURE(int(key));
        Player player;
        player.touch.input.press(key);
        player.ride(0.3);
        CHECK(player.state().stance == skatepark::Stance::crouching);
        CHECK(player.state().pops == 0);
        player.touch.input.release(key);
        player.ride(0.3);
        CHECK(player.state().pops == 1);
        CHECK(player.session->rider().airborne());
        player.ride(1.5);
        CHECK_FALSE(player.session->rider().airborne());
        CHECK(player.state().falls == 0);
    }
}

TEST_CASE("Camera, restart and pause answer their key, a click and a finger on the same button") {
    struct Way {
        const char *name;
        Vec2 viewport;
        void (*use)(Player &, Key, RideAction);
    };
    const auto by_key = [](Player &player, Key key, RideAction) { player.tap(key); };
    const auto by_mouse = [](Player &player, Key, RideAction action) { player.click(player.button(action)); };
    const auto by_finger = [](Player &player, Key, RideAction action) {
        player.finger(player.button(action));
    };
    for (const auto &way : {Way{"key", desktop, by_key}, Way{"mouse", desktop, by_mouse},
                            Way{"finger", phone, by_finger}, Way{"finger", phone_on_its_side, by_finger}}) {
        CAPTURE(way.name);
        CAPTURE(way.viewport.x);
        Player player(way.viewport);
        const auto start = player.board();

        way.use(player, Key::c, RideAction::camera);
        CHECK(player.session->view() == RideView::map);
        way.use(player, Key::c, RideAction::camera);
        CHECK(player.session->view() == RideView::behind);

        player.hold(Key::w, 1);
        REQUIRE(away(player.board(), start) > 1.5f);
        way.use(player, Key::p, RideAction::pause);
        CHECK(player.session->paused());
        const auto held = player.state().ticks;
        player.ride(0.5);
        CHECK(player.state().ticks == held);
        way.use(player, Key::p, RideAction::pause);
        CHECK_FALSE(player.session->paused());
        player.ride(0.1);
        CHECK(player.state().ticks > held);

        way.use(player, Key::r, RideAction::restart);
        CHECK(away(player.board(), start) < 0.1f);
        CHECK(player.session->rider().speed() < 0.2f);
        CHECK(player.session->view() == RideView::behind);
    }
}

TEST_CASE("Fingers ride on a phone held either way: the stick left, POP and TRICK right") {
    for (const Vec2 viewport : {phone, phone_on_its_side}) {
        CAPTURE(viewport.x);
        Player player(viewport);
        player.touch.show_controls();
        for (const char *card : {"skatepark.hud.stick", "skatepark.hud.pop", "skatepark.hud.trick"})
            REQUIRE(player.touch.shows(card));
        const Vec2 thumb = player.middle_of("skatepark.hud.stick");
        player.touch.input.touch_down(1, thumb);
        player.touch.frames(2);
        player.touch.input.touch_move(1, thumb - Vec2{0, 80});
        player.ride(1);
        const float pushed = player.session->rider().speed();
        CHECK(pushed > 3);
        const auto pop = player.middle_of("skatepark.hud.pop");
        player.touch.input.touch_down(2, pop);
        player.ride(0.25);
        CHECK(player.state().stance == skatepark::Stance::crouching);
        player.touch.input.touch_up(2);
        player.ride(0.1);
        CHECK(player.state().pops == 1);
        player.touch.input.touch_up(1);
        player.touch.frames();
        player.finger(player.middle_of("skatepark.hud.trick"));
        CHECK(player.state().pops == 1);
        CHECK(player.unexplained() == 0);
    }
}

TEST_CASE("The settings panel and explain mode hold the ride, and no press reaches it behind them") {
    for (const bool explain : {false, true}) {
        CAPTURE(explain);
        Player player;
        player.hold(Key::w, 0.5);
        const auto toggle = [&] {
            if (explain)
                player.click(kinetra_lab::Guide::help_rect().center());
            else
                player.tap(Key::control);
        };
        toggle();
        CHECK(player.session->explaining() == explain);
        const auto held = player.state().ticks;
        const auto pops = player.state().pops;
        for (const auto key : {Key::w, Key::space, Key::c, Key::p, Key::r})
            player.tap(key);
        CHECK(player.state().ticks == held);
        CHECK(player.state().pops == pops);
        CHECK(player.session->view() == RideView::behind);
        CHECK_FALSE(player.session->paused());
        CHECK(player.unexplained() == 0);
        toggle();
        player.ride(0.2);
        CHECK(player.state().ticks > held);
        CHECK(player.state().pops == pops);
    }
}

TEST_CASE("Explain mode names the part of the park under the pointer, and every kind has its card") {
    Player player;
    player.click(kinetra_lab::Guide::help_rect().center());
    player.touch.input.move_to({640, 700});
    player.touch.frames();
    CHECK(player.touch.shows(skatepark::card_of(skatepark::PartKind::ground)));
    player.touch.input.move_to({640, 60});
    player.touch.frames();
    CHECK_FALSE(player.touch.shows(skatepark::card_of(skatepark::PartKind::ground)));
    for (int kind = 0; kind < int(skatepark::PartKind::count); ++kind) {
        CAPTURE(kind);
        CHECK(player.session->cards().contains(skatepark::card_of(static_cast<skatepark::PartKind>(kind))));
    }
}

TEST_CASE("Explain mode names the rider under the pointer, and the ground beside the rider") {
    for (const Vec2 viewport : {desktop, phone, phone_on_its_side}) {
        CAPTURE(viewport.x);
        Player player(viewport);
        player.click(kinetra_lab::Guide::help_rect().center());
        const auto at = player.state().board.pose().position;
        const kinetra::EyeCamera eye{player.session->eye(), viewport};
        const auto card_at = [&](Vec3 place) {
            const auto seen = eye.screen(place);
            REQUIRE(seen);
            player.touch.input.move_to(*seen);
            player.touch.frames();
            const auto *entry =
                kinetra::ui::explained_at(player.session->explained(), *seen, player.touch.camera);
            return entry ? entry->card : std::string{};
        };
        CHECK(card_at(at + Vec3{0, 0, 1}) == "skatepark.ride.rider");
        CHECK(card_at(at + Vec3{0, 1.2f, 0}) == skatepark::card_of(skatepark::PartKind::ground));
    }
}

TEST_CASE("Explain mode names the rider over every piece of the body that is drawn, the helmet as well") {
    const skatepark::RiderModel model;
    for (const Vec2 viewport : {desktop, phone, phone_on_its_side}) {
        CAPTURE(viewport.x);
        Player player(viewport);
        player.click(kinetra_lab::Guide::help_rect().center());
        const auto place = skatepark::park_scene(small_park());
        const skatepark::RiderFigure figure(place.scene, player.state());
        std::vector<kinetra::LitPiece> pieces;
        model.show(figure.pose(), 1, pieces);
        REQUIRE_FALSE(pieces.empty());
        const kinetra::EyeCamera eye{player.session->eye(), viewport};
        for (std::size_t piece = 0; piece < pieces.size(); ++piece) {
            CAPTURE(piece);
            const auto &vertices = pieces[piece].mesh->mesh().vertices;
            Vec3 low = vertices.front().position, high = low;
            for (const auto &[at, normal] : vertices) {
                low = {std::min(low.x, at.x), std::min(low.y, at.y), std::min(low.z, at.z)};
                high = {std::max(high.x, at.x), std::max(high.y, at.y), std::max(high.z, at.z)};
            }
            const auto seen = eye.screen(kinetra::to_world(pieces[piece].pose, (low + high) / 2));
            REQUIRE(seen);
            const auto *entry =
                kinetra::ui::explained_at(player.session->explained(), *seen, player.touch.camera);
            CHECK((entry ? entry->card : std::string{}) == "skatepark.ride.rider");
        }
    }
}

TEST_CASE("Everything shown has a card, in both views, on a phone and a desktop") {
    for (const Vec2 viewport : {desktop, phone, phone_on_its_side})
        for (const bool map : {false, true}) {
            CAPTURE(viewport.x);
            CAPTURE(map);
            Player player(viewport);
            if (map)
                player.tap(Key::c);
            player.touch.show_controls();
            CHECK(player.unexplained() == 0);
            player.tap(Key::control);
            CHECK(player.unexplained() == 0);
        }
}

TEST_CASE("The buttons stay on the screen, off each other and off the GIF button, and hold their words") {
    for (const Vec2 viewport : {desktop, phone, phone_on_its_side, Vec2{360, 640}, Vec2{320, 568}}) {
        CAPTURE(viewport.x);
        const kinetra::ui::Rect screen{{0, 0}, viewport};
        std::vector taken{gif_button};
        for (const auto action : skatepark::screen_actions) {
            const auto button = skatepark::button_rect(action, viewport);
            for (const auto &other : taken)
                CHECK_FALSE(kinetra_lab::testing::covers(button, other));
            CHECK(screen.contains(button.corner));
            CHECK(screen.contains(button.corner + button.size));
            taken.push_back(button);
        }
        const auto theme = kinetra::ui::default_theme();
        for (const auto &[action, word] : {std::pair{RideAction::build, "BUILD"},
                                           {RideAction::watch, "WATCH"},
                                           {RideAction::camera, "CAMERA"},
                                           {RideAction::restart, "RESTART"},
                                           {RideAction::pause, "PAUSE"}})
            CHECK(skatepark::button_rect(action, viewport).size.x >=
                  kinetra::ui::text_width(theme, kinetra::ui::TextRole::body, word) + 2);
    }
}

TEST_CASE(
    "A press on GIF asks for one GIF and reaches neither the ride nor the builder, by mouse and finger") {
    enum class Way { none, mouse, finger };
    constexpr std::array across{0.05f, 0.5f, 0.95f};
    for (const Vec2 viewport : {desktop, Vec2{320, 568}})
        for (const bool building : {false, true}) {
            CAPTURE(viewport.x);
            CAPTURE(building);
            const auto played = [&](Way way) {
                CAPTURE(int(way));
                const auto guide = with_gif_button();
                auto player = std::make_unique<Player>(viewport, small_park(),
                                                       skatepark::Spot{.place = {-9, 0}}, guide);
                if (building)
                    player->tap(Key::b);
                else
                    player->hold(Key::w, 0.3);
                REQUIRE(player->session->build().open() == building);
                auto &input = player->touch.input;
                for (const float part : across) {
                    CAPTURE(part);
                    const Vec2 at = gif_button.corner + Vec2{gif_button.size.x * part, gif_button.size.y / 2};
                    if (way == Way::mouse)
                        input.move_to(at).press_button(kinetra::MouseButton::left);
                    if (way == Way::finger)
                        input.touch_down(3, at);
                    player->touch.frames(4);
                    if (way == Way::mouse)
                        input.release_button(kinetra::MouseButton::left);
                    if (way == Way::finger)
                        input.touch_up(3);
                    player->touch.frames(4);
                    CHECK(guide->gif->take() == (way != Way::none));
                    CHECK_FALSE(guide->gif->take());
                }
                return player;
            };
            const auto quiet = played(Way::none);
            for (const auto way : {Way::mouse, Way::finger}) {
                CAPTURE(int(way));
                const auto pressed = played(way);
                CHECK(pressed->state() == quiet->state());
                CHECK(pressed->session->view() == quiet->session->view());
                CHECK(pressed->session->paused() == quiet->session->paused());
                CHECK(pressed->session->build().open() == building);
                CHECK(pressed->session->park().size() == quiet->session->park().size());
                CHECK(pressed->unexplained() == 0);
            }
        }
}

TEST_CASE("On a phone a finger between GIF and the button beside it presses one of the two, never both") {
    for (const auto &[viewport, beside] : {std::pair{Vec2{320, 568}, RideAction::camera},
                                           {Vec2{360, 640}, RideAction::camera},
                                           {phone, RideAction::build}}) {
        CAPTURE(viewport.x);
        const auto guide = with_gif_button();
        Player player(viewport, small_park(), {.place = {-9, 0}}, guide);
        const auto button = skatepark::button_rect(beside, viewport);
        REQUIRE(button.center().y == doctest::Approx(gif_button.center().y));
        for (const auto action : skatepark::screen_actions) {
            const auto other = skatepark::button_rect(action, viewport);
            REQUIRE((other.top() > button.bottom() || other.left() >= button.left()));
        }
        int gifs = 0, others = 0;
        for (float x = gif_button.left() + 1; x < button.right(); x += 2) {
            CAPTURE(x);
            const auto view = player.session->view();
            player.finger({x, gif_button.center().y});
            const bool gif = guide->gif->take(), built = player.session->build().open();
            const bool other = built || player.session->view() != view;
            CHECK_FALSE((gif && other));
            const bool touching = button.left() - gif_button.right() < 10;
            CHECK((gif || other || (!touching && x > gif_button.right() && x < button.left())));
            if (x < gif_button.right())
                CHECK(gif);
            if (x > button.left())
                CHECK(other);
            CHECK(built == (other && beside == RideAction::build));
            gifs += gif;
            others += other;
            if (built)
                player.tap(Key::b);
            REQUIRE_FALSE(player.session->build().open());
        }
        CHECK(gifs >= 17);
        CHECK(others >= 17);
    }
}

TEST_CASE("On a phone, a finger on GIF beside the thumbs that ride leaves the ride as it was") {
    const auto ridden = [](bool finger_on_gif) {
        const auto guide = with_gif_button();
        auto player = std::make_unique<Player>(phone, small_park(), skatepark::Spot{.place = {-9, 0}}, guide);
        player->touch.show_controls();
        auto &input = player->touch.input;
        const Vec2 thumb = player->middle_of("skatepark.hud.stick");
        input.touch_down(1, thumb);
        player->touch.frames(2);
        input.touch_move(1, thumb - Vec2{0, 80});
        player->ride(0.5);
        input.touch_down(2, player->middle_of("skatepark.hud.pop"));
        player->ride(0.1);
        if (finger_on_gif)
            input.touch_down(3, gif_button.center());
        player->ride(0.1);
        CHECK(player->state().stance == skatepark::Stance::crouching);
        CHECK(player->state().pops == 0);
        if (finger_on_gif)
            input.touch_move(3, player->button(RideAction::camera));
        player->ride(0.1);
        if (finger_on_gif)
            input.touch_up(3);
        player->ride(0.1);
        CHECK(player->state().pops == 0);
        input.touch_up(2);
        player->ride(0.1);
        CHECK(player->state().pops == 1);
        return player;
    };
    const auto quiet = ridden(false), pressed = ridden(true);
    CHECK(pressed->session->rider().speed() > 1);
    CHECK(pressed->state() == quiet->state());
    CHECK(pressed->session->view() == RideView::behind);
}

TEST_CASE("A press dragged from GIF onto a button presses no button, and one dragged onto GIF saves none") {
    for (const bool by_finger : {false, true})
        for (const auto action : skatepark::screen_actions) {
            CAPTURE(by_finger);
            CAPTURE(int(action));
            const auto guide = with_gif_button();
            Player player(phone, small_park(), {.place = {-9, 0}}, guide);
            player.hold(Key::w, 0.5);
            auto &input = player.touch.input;
            const auto drag = [&](Vec2 from, Vec2 to) {
                if (by_finger)
                    input.touch_down(3, from);
                else
                    input.move_to(from).press_button(kinetra::MouseButton::left);
                player.touch.frames(2);
                if (by_finger)
                    input.touch_move(3, to);
                else
                    input.move_to(to);
                player.touch.frames(2);
                if (by_finger)
                    input.touch_up(3);
                else
                    input.release_button(kinetra::MouseButton::left);
                player.touch.frames();
            };
            const auto rolled = player.state().ticks;
            drag(gif_button.center(), player.button(action));
            CHECK(guide->gif->take() == !by_finger);
            CHECK_FALSE(player.session->build().open());
            CHECK_FALSE(player.session->paused());
            CHECK(player.session->view() == RideView::behind);
            CHECK(player.state().ticks > rolled);
            CHECK(away(player.board(), {-9, 0, player.board().z}) > 0.3f);

            drag({phone.x / 2, phone.y / 3}, gif_button.center());
            CHECK_FALSE(guide->gif->take());
        }
}

TEST_CASE(
    "A finger on the edge of GIF, just under the bar, saves one and leaves the park and the ride alone") {
    const Vec2 edge{gif_button.center().x, gif_button.bottom() + 6};
    for (const bool building : {false, true}) {
        CAPTURE(building);
        const auto played = [&](std::optional<Vec2> tapped, std::optional<Vec2> dragged_from) {
            const auto guide = with_gif_button();
            auto player =
                std::make_unique<Player>(phone, small_park(), skatepark::Spot{.place = {-9, 0}}, guide);
            player->touch.show_controls();
            if (building)
                player->finger(player->button(RideAction::build));
            REQUIRE(player->session->build().open() == building);
            player->ride(1);
            auto &input = player->touch.input;
            if (tapped)
                input.touch_tap(3, *tapped);
            player->touch.frames(6);
            CHECK(guide->gif->take() == (tapped == edge));
            if (dragged_from)
                input.touch_down(4, *dragged_from);
            player->touch.frames(2);
            if (dragged_from)
                input.touch_move(4, *dragged_from + Vec2{40, 200});
            player->touch.frames(30);
            if (dragged_from)
                input.touch_up(4);
            player->touch.frames(3);
            CHECK_FALSE(guide->gif->take());
            return player;
        };
        const auto quiet = played(std::nullopt, std::nullopt), pressed = played(edge, edge);
        CHECK(pressed->state() == quiet->state());
        CHECK(pressed->session->build().marker() == quiet->session->build().marker());
        CHECK(pressed->session->park() == quiet->session->park());
        if (building) {
            const Vec2 beside = edge + Vec2{60, 0};
            INFO("a finger beside GIF at the same height does move the marker");
            CHECK_FALSE(played(beside, std::nullopt)->session->build().marker() ==
                        quiet->session->build().marker());
            CHECK_FALSE(played(std::nullopt, beside)->session->build().marker() ==
                        quiet->session->build().marker());
        }
    }
}

TEST_CASE("GIF works on a paused ride and on the map, and changes neither") {
    const auto guide = with_gif_button();
    Player player(phone, small_park(), {.place = {-9, 0}}, guide);
    player.tap(Key::c);
    player.tap(Key::p);
    REQUIRE(player.session->view() == RideView::map);
    REQUIRE(player.session->paused());
    const auto ticks = player.state().ticks;
    const auto camera = player.touch.camera;
    player.finger(gif_button.center());
    CHECK(guide->gif->take());
    player.click(gif_button.center());
    CHECK(guide->gif->take());
    CHECK(player.session->view() == RideView::map);
    CHECK(player.session->paused());
    CHECK(player.state().ticks == ticks);
    CHECK(player.touch.camera.pixels_per_unit == camera.pixels_per_unit);
    CHECK(away({player.touch.camera.position.x, player.touch.camera.position.y, 0},
               {camera.position.x, camera.position.y, 0}) == 0);
}

TEST_CASE("The GIF button stays after the panel's own rows change, and is no button under the open panel") {
    const auto guide = with_gif_button();
    std::string kept = "1 KB";
    guide->data_rows = [&kept] {
        return std::vector<kinetra::ActionRow>{{.label = "MY DATA", .on_press = [] {}, .info = kept}};
    };
    Player player(desktop, small_park(), {.place = {-9, 0}}, guide);
    kept = "2 KB";
    player.click(kinetra::SettingsOverlay::toolbar_cell(0, 64).center());
    REQUIRE(player.touch.shows("skatepark.settings.panel"));
    player.click(gif_button.center());
    CHECK_FALSE(guide->gif->take());
    player.tap(Key::control);
    REQUIRE_FALSE(player.touch.shows("skatepark.settings.panel"));
    CHECK(player.touch.shows("skatepark.settings.gif_button"));
    player.click(gif_button.center());
    CHECK(guide->gif->take());
}

TEST_CASE("Only a ride in a window shows the GIF button, a preview and a run without a window do not") {
    const auto window = with_gif_button();
    CHECK(
        Player(phone, small_park(), {.place = {-9, 0}}, window).touch.shows("skatepark.settings.gif_button"));
    for (const auto &guide :
         {std::shared_ptr<kinetra_lab::GuideMemory>{}, kinetra_lab::preview_memory(window)}) {
        Player player(phone, small_park(), {.place = {-9, 0}}, guide);
        CHECK_FALSE(player.touch.shows("skatepark.settings.gif_button"));
        player.click(gif_button.center());
        CHECK_FALSE(window->gif->take());
        CHECK_FALSE(player.session->build().open());
    }
}

TEST_CASE("The strip tells speed and state, and how to start until the rider rolls") {
    Player player;
    const auto shown = [&](std::string_view text) {
        for (const auto &row : player.session->strip())
            for (const auto &item : row)
                if (item.value.find(text) != std::string::npos || item.name.find(text) != std::string::npos)
                    return true;
        return false;
    };
    CHECK(shown("0 km/h"));
    CHECK(shown("Riding"));
    CHECK(player.session->strip().size() == 2);
    player.hold(Key::w, 1);
    CHECK_FALSE(shown("0 km/h"));
    CHECK(player.session->strip().size() == 1);
    player.hold(Key::space, 0.2);
    player.ride(0.3);
    CHECK(shown("In the air"));
}

TEST_CASE("The camera stays behind the board, looks where it goes, and never enters the concrete" *
          doctest::test_suite("long")) {
    Player player(desktop, skatepark::reference_park(), skatepark::reference_start());
    const auto place = skatepark::park_scene(skatepark::reference_park());
    const auto clear = [&] {
        const auto near = place.scene.nearest(player.session->eye().place, 1);
        return near ? near->surface.distance : 1.f;
    };
    float closest = 1, furthest = 0;
    int behind = 0, rolling = 0;
    const std::array legs{Key::w, Key::d, Key::w, Key::space, Key::a, Key::w, Key::a, Key::w, Key::space,
                          Key::d, Key::w, Key::a, Key::w,     Key::w, Key::d, Key::w, Key::w, Key::space};
    for (int lap = 0; lap < 2; ++lap)
        for (const auto leg : legs) {
            player.touch.input.press(leg);
            for (int frame = 0; frame < 36; ++frame) {
                player.touch.frames(1);
                const auto &eye = player.session->eye();
                closest = std::min(closest, clear());
                furthest = std::max(furthest, away(eye.place, player.board()));
                const auto velocity = player.state().board.velocity;
                if (kinetra::length(Vec2{velocity.x, velocity.y}) > 3) {
                    ++rolling;
                    const auto to_board = player.board() - eye.place;
                    behind += kinetra::dot(to_board, velocity) > 0;
                }
            }
            player.touch.input.release(leg);
        }
    CHECK(closest > skatepark::look::camera_radius * 0.5f);
    CHECK(furthest < 9);
    REQUIRE(rolling > 200);
    CHECK(behind > rolling * 9 / 10);
}

TEST_CASE("A restart cuts the camera to the start instead of flying it across the park") {
    Player player;
    const auto first = player.session->eye().place;
    player.hold(Key::w, 1.5);
    REQUIRE(away(player.session->eye().place, first) > 4);
    player.touch.input.tap(Key::r);
    player.touch.frames(2);
    CHECK(away(player.session->eye().place, first) < 0.3f);
}

TEST_CASE("The lens widens at speed, and calm mode keeps it still") {
    for (const bool calm : {false, true}) {
        skatepark::RideCamera camera;
        const kinetra::SolidScene nothing;
        const auto lens = [&] { return camera.view().field_of_view; };
        skatepark::Filmed filmed{.point = {}, .velocity = {0, 0, 0}, .ahead = {1, 0, 0}};
        camera.advance(nothing, filmed, 0, calm, desktop);
        const float still = lens();
        for (int frame = 0; frame < 240; ++frame) {
            filmed.velocity = {9, 0, 0};
            filmed.point.x += 9.f / 60;
            camera.advance(nothing, filmed, 1.0 / 60, calm, desktop);
        }
        if (calm)
            CHECK(lens() == doctest::Approx(still));
        else
            CHECK(lens() > still + 0.05f);
    }
}

TEST_CASE("The camera films anything that moves, the same at any frame rate") {
    const auto place = skatepark::park_scene({skatepark::testing::ground()});
    const auto film = [&](int rate) {
        skatepark::RideCamera camera;
        skatepark::Filmed filmed{.point = {-8, 0, 0.6f}, .velocity = {4, 0, 0}, .ahead = {1, 0, 0}};
        camera.cut(place.scene, filmed);
        for (int frame = 0; frame < 2 * rate; ++frame) {
            filmed.point.x += 4.f / static_cast<float>(rate);
            camera.advance(place.scene, filmed, 1.0 / rate, false, desktop);
        }
        return camera.view().place;
    };
    CHECK(away(film(30), film(120)) < 0.15f);
    CHECK(film(60).x < -1);
}

TEST_CASE("Between two ticks the board is drawn between them, and a restart is not smeared") {
    kinetra::RollingState from;
    from.position = {0, 0, 1};
    auto to = from;
    to.position = {0.1f, 0, 1};
    to.velocity = {12, 0, 0};
    skatepark::BoardMotion motion(from);
    CHECK(away(motion.seen(0.5f).pose.position, from.pose().position) < 1e-5f);
    motion.ticked(to, skatepark::feel::tick_seconds);
    CHECK(away(motion.seen(0).pose.position, from.pose().position) < 1e-5f);
    CHECK(away(motion.seen(1).pose.position, to.pose().position) < 1e-5f);
    CHECK(motion.seen(0.5f).pose.position.x == doctest::Approx(0.05f));
    CHECK(motion.seen(1).wheel_turn != motion.seen(0).wheel_turn);
    auto elsewhere = to;
    elsewhere.position = {-20, 9, 1};
    motion.ticked(elsewhere, skatepark::feel::tick_seconds);
    for (const float share : {0.f, 0.5f, 1.f})
        CHECK(away(motion.seen(share).pose.position, elsewhere.pose().position) < 0.2f);
}

TEST_CASE("Two boards are drawn side by side with one model") {
    const skatepark::SkateboardModel model;
    std::vector<kinetra::LitPiece> pieces;
    kinetra::RollingState one;
    one.position = {0, 0, 1};
    auto other = one;
    other.position = {3, 0, 1};
    model.show(skatepark::BoardMotion(one).seen(1), 1, pieces);
    const auto each = pieces.size();
    REQUIRE(each > 0);
    model.show(skatepark::BoardMotion(other).seen(1), 1, pieces);
    REQUIRE(pieces.size() == 2 * each);
    for (std::size_t piece = 0; piece < each; ++piece) {
        CHECK(pieces[piece].mesh == pieces[piece + each].mesh);
        CHECK(away(pieces[piece].pose.position + Vec3{3, 0, 0}, pieces[piece + each].pose.position) < 1e-4f);
    }
}

TEST_CASE("The park fits a phone's budget, and its open sky is worked out over many frames" *
          doctest::test_suite("long")) {
    const auto park = skatepark::reference_park();
    const auto place = skatepark::park_scene(park);
    skatepark::ParkModel model(park);
    CHECK(model.triangles() > 5000);
    CHECK(model.triangles() < 150000);
    CHECK(model.pieces().size() < 260);
    const auto openness = [&] {
        float least = 1;
        for (const auto &piece : model.pieces())
            for (const float open : piece.mesh->openness())
                least = std::min(least, open);
        return least;
    };
    CHECK_FALSE(model.shaded());
    CHECK(openness() == 1);
    const auto before = model.pieces();
    CHECK_FALSE(model.shade(place.scene, 1));
    CHECK(model.pieces().front().mesh == before.front().mesh);
    int frames = 0;
    while (!model.shaded() && frames < 100000) {
        (void)model.shade(place.scene, 4096);
        ++frames;
    }
    CHECK(model.shaded());
    CHECK(openness() < 0.7f);
    CHECK_FALSE(model.shade(place.scene, 4096));
}

TEST_CASE("Every kind of part is drawn, and what is drawn is where the solids are") {
    for (int turn = 0; turn < skatepark::turns; ++turn)
        for (const auto &part : skatepark::reference_park()) {
            auto turned = part;
            turned.turn = turn;
            turned.place = {};
            if (part.kind == skatepark::PartKind::terrain)
                continue;
            CAPTURE(skatepark::name(part.kind));
            CAPTURE(turn);
            const skatepark::Park park{turned};
            const auto [stray, bare, compared] = drawn_apart(park, skatepark::ParkModel(park).pieces());
            CHECK(stray == 0);
            CHECK(bare == 0);
            CHECK(compared > 100);
        }
}

TEST_CASE("The whole park and the land around it are drawn where their solids are" *
          doctest::test_suite("long")) {
    const auto park = skatepark::reference_park();
    const auto [stray, bare, compared] = drawn_apart(park, skatepark::ParkModel(park).pieces());
    CHECK(stray == 0);
    CHECK(bare == 0);
    CHECK(compared > 100);
}

TEST_CASE("A piece drawn too high and a piece left out are both noticed") {
    for (const auto &part : skatepark::reference_park()) {
        if (part.kind == skatepark::PartKind::terrain)
            continue;
        CAPTURE(skatepark::name(part.kind));
        const skatepark::Park park{part};
        const auto pieces = skatepark::ParkModel(park).pieces();
        auto lifted = pieces;
        lifted.front().pose.position.z += 3;
        CHECK(drawn_apart(park, lifted).stray > 0);
        auto fewer = pieces;
        fewer.erase(fewer.begin() + (part.kind == skatepark::PartKind::ground ? 1 : 0));
        CHECK(drawn_apart(park, fewer).bare > 0);
    }
}

TEST_CASE("The ride is the same at any frame rate") {
    const auto after = [](int rate) {
        Player player;
        player.touch.step = 1.0 / rate;
        player.touch.input.press(Key::w);
        player.touch.frames(rate);
        player.touch.input.release(Key::w);
        player.touch.input.press(Key::d);
        player.touch.frames(rate / 2);
        return player.board();
    };
    CHECK(away(after(30), after(120)) < 0.3f);
}

TEST_CASE("A restart close to the start puts the camera behind the board again") {
    Player player(desktop, {skatepark::testing::ground()}, {});
    const auto first = player.session->eye().place;
    const auto back_near_the_start = [&] {
        return std::abs(player.turned()) > 0.8f && std::abs(player.turned()) < 2.4f &&
               away(player.board(), {}) < 2.2f;
    };
    player.hold(Key::w, 0.65);
    player.touch.input.press(Key::a);
    for (int frame = 0; frame < 1200 && !back_near_the_start(); ++frame)
        player.touch.frames(1);
    player.touch.input.release(Key::a);
    REQUIRE(back_near_the_start());
    player.touch.input.tap(Key::r);
    player.touch.frames(2);
    CHECK(away(player.session->eye().place, first) < 0.3f);
    player.ride(2);
    CHECK(away(player.session->eye().place, first) < 0.3f);
}

TEST_CASE("Whoever rolls back down a ramp and falls off its platform gets up in front of the camera") {
    constexpr float gap = 0.3f, wall = 2;
    struct Ramp {
        float radius, height;
        double push;
    };
    int near = 0, far = 0;
    for (const auto &[radius, height, push] :
         {Ramp{1.35f, 0.5f, 1.4}, Ramp{1.8f, 0.5f, 0.6}, Ramp{1.8f, 0.7f, 0.6}}) {
        CAPTURE(radius);
        CAPTURE(height);
        const float flat = radius < 1.5f ? 3 : 4, length = flat + 4;
        Player player(desktop,
                      {skatepark::testing::ground(40, 40),
                       {.kind = skatepark::PartKind::platform,
                        .sizes = {{skatepark::Size::length, length},
                                  {skatepark::Size::width, 8},
                                  {skatepark::Size::height, height}}},
                       {.kind = skatepark::PartKind::platform,
                        .place = {-length / 2 - gap - wall / 2, 0},
                        .sizes = {{skatepark::Size::length, wall},
                                  {skatepark::Size::width, 8},
                                  {skatepark::Size::height, wall}}},
                       {.kind = skatepark::PartKind::quarter,
                        .place = {length / 2 - 1.5f, 0},
                        .base = height,
                        .turn = 4,
                        .sizes = {{skatepark::Size::radius, radius},
                                  {skatepark::Size::height, radius},
                                  {skatepark::Size::width, 6},
                                  {skatepark::Size::deck, 1}}}},
                      {.place = {2 - length / 2, 0}});
        player.hold(Key::w, push);
        for (int frame = 0; frame < 900 && player.state().falls == 0; ++frame)
            player.touch.frames(1);
        REQUIRE(player.state().falls > 0);
        auto lay = player.board();
        for (int frame = 0; frame < 600 && player.state().stance == skatepark::Stance::fallen; ++frame) {
            lay = player.board();
            player.touch.frames(1);
        }
        REQUIRE(player.state().stance == skatepark::Stance::riding);
        ++(away(player.board(), lay) < skatepark::look::jump ? near : far);
        const auto behind = player.board() - player.session->eye().place;
        CHECK(kinetra::dot(behind, player.state().board.forward()) > 1);
    }
    CHECK(near > 0);
    CHECK(far > 0);
}

TEST_CASE("A captured ride has its open sky worked out in the first frame") {
    const auto session = skatepark::create_session(small_park(), {});
    session->run_every_due_tick();
    const auto first = session->scene().fixed.front().mesh;
    kinetra_lab::testing::TouchSession touch{*session, {}};
    touch.frames(1);
    const auto worked_out = session->scene().fixed.front().mesh;
    CHECK(worked_out != first);
    touch.frames(5);
    CHECK(session->scene().fixed.front().mesh == worked_out);
}

TEST_CASE("Every kind of part can be drawn at each of its largest sizes") {
    for (const auto &part : skatepark::reference_park())
        for (const auto &limit : skatepark::size_limits(part.kind)) {
            auto large = part;
            large.sizes[limit.size] = limit.maximum;
            if (skatepark::size_problem(large))
                continue;
            CAPTURE(skatepark::name(part.kind));
            CAPTURE(skatepark::name(limit.size));
            CHECK_NOTHROW(skatepark::ParkModel{{large}});
        }
    const auto ground = skatepark::testing::ground(200, 200);
    REQUIRE_FALSE(skatepark::size_problem(ground));
    CHECK_NOTHROW(skatepark::ParkModel{{ground}});
}

TEST_CASE("Slabs of at most 3 m in two shades cover the ground once, in every turn") {
    for (int turn = 0; turn < skatepark::turns; ++turn) {
        CAPTURE(turn);
        auto part = skatepark::testing::ground(7, 10);
        part.place = {4, -3};
        part.turn = turn;
        const skatepark::ParkModel model({part});
        const Vec2 along = skatepark::heading(turn);
        float area = 0;
        std::vector<float> shades;
        for (const auto &piece : model.pieces()) {
            const auto &mesh = piece.mesh->mesh();
            const auto level = [&](std::size_t corner) {
                const auto &vertex = mesh.vertices[mesh.indices[corner]];
                return vertex.normal.z > 0.99f && std::abs(vertex.position.z) < 1e-3f;
            };
            float least = 1e9f, most = -1e9f, least_side = 1e9f, most_side = -1e9f, own = 0;
            for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
                if (!level(i) || !level(i + 1) || !level(i + 2))
                    continue;
                const auto at = [&](std::size_t corner) {
                    const auto &position = mesh.vertices[mesh.indices[corner]].position;
                    return Vec2{position.x, position.y} - part.place;
                };
                own += kinetra::cross(at(i + 1) - at(i), at(i + 2) - at(i)) / 2;
                for (std::size_t corner = i; corner < i + 3; ++corner) {
                    const float x = kinetra::dot(at(corner), along), y = kinetra::cross(along, at(corner));
                    least = std::min(least, x);
                    most = std::max(most, x);
                    least_side = std::min(least_side, y);
                    most_side = std::max(most_side, y);
                }
            }
            if (own == 0)
                continue;
            area += own;
            CHECK(most - least < 3.001f);
            CHECK(most_side - least_side < 3.001f);
            CHECK(least > -3.501f);
            CHECK(most < 3.501f);
            CHECK(least_side > -5.001f);
            CHECK(most_side < 5.001f);
            if (std::ranges::find(shades, piece.surface.color.r) == shades.end())
                shades.push_back(piece.surface.color.r);
        }
        CHECK(area == doctest::Approx(70).epsilon(0.001));
        CHECK(shades.size() == 2);
    }
}

TEST_CASE("On a phone the strip stays on the screen and off the stick, the buttons and each other") {
    for (const Vec2 viewport : {phone, phone_on_its_side, Vec2{320, 568}, Vec2{568, 320}})
        for (const bool rolled : {false, true}) {
            CAPTURE(viewport.x);
            CAPTURE(rolled);
            Player player(viewport);
            if (rolled)
                player.hold(Key::w, 1);
            player.touch.show_controls();
            const kinetra::ui::Rect screen{{0, 0}, viewport};
            const auto rect_of = [&](std::string_view card) {
                for (const auto &entry : player.session->explained().entries())
                    if (entry.card == card)
                        return entry.rect;
                FAIL("nothing on the screen has the card " << card);
                return kinetra::ui::Rect{};
            };
            std::vector<kinetra::ui::Rect> all;
            for (const auto *card :
                 {"skatepark.hud.strip", "skatepark.hud.stick", "skatepark.hud.pop", "skatepark.hud.trick",
                  "skatepark.hud.camera", "skatepark.hud.restart", "skatepark.hud.pause"})
                all.push_back(rect_of(card));
            CHECK(screen.contains(all.front().corner));
            CHECK(screen.contains(all.front().corner + all.front().size));
            for (std::size_t one = 0; one < all.size(); ++one)
                for (std::size_t other = one + 1; other < all.size(); ++other) {
                    CAPTURE(one);
                    CAPTURE(other);
                    CHECK_FALSE(kinetra_lab::testing::covers(all[one], all[other]));
                }
        }
}

TEST_CASE("While paused the camera button works, a pop is dropped and a restart is not lost") {
    Player player;
    const auto start = player.board();
    player.hold(Key::w, 1);
    REQUIRE(away(player.board(), start) > 1.5f);
    player.tap(Key::p);
    REQUIRE(player.session->paused());
    player.tap(Key::c);
    CHECK(player.session->view() == RideView::map);
    player.tap(Key::c);
    CHECK(player.session->view() == RideView::behind);
    player.tap(Key::space);
    player.tap(Key::p);
    player.ride(0.5);
    CHECK(player.state().pops == 0);
    CHECK(away(player.board(), start) > 1.5f);
    player.tap(Key::p);
    player.tap(Key::r);
    player.tap(Key::p);
    player.ride(0.1);
    CHECK(away(player.board(), start) < 0.1f);
}

TEST_CASE("A captured ride runs every tick that falls due in a long frame") {
    Player player;
    player.session->run_every_due_tick();
    const auto before = player.state().ticks;
    player.touch.step = 0.5;
    player.touch.frames(1);
    CHECK(player.state().ticks - before == skatepark::feel::ticks_per_second / 2);
}

TEST_CASE("The camera holds its direction below 1.7 m/s and turns to where the board goes above it") {
    const auto place = skatepark::park_scene({skatepark::testing::ground()});
    for (const float speed : {1.6f, 1.8f}) {
        CAPTURE(speed);
        skatepark::RideCamera camera;
        skatepark::Filmed filmed{.point = {5, 0, 0.6f}, .velocity = {3, 0, 0}, .ahead = {1, 0, 0}};
        camera.cut(place.scene, filmed);
        const float straight = camera.view().turn;
        filmed.velocity = {-speed, 0, 0};
        for (int frame = 0; frame < 240; ++frame) {
            filmed.point.x -= speed / 60;
            camera.advance(place.scene, filmed, 1.0 / 60, false, desktop);
        }
        const float turned = std::abs(kinetra::wrapped_angle(camera.view().turn - straight));
        if (speed < 1.7f) {
            CHECK(turned < 0.01f);
            CHECK(camera.view().place.x < filmed.point.x - 3);
        } else {
            CHECK(turned > 3);
            CHECK(camera.view().place.x > filmed.point.x + 3);
        }
    }
}

TEST_CASE("The shadow lies on the ground straight under a board in the air") {
    const auto place = skatepark::park_scene({skatepark::testing::ground()});
    const skatepark::SkateboardModel model;
    kinetra::RollingState state;
    state.position = {2, -1, 1.5f};
    const auto board = skatepark::BoardMotion(state).seen(1);
    std::vector<kinetra::LitPiece> pieces;
    model.show_shadow(place.scene, board, pieces);
    REQUIRE_FALSE(pieces.empty());
    Vec3 least{1e9f, 1e9f, 1e9f}, most = -least;
    for (const auto &piece : pieces)
        for (const auto &vertex : piece.mesh->mesh().vertices) {
            const Vec3 at = piece.pose.position + kinetra::rotated(vertex.position, piece.pose.rotation);
            least = {std::min(least.x, at.x), std::min(least.y, at.y), std::min(least.z, at.z)};
            most = {std::max(most.x, at.x), std::max(most.y, at.y), std::max(most.z, at.z)};
        }
    CHECK((least.x + most.x) / 2 == doctest::Approx(board.pose.position.x));
    CHECK((least.y + most.y) / 2 == doctest::Approx(board.pose.position.y));
    CHECK(least.z > 0);
    CHECK(most.z < 0.02f);
    CHECK(most.x - least.x > 2 * (most.y - least.y));
}

TEST_CASE("In a tight transition the whole shadow lies on the concrete, and past an edge it stops") {
    const skatepark::SkateboardModel model;
    const auto shadow = [&](const skatepark::ParkScene &place, Vec3 at) {
        kinetra::RollingState state;
        state.position = at;
        std::vector<kinetra::LitPiece> pieces;
        model.show_shadow(place.scene, skatepark::BoardMotion(state).seen(1), pieces);
        return pieces;
    };
    const auto ramp = skatepark::park_scene({skatepark::testing::ground(),
                                             {.kind = skatepark::PartKind::quarter,
                                              .sizes = {{skatepark::Size::radius, 1.35f},
                                                        {skatepark::Size::height, 1.35f},
                                                        {skatepark::Size::width, 6},
                                                        {skatepark::Size::deck, 1}}}});
    const auto on_ramp = shadow(ramp, {0, 0, 2});
    REQUIRE_FALSE(on_ramp.empty());
    for (const auto &piece : on_ramp)
        for (const auto &vertex : piece.mesh->mesh().vertices) {
            const Vec3 at = piece.pose.position + kinetra::rotated(vertex.position, piece.pose.rotation);
            const auto near = ramp.scene.nearest(at, 0.05f);
            REQUIRE(near);
            CHECK(near->surface.distance > 0);
            CHECK(near->surface.distance < 0.02f);
        }
    const auto box = skatepark::park_scene(
        {skatepark::testing::ground(),
         {.kind = skatepark::PartKind::platform,
          .sizes = {
              {skatepark::Size::length, 4}, {skatepark::Size::width, 4}, {skatepark::Size::height, 1}}}});
    for (const float x : {-2.05f, -2.15f, -2.25f, -2.35f}) {
        const auto beside = shadow(box, {x, 0, 0.63f});
        REQUIRE_FALSE(beside.empty());
        for (const auto &piece : beside)
            CHECK(kinetra::rotated({0, 0, 1}, piece.pose.rotation).z > 0.99f);
    }
    CHECK(shadow(box, {1.95f, 0, 2.2f}).size() < shadow(box, {0, 0, 2.2f}).size());
}

TEST_CASE("The map keeps a rider who leaves the park in view, on every screen and side") {
    for (const Vec2 viewport : {desktop, phone, phone_on_its_side})
        for (const int turn : {0, 2, 4, 6}) {
            CAPTURE(viewport.x);
            CAPTURE(turn);
            const Vec2 out = skatepark::heading(turn);
            Player player(viewport, skatepark::Park{skatepark::testing::ground(24, 24)},
                          {.place = out * 8, .turn = turn});
            player.tap(Key::c);
            const auto &camera = player.touch.camera;
            CHECK(away({camera.position.x, camera.position.y, 0}, {}) < 0.01f);
            player.touch.input.press(Key::w);
            const kinetra::ui::Rect screen{{0, 0}, viewport};
            bool seen = true;
            for (int frame = 0; frame < 900; ++frame) {
                player.touch.frames(1);
                const auto at = player.board();
                const Vec2 shown = camera.world_to_screen({at.x, at.y});
                seen = seen && screen.contains(shown) && shown.y > kinetra::SettingsOverlay::toolbar_height;
            }
            CHECK(seen);
            CHECK(away(player.board(), {}) > 30);
        }
}

TEST_CASE("The wheel zooms the map and does nothing to it from behind the board") {
    Player player(desktop, skatepark::reference_park(), skatepark::reference_start());
    const float whole = player.touch.camera.pixels_per_unit;
    player.touch.input.move_to({640, 400}).scroll(3);
    player.touch.frames();
    CHECK(player.touch.camera.pixels_per_unit == doctest::Approx(whole));
    player.tap(Key::c);
    CHECK(player.touch.camera.pixels_per_unit == doctest::Approx(whole));
    player.touch.input.scroll(3);
    player.touch.frames();
    CHECK(player.touch.camera.pixels_per_unit > whole * 1.05f);
    player.touch.input.scroll(-50);
    player.touch.frames();
    CHECK(player.touch.camera.pixels_per_unit == doctest::Approx(whole));
}

TEST_CASE("On a phone the strip with the longest trick stays on the screen, off the stick and the buttons") {
    namespace ui = kinetra::ui;
    const ui::Theme theme = ui::default_theme();
    const auto longest = skatepark::name({skatepark::Trick::grind, true}) + " + " +
                         skatepark::name({skatepark::Trick::heelflip, true});
    for (const Vec2 viewport : {phone, phone_on_its_side, Vec2{320, 568}, Vec2{568, 320}}) {
        CAPTURE(viewport.x);
        auto controls = skatepark::ride_touch_controls();
        kinetra::SyntheticInput fingers;
        fingers.touch_tap(90, {viewport.x / 2, viewport.y / 3});
        auto actions = controls.read(fingers.next_frame(), skatepark::bindings(), {}, viewport);
        const auto input = fingers.next_frame();
        controls.read(input, skatepark::bindings(), actions, viewport);
        REQUIRE(controls.shown());
        const auto strip = [&](const std::string &trick) {
            ui::FrameState state;
            ui::Frame frame(input, theme, 1, state);
            skatepark::ScreenWords words;
            skatepark::strip_frame(frame, viewport, controls,
                                   skatepark::status_rows(theme, {.speed = 5,
                                                                  .doing = "In the air",
                                                                  .trick = trick,
                                                                  .started = true,
                                                                  .device = kinetra::Device::touch}),
                                   words);
            return frame.explained().entries().front().rect;
        };
        const auto full = strip(longest), without = strip("");
        CHECK(full.size.x * full.size.y > without.size.x * without.size.y);
        const ui::Rect screen{{0, 0}, viewport};
        CHECK(screen.contains(full.corner));
        CHECK(screen.contains(full.corner + full.size));
        for (const auto &area : controls.areas(theme))
            CHECK_FALSE(kinetra_lab::testing::covers(full, area));
        for (const auto action : skatepark::screen_actions)
            CHECK_FALSE(kinetra_lab::testing::covers(full, skatepark::button_rect(action, viewport)));
    }
}

TEST_CASE("A second trick that landed together has a place of its own, so the strip can wrap before it") {
    const auto theme = kinetra::ui::default_theme();
    const auto row = [&](const std::string &trick) {
        return skatepark::status_rows(theme, {.trick = trick, .trick_is_new = true, .started = true}).front();
    };
    const auto none = row(""), one = row("Kickflip"), two = row("Fakie 50-50 grind + fakie heelflip");
    REQUIRE(one.size() == none.size() + 1);
    CHECK(one.back().name == "Trick");
    CHECK(one.back().value == "Kickflip");
    REQUIRE(two.size() == none.size() + 2);
    CHECK(two[two.size() - 2].value == "Fakie 50-50 grind");
    CHECK(two[two.size() - 2].dot.has_value());
    CHECK(two.back().value == "+ fakie heelflip");
}

namespace {

void press_along(Player &player, std::string_view card, float from_right) {
    player.tap(Key::control);
    for (const auto &entry : player.session->explained().entries())
        if (entry.card == card) {
            const auto &[corner, size] = entry.rect;
            player.click({corner.x + size.x - from_right, corner.y + size.y / 2});
            break;
        }
    player.tap(Key::control);
}

bool same_sun(Vec3 one, Vec3 other) {
    return away(one, other) < 0.001f;
}

}

TEST_CASE("Each hour in the settings brings its own light and windows, and leaves park and ride alone") {
    using skatepark::look::Hour;
    Player player;
    const auto shapes = [&] {
        std::vector<const kinetra::LitMesh *> all;
        for (const auto &piece : player.session->scene().fixed)
            all.push_back(piece.mesh.get());
        return all;
    };
    const auto before_the_open_sky = shapes();
    player.hold(Key::w, 1);
    for (int frame = 0; frame < 20000 && shapes() == before_the_open_sky; ++frame)
        player.touch.frames(1);
    const auto still = shapes();
    std::set<Hour> seen;
    for (float from_right = 8; from_right < 200; from_right += 12) {
        CAPTURE(from_right);
        player.tap(Key::p);
        const auto place = player.board();
        press_along(player, "skatepark.settings.hour", from_right);
        CHECK(player.board() == place);
        player.tap(Key::p);
        const auto &scene = player.session->scene();
        for (const auto hour : {Hour::morning, Hour::noon, Hour::afternoon, Hour::evening})
            if (same_sun(scene.light.toward_sun, skatepark::daylight(hour).toward_sun)) {
                seen.insert(hour);
                CHECK(scene.light.horizon.r == skatepark::look::sky(hour).horizon.r);
                CHECK(scene.fixed.back().surface.color.r == skatepark::look::sky(hour).windows.r);
            }
        CHECK(shapes() == still);
    }
    CHECK(seen.size() == 4);
}

TEST_CASE("The chosen hour stays through a restart, the map and a finger on the screen") {
    Player player;
    press_along(player, "skatepark.settings.hour", 26);
    const auto &scene = player.session->scene();
    const auto evening = skatepark::daylight(skatepark::look::Hour::evening).toward_sun;
    REQUIRE(same_sun(scene.light.toward_sun, evening));
    player.tap(Key::r);
    CHECK(same_sun(scene.light.toward_sun, evening));
    player.tap(Key::c);
    player.tap(Key::c);
    CHECK(same_sun(scene.light.toward_sun, evening));
    player.finger({640, 300});
    CHECK(same_sun(scene.light.toward_sun, evening));
    CHECK(scene.fine_grain);
    CHECK(scene.shadows.fixed_pixels == skatepark::look::fixed_shadow_pixels);
}

TEST_CASE("Hour, shadows and fine grain do not change the ride") {
    const auto ride = [](bool other_look) {
        Player player;
        if (other_look) {
            press_along(player, "skatepark.settings.hour", 26);
            press_along(player, "skatepark.settings.shadows", 26);
            press_along(player, "skatepark.settings.fine_grain", 80);
            REQUIRE(player.session->scene().shadows.fixed_pixels == 0);
            REQUIRE_FALSE(player.session->scene().fine_grain);
        }
        player.tap(Key::r);
        player.hold(Key::w, 1);
        player.hold(Key::a, 0.5);
        player.hold(Key::space, 0.3);
        player.ride(1);
        return player.board();
    };
    CHECK(ride(false) == ride(true));
}

namespace {

void shade(Player &player) {
    player.touch.step = 0;
    for (int frame = 0; frame < 5000 && !player.session->model().shaded(); ++frame)
        player.touch.frames(1);
    REQUIRE(player.session->model().shaded());
}

void run_at(Player &player, double step, double seconds) {
    player.touch.step = step;
    player.touch.frames(static_cast<int>(seconds / step));
}

float scale_of(const Player &player) {
    return player.session->scene().resolution.scale;
}

std::string told_of_detail(const Player &player) {
    for (const auto &row : player.session->strip())
        for (const auto &item : row)
            if (item.value.find("DETAIL") != std::string::npos)
                return item.value;
    return {};
}

}

TEST_CASE("Frames that stay slow lower the picture's detail, and the strip tells it for a while") {
    Player player;
    CHECK(scale_of(player) == 1);
    shade(player);
    player.touch.step = 0.272;
    int frames = 0;
    for (; frames < 60 && scale_of(player) == 1; ++frames) {
        CHECK(told_of_detail(player).empty());
        player.touch.frames(1);
    }
    CHECK(frames == 30);
    CHECK(scale_of(player) == 0.5f);
    CHECK(player.session->scene().resolution.samples == 4);
    CHECK(told_of_detail(player) == "Slow picture: DETAIL is now LOW");
    CHECK(player.unexplained() == 0);
    run_at(player, 0.116, 5);
    CHECK_FALSE(told_of_detail(player).empty());
    run_at(player, 0.116, 2);
    CHECK(told_of_detail(player).empty());
    run_at(player, 0.116, 60);
    CHECK(scale_of(player) == 0.5f);
}

TEST_CASE("A picture that gets no faster from less detail gets it back, and the strip tells that too") {
    Player player;
    shade(player);
    run_at(player, 0.040, 6);
    REQUIRE(scale_of(player) == 0.75f);
    CHECK(told_of_detail(player) == "Slow picture: DETAIL is now MID");
    run_at(player, 0.040, 9);
    CHECK(scale_of(player) == 1);
    CHECK(told_of_detail(player) == "Less was no faster: DETAIL is FULL again");
    run_at(player, 0.040, 30);
    CHECK(scale_of(player) == 1);
    CHECK(told_of_detail(player).empty());
}

TEST_CASE("A test at sixty frames a second and a capture keep the full picture") {
    Player steady;
    shade(steady);
    run_at(steady, 1.0 / 60, 30);
    CHECK(scale_of(steady) == 1);
    Player captured;
    captured.session->run_every_due_tick();
    shade(captured);
    run_at(captured, 0.272, 30);
    CHECK(scale_of(captured) == 1);
    CHECK(told_of_detail(captured).empty());
}

TEST_CASE("Slow frames count only while the park is drawn and in play") {
    Player map;
    shade(map);
    map.tap(Key::c);
    REQUIRE(map.session->view() == RideView::map);
    run_at(map, 0.272, 30);
    CHECK(scale_of(map) == 1);
    Player panel;
    shade(panel);
    panel.tap(Key::control);
    run_at(panel, 0.272, 30);
    CHECK(scale_of(panel) == 1);
    Player explaining;
    shade(explaining);
    explaining.touch.tap_help();
    REQUIRE(explaining.session->explaining());
    run_at(explaining, 0.272, 30);
    CHECK(scale_of(explaining) == 1);
    Player parks;
    shade(parks);
    parks.tap(Key::b);
    parks.tap(Key::p);
    REQUIRE(parks.session->parks().visible());
    run_at(parks, 0.272, 30);
    CHECK(scale_of(parks) == 1);
}

TEST_CASE("A slow device gets less detail within ten seconds, while the park is still shading") {
    Player player(desktop, skatepark::reference_park(), skatepark::reference_start());
    run_at(player, 0.272, 10);
    REQUIRE_FALSE(player.session->model().shaded());
    CHECK(scale_of(player) == 0.5f);
    CHECK(told_of_detail(player) == "Slow picture: DETAIL is now LOW");
}

TEST_CASE(
    "Below the limit for shading a full share of it steps nothing, and the usual limit counts after it") {
    const double shading = std::chrono::duration<double>(skatepark::look::shading_each_frame).count();
    Player below(desktop, skatepark::reference_park(), skatepark::reference_start());
    run_at(below, 0.045 + shading, 5.5);
    REQUIRE_FALSE(below.session->model().shaded());
    CHECK(scale_of(below) == 1);
    Player player;
    player.touch.step = 0.040;
    while (!player.session->model().shaded()) {
        player.touch.frames(1);
        REQUIRE(scale_of(player) == 1);
    }
    run_at(player, 0.040, 5);
    CHECK(scale_of(player) == 0.75f);
}

TEST_CASE("Slow frames count while building, and the ride tells it afterwards") {
    Player player;
    shade(player);
    player.tap(Key::b);
    REQUIRE(player.session->build().open());
    run_at(player, 0.272, 10);
    CHECK(scale_of(player) == 0.5f);
    player.touch.step = 1.0 / 60;
    player.ride(10);
    player.tap(Key::b);
    REQUIRE_FALSE(player.session->build().open());
    player.ride(1);
    CHECK(told_of_detail(player) == "Slow picture: DETAIL is now LOW");
}

TEST_CASE(
    "On a phone the strip that tells of the detail stays on the screen, off the stick and the buttons") {
    namespace ui = kinetra::ui;
    const ui::Theme theme = ui::default_theme();
    const auto longest = skatepark::name({skatepark::Trick::grind, true}) + " + " +
                         skatepark::name({skatepark::Trick::heelflip, true});
    skatepark::PictureDetail detail;
    while (detail.notice() != skatepark::DetailNotice::put_back)
        detail.frame(0.100, {.counts = true});
    const auto notice = skatepark::detail_notice(detail);
    REQUIRE_FALSE(notice.empty());
    for (const Vec2 viewport : {phone, phone_on_its_side, Vec2{360, 640}, Vec2{320, 568}, Vec2{568, 320}})
        for (const bool started : {false, true}) {
            CAPTURE(viewport.x);
            CAPTURE(started);
            auto controls = skatepark::ride_touch_controls();
            kinetra::SyntheticInput fingers;
            fingers.touch_tap(90, {viewport.x / 2, viewport.y / 3});
            auto actions = controls.read(fingers.next_frame(), skatepark::bindings(), {}, viewport);
            const auto input = fingers.next_frame();
            controls.read(input, skatepark::bindings(), actions, viewport);
            REQUIRE(controls.shown());
            ui::FrameState state;
            ui::Frame frame(input, theme, 1, state);
            skatepark::ScreenWords words;
            skatepark::strip_frame(frame, viewport, controls,
                                   skatepark::status_rows(theme, {.speed = 5,
                                                                  .doing = "In the air",
                                                                  .trick = longest,
                                                                  .started = started,
                                                                  .notice = notice,
                                                                  .device = kinetra::Device::touch}),
                                   words);
            const auto strip = frame.explained().entries().front().rect;
            const ui::Rect screen{{0, 0}, viewport};
            CHECK(screen.contains(strip.corner));
            CHECK(screen.contains(strip.corner + strip.size));
            for (const auto &area : controls.areas(theme))
                CHECK_FALSE(kinetra_lab::testing::covers(strip, area));
            for (const auto action : skatepark::screen_actions)
                CHECK_FALSE(kinetra_lab::testing::covers(strip, skatepark::button_rect(action, viewport)));
        }
}

TEST_CASE("Every row of the settings stays on the screen of a small phone, and DETAIL can be pressed there") {
    for (const Vec2 viewport : {phone, phone_on_its_side, Vec2{320, 568}, Vec2{568, 320}}) {
        CAPTURE(viewport.x);
        Player player(viewport);
        player.tap(Key::control);
        const kinetra::ui::Rect screen{{0, 0}, viewport};
        int rows = 0;
        Vec2 low{};
        for (const auto &entry : player.session->explained().entries()) {
            if (!entry.card.starts_with("skatepark.settings."))
                continue;
            CAPTURE(entry.card);
            CHECK(screen.contains(entry.rect.corner));
            CHECK(screen.contains(entry.rect.corner + entry.rect.size));
            ++rows;
            if (entry.card == "skatepark.settings.detail")
                low = {entry.rect.right() - entry.rect.size.x / 8, entry.rect.center().y};
        }
        CHECK(rows >= 4);
        player.finger(low);
        player.tap(Key::control);
        CHECK(scale_of(player) == 0.5f);
    }
}

TEST_CASE(
    "On every screen from 320 pixels the ride's buttons keep off GIF and each other and hold their words") {
    const auto theme = kinetra::ui::default_theme();
    for (float width = 320; width <= 1280; ++width) {
        CAPTURE(width);
        const Vec2 viewport{width, 568};
        const kinetra::ui::Rect screen{{0, 0}, viewport};
        std::vector<kinetra::ui::Rect> placed{gif_button};
        for (const auto &[action, word] : {std::pair{RideAction::build, "BUILD"},
                                           {RideAction::watch, "WATCH"},
                                           {RideAction::camera, "CAMERA"},
                                           {RideAction::restart, "RESTART"},
                                           {RideAction::pause, "PAUSE"}}) {
            CAPTURE(word);
            const auto button = skatepark::button_rect(action, viewport);
            CHECK(screen.contains(button.corner));
            CHECK(screen.contains(button.corner + button.size));
            CHECK(button.size.x >= kinetra::ui::text_width(theme, kinetra::ui::TextRole::body, word) + 2);
            for (const auto &other : placed)
                CHECK_FALSE(kinetra_lab::testing::covers(button, other));
            placed.push_back(button);
        }
        if (width >= 372)
            CHECK(placed.back().top() == placed[1].top());
    }
}

TEST_CASE("A detail chosen by hand stays on slow frames, and the strip says nothing of it") {
    std::set<float> chosen;
    for (const float from_right : {30.f, 96.f, 164.f}) {
        Player player;
        shade(player);
        press_along(player, "skatepark.settings.detail", from_right);
        player.touch.frames(2);
        const float scale = scale_of(player);
        CHECK(told_of_detail(player).empty());
        run_at(player, 0.272, 40);
        CHECK(scale_of(player) == scale);
        CHECK(told_of_detail(player).empty());
        chosen.insert(scale);
    }
    CHECK(chosen == std::set<float>{0.5f, 0.75f, 1.f});
}

TEST_CASE("The ride with a detail that steps down is the ride with the full picture, frame by frame") {
    const auto ride = [](std::string_view pressed) {
        Player player;
        shade(player);
        player.touch.step = 1.0 / 60;
        press_along(player, pressed, 164);
        player.tap(Key::r);
        std::vector<Vec3> path;
        std::set<float> scales;
        const auto ridden = [&](Key key, int frames) {
            player.touch.input.press(key);
            for (int frame = 0; frame < frames; ++frame) {
                player.touch.frames(1);
                path.push_back(player.board());
                scales.insert(scale_of(player));
            }
            player.touch.input.release(key);
        };
        player.touch.step = 0.040;
        for (int turn = 0; turn < 6; ++turn) {
            ridden(Key::w, 25);
            ridden(Key::a, 15);
            ridden(Key::space, 10);
        }
        return std::pair{path, scales};
    };
    const auto [full, kept] = ride("skatepark.settings.detail");
    const auto [stepped, lowered] = ride("skatepark.settings.frame_times");
    CHECK(kept == std::set<float>{1});
    CHECK(lowered == std::set<float>{0.5f, 0.75f, 1});
    CHECK(full == stepped);
}

namespace {

bool apart_on(Vec2 viewport, const std::vector<kinetra::ui::Rect> &rects) {
    const kinetra::ui::Rect screen{{0, 0}, viewport};
    for (auto one = rects.begin(); one != rects.end(); ++one)
        if (!screen.contains(one->corner) || !screen.contains(one->corner + one->size) ||
            std::any_of(one + 1, rects.end(),
                        [&](const auto &other) { return kinetra_lab::testing::covers(*one, other); }))
            return false;
    return true;
}

}

TEST_CASE("On every phone the buttons, the sticks and the strip of the ride keep off FRAME TIMES") {
    namespace ui = kinetra::ui;
    const auto theme = ui::default_theme();
    constexpr auto settings =
        kinetra::SettingsOverlay::toolbar_cell(0, kinetra::SettingsOverlay::help_button_right);
    std::vector<Vec2> screens{{568, 320}, {640, 360}, phone, phone_on_its_side, {768, 1024}, desktop};
    for (float width = 320; width <= 480; ++width)
        screens.push_back({width, 568});
    for (const Vec2 viewport : screens) {
        CAPTURE(viewport.x);
        CAPTURE(viewport.y);
        auto controls = skatepark::ride_touch_controls();
        kinetra::SyntheticInput fingers;
        fingers.touch_tap(90, {viewport.x / 2, viewport.y / 3});
        const auto actions = controls.read(fingers.next_frame(), skatepark::bindings(), {}, viewport);
        const auto input = fingers.next_frame();
        controls.read(input, skatepark::bindings(), actions, viewport);
        REQUIRE(controls.shown());
        ui::FrameState state;
        ui::Frame frame(input, theme, 1, state);
        skatepark::ScreenWords words;
        skatepark::strip_frame(frame, viewport, controls,
                               skatepark::status_rows(theme, {.device = kinetra::Device::touch}), words);
        auto ride = controls.areas(theme);
        ride.insert(ride.end(),
                    {settings, gif_button, frame.explained().entries().front().rect,
                     kinetra::FrameTimeGraph::bounds(skatepark::ride_frame_times_origin(viewport))});
        for (const auto action : skatepark::screen_actions)
            ride.push_back(skatepark::button_rect(action, viewport));
        CHECK(apart_on(viewport, ride));
        std::vector watch{settings, gif_button,
                          kinetra::FrameTimeGraph::bounds(skatepark::watch_frame_times_origin(viewport))};
        for (const auto action : skatepark::watch_buttons)
            watch.push_back(skatepark::watch_button_rect(action, viewport));
        CHECK(apart_on(viewport, watch));
    }
}

TEST_CASE("Turning FRAME TIMES on moves nothing in RIDE, WATCH and BUILD, and all keeps off the graph") {
    using kinetra::ui::Rect;
    constexpr std::array screens{Vec2{320, 568}, Vec2{360, 640}, Vec2{371, 568},    Vec2{372, 568},
                                 Vec2{480, 854}, Vec2{568, 320}, phone_on_its_side, desktop};
    Player player(desktop, {skatepark::testing::ground(8, 8)}, {.place = {-2, 0}}, with_gif_button());
    player.tap(Key::p);
    const auto placed = [&](Key mode) {
        if (mode != Key::p)
            player.tap(mode);
        if (mode == Key::v)
            player.tap(Key::p);
        player.finger({640, 300});
        REQUIRE((player.session->watch() != nullptr) == (mode == Key::v));
        REQUIRE(player.session->build().open() == (mode == Key::b));
        std::vector<std::vector<Rect>> all;
        for (const Vec2 screen : screens) {
            player.touch.camera.viewport = screen;
            player.touch.frames(1);
            all.emplace_back();
            for (const auto &entry : player.session->explained().entries())
                if (entry.card != "skatepark.watch.mark")
                    all.back().push_back(entry.rect);
        }
        if (mode != Key::p)
            player.tap(mode);
        return all;
    };
    constexpr std::array modes{Key::p, Key::v, Key::b};
    std::array<std::vector<std::vector<Rect>>, modes.size()> off, on;
    std::ranges::transform(modes, off.begin(), placed);
    press_along(player, "skatepark.settings.frame_times", 26);
    std::ranges::transform(modes, on.begin(), placed);
    for (std::size_t mode = 0; mode < modes.size(); ++mode)
        for (std::size_t each = 0; each < screens.size(); ++each) {
            const Vec2 viewport = screens[each];
            CAPTURE(mode);
            CAPTURE(viewport.x);
            auto rects = on[mode][each];
            CHECK(rects.size() >= 7);
            CHECK(std::ranges::equal(off[mode][each], rects, [](const Rect &one, const Rect &other) {
                return one.corner == other.corner && one.size == other.size;
            }));
            const Vec2 origin = modes[mode] == Key::p   ? skatepark::ride_frame_times_origin(viewport)
                                : modes[mode] == Key::v ? skatepark::watch_frame_times_origin(viewport)
                                                        : skatepark::frame_times_origin({}, viewport);
            rects.push_back(kinetra::FrameTimeGraph::bounds(origin));
            CHECK(apart_on(viewport, rects));
        }
}

TEST_CASE("FRAME TIMES makes room for a second row of buttons only, and else stays right under the bar") {
    for (float width = 320; width <= 1280; ++width) {
        CAPTURE(width);
        const Vec2 viewport{width, 568};
        const Vec2 under_the_bar =
            kinetra::FrameTimeGraph::origin(viewport) + Vec2{0, kinetra::SettingsOverlay::toolbar_height};
        const bool two_rows = skatepark::button_rect(RideAction::build, viewport).top() >
                              skatepark::button_rect(RideAction::pause, viewport).top();
        CHECK((skatepark::ride_frame_times_origin(viewport) == under_the_bar) != two_rows);
        CHECK(skatepark::watch_frame_times_origin(viewport) == under_the_bar);
        CHECK(skatepark::frame_times_origin({}, viewport) == under_the_bar);
    }
}

TEST_CASE(
    "On a screen narrower than a phone FRAME TIMES is right under the lowest button of RIDE and WATCH") {
    constexpr float gap = kinetra::SettingsOverlay::toolbar_inset;
    bool watch_has_two_rows = false;
    for (float width = 240; width < 320; ++width) {
        CAPTURE(width);
        const Vec2 viewport{width, 568};
        float ride = 0, watch = 0;
        for (const auto action : skatepark::screen_actions)
            ride = std::max(ride, skatepark::button_rect(action, viewport).bottom());
        for (const auto action : skatepark::watch_buttons)
            watch = std::max(watch, skatepark::watch_button_rect(action, viewport).bottom());
        const Vec2 under_nothing = kinetra::FrameTimeGraph::origin(viewport);
        CHECK(skatepark::ride_frame_times_origin(viewport) == under_nothing + Vec2{0, ride + gap});
        CHECK(skatepark::watch_frame_times_origin(viewport) == under_nothing + Vec2{0, watch + gap});
        watch_has_two_rows = watch_has_two_rows || watch > kinetra::SettingsOverlay::toolbar_height;
    }
    CHECK(watch_has_two_rows);
}
