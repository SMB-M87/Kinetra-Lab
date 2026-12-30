#include "evo/application.h"
#include "evo/configuration.h"
#include "evo/director.h"
#include "evo/graduates.h"
#include "evo/newcomer.h"
#include "evo/open_world.h"
#include "evo/presentation/documentary_view.h"
#include "evo/presentation/lab_view.h"
#include "evo/presentation/presentation.h"
#include "evo/presentation/rule_panel.h"
#include "evo/presentation/session.h"
#include "evo/presentation/theme.h"
#include "evo/scene_run.h"

#include "hand_session.h"
#include "kinetra_lab/guide.h"
#include "kinetra_lab/testing/explain_session.h"
#include "test_worlds.h"

#include <kinetra/simulation/random.h>
#include <kinetra/view/scene_camera.h>
#include <kinetra/view/synthetic_input.h>
#include <kinetra/view/ui/explain.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {
namespace ui = kinetra::ui;
using evo::StoryKind;
using kinetra::Key;
using kinetra::Vec2;
using kinetra_lab::testing::overlap;
using Lines = std::vector<std::string>;

constexpr double frame_seconds = 1.0 / 60;
constexpr std::string_view caption_card = "evo.cinema.caption", button_card = "evo.hud.cinema";
constexpr Vec2 phone{390, 844}, desktop{1280, 800};

evo::Scene scene_of(StoryKind kind, std::string subject = {}, std::string other = {}) {
    evo::Scene scene;
    scene.story.kind = kind;
    scene.story.subject = 7;
    scene.story.other = 8;
    scene.subject_name = std::move(subject);
    scene.other_name = std::move(other);
    return scene;
}

evo::Scene first(evo::Scene scene) {
    scene.story.first = true;
    return scene;
}

evo::Scene without_subject(evo::Scene scene) {
    scene.story.subject.reset();
    return scene;
}

evo::Scene guessed(evo::Scene scene) {
    scene.story.guessed = true;
    return scene;
}

evo::Scene parent_of(evo::Scene scene, std::uint32_t children) {
    scene.story.children = children;
    return scene;
}

evo::Scene beside(evo::Scene scene, std::string second) {
    scene.second_name = std::move(second);
    return scene;
}

evo::Scene hunter(evo::Scene scene) {
    scene.story.role = evo::Role::hunter;
    return scene;
}

evo::Scene about(evo::Scene scene, evo::Craft craft) {
    scene.story.craft = craft;
    return scene;
}

evo::Scene about(evo::Scene scene, evo::Region region) {
    scene.story.region = region;
    return scene;
}

std::string joined(const Lines &lines) {
    std::string text;
    for (const auto &line : lines)
        text += (text.empty() ? "" : " ") + line;
    return text;
}

evo::World open_world(const std::vector<std::string> &names = {}, const evo::WorldSettings &rules = {}) {
    auto world = evo::stored_open_world(rules);
    const auto founder = evo::graduate_founders(evo::stored_schools()).front();
    for (const auto &name : names)
        world.admit_line(founder, name);
    return world;
}

evo::World quiet_world() {
    return {evo::testing::calm(2, 2), 3, std::vector<evo::Founder>{{evo::testing::steady(0, 0), 0}}};
}

enum class Ticks { every_due, until_an_end_card };

struct Play {
    explicit Play(evo::World world, Vec2 viewport = desktop, Ticks ticks = Ticks::every_due)
        : Play(evo::create_session(std::move(world), nullptr, evo::stored_open_world_hunter()), viewport,
               ticks) {}
    Play(std::unique_ptr<evo::Session> made, Vec2 viewport, Ticks ticks = Ticks::every_due)
        : session(std::move(made)) {
        if (ticks == Ticks::every_due)
            session->run_every_due_tick();
        camera.viewport = viewport;
        frames(1);
    }
    void frames(int count, double seconds = frame_seconds) {
        for (int done = 0; done < count; ++done)
            session->advance(seconds, input.next_frame(), camera);
    }
    void to_caption() {
        for (int frame = 0; frame < 400 && !rect(caption_card); ++frame)
            frames(1, 0.05);
        REQUIRE(rect(caption_card));
    }
    void film() {
        application().set_documentary(true);
        to_caption();
    }
    void touch() { evo::testing::wake_touch(*session, input, camera, camera.viewport / 2 + Vec2{0, 40}); }
    void frame(float density) {
        auto dense = input.next_frame();
        dense.density = density;
        session->advance(frame_seconds, dense, camera);
    }
    void press(Vec2 at, bool finger = false) {
        if (finger)
            input.touch_tap(2, at);
        else
            input.move_to(at).click();
        frames(1);
    }
    evo::Application &application() { return session->application(); }
    std::optional<ui::Rect> rect(std::string_view card) const {
        for (const auto &entry : session->explained().entries())
            if (entry.card == card)
                return entry.rect;
        return std::nullopt;
    }
    ui::Rect button(std::string_view card) const {
        const auto found = rect(card);
        REQUIRE_MESSAGE(found, "no " << card);
        return *found;
    }
    void expect_free_caption() const {
        const auto box = rect(caption_card);
        if (!box)
            return;
        CHECK(box->left() >= 0);
        CHECK(box->top() >= 0);
        CHECK(box->right() <= camera.viewport.x);
        CHECK(box->bottom() <= camera.viewport.y);
        std::string covered;
        for (const auto &entry : session->explained().entries())
            if (!entry.world && entry.card != caption_card && overlap(*box, entry.rect))
                covered += entry.card + " ";
        CHECK(covered == "");
    }
    bool explained() const { return ui::unexplained(session->explained(), session->cards()).empty(); }

    std::unique_ptr<evo::Session> session;
    kinetra::Camera2D camera;
    kinetra::SyntheticInput input;
};

std::unique_ptr<evo::Session> one_line(const evo::WorldSettings &settings) {
    return evo::create_session(3, evo::graduate_founders(evo::stored_schools()), settings, nullptr);
}

void expect_free_run(Play &play, bool lab) {
    const auto viewport = play.camera.viewport;
    auto &application = play.application();
    application.set_view(lab ? evo::View::lab : evo::View::play);
    if (viewport == phone) {
        application.rules_open = false;
        play.frames(1);
        play.touch();
        REQUIRE(play.session->device() == kinetra::Device::touch);
    }
    application.set_documentary(true);
    std::size_t scenes = 0, shown = 0, moves = 0;
    std::optional<evo::Story> story;
    std::optional<ui::Rect> before;
    Lines words;
    for (int frame = 0; frame < 320; ++frame) {
        play.frames(1, 0.1);
        const auto *scene = application.scene();
        if (!scene || play.session->end_screen())
            continue;
        if (story != scene->story) {
            ++scenes;
            story = scene->story;
            words = evo::caption_lines(*scene);
            before.reset();
        }
        CHECK(evo::caption_lines(*scene) == words);
        const bool arrived = scene->cuts || scene->seconds >= evo::Application::glide_seconds;
        const auto box = play.rect(caption_card);
        CHECK(box.has_value() == (arrived && scene->worth_reading()));
        if (box) {
            ++shown;
            moves += before && box->corner != before->corner ? 1u : 0u;
            CHECK(box->bottom() <= (viewport == phone ? 630 : viewport.y));
        }
        before = box;
        play.expect_free_caption();
    }
    CHECK(scenes >= 2);
    CHECK(shown > 180);
    CHECK(moves <= shown / 50);
    CHECK(application.documentary());
    CHECK(play.explained());
}

template <class Prepare, class Done>
void expect_given_back(std::string_view card, Vec2 viewport, bool lab, Prepare prepare, Done done,
                       Vec2 where = {0.5f, 0.5f}) {
    for (const bool finger : {false, true}) {
        CAPTURE(card);
        CAPTURE(finger);
        Play play(open_world({"YARA"}), viewport);
        auto &application = play.application();
        application.set_view(lab ? evo::View::lab : evo::View::play);
        if (lab)
            application.rules_open = false;
        play.frames(1);
        if (finger)
            play.touch();
        application.clear_selection();
        prepare(application);
        play.frames(1);
        play.film();
        const auto button = play.button(card);
        const Vec2 at = button.corner + Vec2{button.size.x * where.x, button.size.y * where.y};
        CHECK_FALSE(done(play));
        play.press(at, finger);
        CHECK_FALSE(application.documentary());
        CHECK(done(play));
        play.frames(1);
        CHECK_FALSE(play.rect(caption_card));
    }
}
struct Pressed {
    Pressed(Play &one, std::string_view by, Vec2 where) : play(one), gesture(by), at(where) {
        if (gesture == "mouse")
            play.input.move_to(at).press_button(kinetra::MouseButton::left);
        else
            play.input.touch_down(6, at);
        play.application().executed = [this](std::string_view line) { told.emplace_back(line); };
        play.frames(1, 0.05);
    }
    void finish() {
        const auto &under = play.application().world().creatures().front();
        id = under.id;
        if (gesture == "hold") {
            for (int frame = 0; frame < 12 && told.empty(); ++frame)
                play.frames(1, 0.05);
            play.input.touch_up(6);
        } else {
            play.camera.position +=
                play.application().drawn(under).position - play.camera.screen_to_world(at);
            if (gesture == "mouse")
                play.input.release_button(kinetra::MouseButton::left);
            else
                play.input.touch_up(6);
        }
        play.frames(2, 0.01);
        play.application().executed = {};
    }

    Play &play;
    std::string_view gesture;
    Vec2 at;
    std::uint32_t id{};
    std::vector<std::string> told;
};

constexpr auto as_it_is = [](evo::Application &) {};
constexpr auto with_sheet = [](evo::Application &application) { application.statistics = true; };
constexpr auto with_creature = [](evo::Application &application) {
    application.follow(application.world().creatures().front().id);
};
using Shown = const evo::Application &;
template <class Told> auto shown(Told told) {
    return [told](Play &play) { return told(std::as_const(play.application())); };
}
}

TEST_CASE("a session asked for every due tick runs a thousand in its first frame, and none once more in the "
          "next (#1902)") {
    const auto session = evo::create_session(quiet_world(), nullptr, evo::stored_open_world_hunter());
    session->run_every_due_tick();
    auto &application = session->application();
    application.ups = 60'000;
    kinetra::Camera2D camera;
    camera.viewport = desktop;
    session->advance(frame_seconds, {}, camera);
    CHECK(application.world().ticks() == 1000);
    session->advance(0, {}, camera);
    CHECK(application.world().ticks() == 1000);
    session->advance(frame_seconds, {}, camera);
    CHECK(application.world().ticks() == 2000);
}

TEST_CASE("a session that is not asked for every due tick leaves out what a frame has no time for (#1902)") {
    const auto session = evo::create_session(quiet_world(), nullptr, evo::stored_open_world_hunter());
    auto &application = session->application();
    application.ups = 60'000;
    kinetra::Camera2D camera;
    camera.viewport = desktop;
    session->advance(frame_seconds, {}, camera);
    const auto first = application.world().ticks();
    CHECK(first > 0);
    CHECK(first < 1000);
    session->advance(0, {}, camera);
    CHECK(application.world().ticks() == first);
}

TEST_CASE("the caption tells every kind of story in plain words, with and without names (#647)") {
    using enum StoryKind;
    const std::vector<std::pair<evo::Scene, Lines>> told{
        {scene_of(camp_founded, "DARA"), {"Dara founds a camp."}},
        {first(scene_of(camp_founded)), {"A grazer founds a camp,", "the first here."}},
        {without_subject(scene_of(camp_founded)), {"A tribe founds a camp."}},
        {about(scene_of(craft_found, "DARA"), evo::Craft::farming), {"Dara discovers farming."}},
        {about(scene_of(craft_found), evo::Craft::fire), {"A grazer discovers fire."}},
        {about(scene_of(craft_found), evo::Craft::building), {"A grazer discovers building."}},
        {about(scene_of(craft_found), evo::Craft::smelting), {"A grazer discovers smelting."}},
        {about(scene_of(craft_found), evo::Craft::mining), {"A grazer discovers mining."}},
        {first(about(scene_of(craft_found), evo::Craft::wheel)),
         {"A grazer discovers the wheel,", "the first here."}},
        {without_subject(about(scene_of(craft_found), evo::Craft::engine)),
         {"A tribe discovers the engine."}},
        {first(without_subject(about(scene_of(craft_found), evo::Craft::engine))),
         {"A tribe is the first here", "to discover the engine."}},
        {first(without_subject(scene_of(camp_founded))), {"A tribe founds a camp,", "the first here."}},
        {without_subject(scene_of(fire_lit)), {"A fire is lit."}},
        {first(scene_of(fire_lit)), {"The first fire here", "is lit."}},
        {without_subject(scene_of(fire_out)), {"A fire goes out."}},
        {first(scene_of(fire_out)), {"A fire goes out", "for the first time here."}},
        {about(scene_of(built), evo::Craft::building), {"A hut is raised."}},
        {first(about(scene_of(built), evo::Craft::engine)), {"An engine is made,", "the first here."}},
        {about(scene_of(built), evo::Craft::farming), {"A field is laid out."}},
        {scene_of(camp_left), {"A camp is gone:", "its last grazer has died."}},
        {first(scene_of(camp_left)), {"The first camp lost here:", "its last grazer has died."}},
        {scene_of(night_lit), {"Night falls", "on a burning fire."}},
        {scene_of(night_dark), {"Night falls on a tribe", "without a fire."}},
        {scene_of(night_dark, "DARA"), {"Night falls on Dara's tribe", "without a fire."}},
        {scene_of(died_in_night), {"A tribe dies out at night."}},
        {first(scene_of(died_in_night)), {"A tribe dies out at night", "for the first time here."}},
        {scene_of(died_in_night, {}, "BO"), {"Bo is caught at night,", "the last of a tribe."}},
        {scene_of(crossed, "DARA"), {"Dara brings", "stone across the river."}},
        {first(scene_of(crossed)), {"A grazer brings the first", "stone across the river."}},
        {about(scene_of(reached, "DARA"), evo::Region::maze), {"Dara sees the maze."}},
        {first(about(scene_of(reached), evo::Region::rift)), {"A grazer is the first", "to see the rift."}},
        {scene_of(store_built), {"A store is raised."}},
        {first(scene_of(store_built)), {"A store is raised,", "the first here."}},
        {scene_of(caught, {}, "BO"), {"A hunter catches Bo."}},
        {first(scene_of(caught)), {"A hunter catches a grazer,", "the first caught here."}},
        {parent_of(scene_of(caught, {}, "BO"), 7), {"A hunter catches Bo,", "a parent of 7."}},
        {scene_of(caught, "REX", "BO"), {"Rex catches Bo."}},
        {guessed(scene_of(caught, "REX", "BO")), {"Bo is caught", "by one of the hunters."}},
        {first(guessed(scene_of(caught))), {"A grazer is the first caught here,", "by one of the hunters."}},
        {without_subject(scene_of(caught)), {"A grazer is caught by a hunter."}},
        {without_subject(parent_of(scene_of(caught, {}, "BO"), 7)),
         {"Bo, a parent of 7,", "is caught by a hunter."}},
        {first(without_subject(parent_of(scene_of(caught), 7))),
         {"A grazer is caught by a hunter,", "the first caught here."}},
        {scene_of(starved), {"A grazer starves."}},
        {hunter(scene_of(starved)), {"A hunter starves."}},
        {parent_of(scene_of(starved, "DARA"), 5), {"Dara starves,", "a parent of 5."}},
        {parent_of(scene_of(starved, "DARA"), 4), {"Dara starves."}},
        {parent_of(scene_of(old_age, "DARA"), 9), {"Dara dies of old age,", "a parent of 9."}},
        {first(scene_of(old_age)), {"A grazer dies of old age,", "the first here."}},
        {scene_of(newcomer, "YARA"), {"Yara walks in", "from elsewhere."}},
        {first(scene_of(newcomer, "Newcomer 4f2a")),
         {"Newcomer 4f2a walks in,", "the first from elsewhere."}},
        {scene_of(birth), {"A child is born."}},
        {hunter(scene_of(birth)), {"A hunter is born."}},
        {first(scene_of(birth)), {"The first child here", "is born."}},
        {scene_of(birth, "BO"), {"Bo is born."}},
        {scene_of(birth, {}, "DARA"), {"Dara has a child."}},
        {scene_of(birth, "BO", "DARA"), {"Bo is born,", "Dara's child."}},
        {first(scene_of(birth, "BO", "DARA")), {"Bo is born,", "Dara's first child."}},
        {beside(scene_of(birth, "BO", "DARA"), "CY"), {"Bo is born,", "Dara and Cy's child."}},
        {beside(scene_of(birth, {}, "DARA"), "CY"), {"Dara and Cy have a child."}},
    };
    std::array<bool, evo::story_kinds> seen{};
    for (const auto &[scene, lines] : told) {
        CHECK(joined(evo::caption_lines(scene)) == joined(lines));
        CHECK(evo::caption_lines(scene) == lines);
        seen.at(static_cast<std::size_t>(scene.story.kind)) = true;
    }
    CHECK(std::ranges::all_of(seen, [](bool one) { return one; }));
}

TEST_CASE(
    "a caption says first only for a first story, never names a guessed hunter, and is one or two short "
    "lines (#647)") {
    for (std::size_t kind = 0; kind < evo::story_kinds; ++kind)
        for (int choice = 0; choice < 64; ++choice) {
            auto scene = scene_of(static_cast<StoryKind>(kind), (choice & 1) != 0 ? "REX" : "",
                                  (choice & 2) != 0 ? "BO" : "");
            scene.story.first = (choice & 4) != 0;
            scene.story.guessed = (choice & 8) != 0;
            scene.story.children = (choice & 16) != 0 ? 12 : 0;
            if ((choice & 32) != 0)
                scene.story.subject.reset();
            const auto lines = evo::caption_lines(scene);
            const auto text = joined(lines);
            CAPTURE(text);
            REQUIRE_FALSE(lines.empty());
            CHECK(lines.size() <= 2);
            CHECK(text.ends_with("."));
            for (const auto &line : lines)
                CHECK(line.size() <= 35);
            if (!scene.story.first)
                CHECK(text.find("first") == std::string::npos);
            if (scene.story.kind == StoryKind::caught && scene.story.guessed)
                CHECK(text.find("Rex") == std::string::npos);
            const auto told_as = [&](std::string_view words) {
                return text.find(words) != std::string::npos;
            };
            if (told_as("a parent of")) {
                CHECK((scene.story.kind == StoryKind::caught || scene.story.kind == StoryKind::starved ||
                       scene.story.kind == StoryKind::old_age));
                CHECK_FALSE(told_as("by a hunter, a parent of"));
            }
            for (const std::string_view old_one :
                 {"A fire goes out", "A tribe dies out", "A camp is gone", "A tribe discovers"})
                CHECK_FALSE((told_as(old_one) && told_as("the first here")));
        }
    CHECK(evo::caption_lines(scene_of(StoryKind::count)).empty());
}

TEST_CASE("a caption takes a free place beside its subject, stays at its side, and moves only when that is "
          "taken (#647)") {
    evo::CaptionRoom room;
    room.window = {{6, 6}, {1268, 788}};
    room.subject = {640, 400};
    room.reach = 30;
    const Vec2 size{180, 50};
    const auto box = evo::caption_place(room, size, 1.5f);
    CHECK(box.size == size);
    CHECK(box.left() > 670);
    CHECK(box.bottom() < 370);
    auto beside = box.corner - room.subject;
    room.better_seen.push_back(box);
    CHECK(evo::caption_place(room, size, 1.5f, beside) == box);
    room.subject += Vec2{12, -7};
    CHECK(evo::caption_place(room, size, 1.5f, beside).corner == box.corner + Vec2{12, -7});
    room.subject -= Vec2{12, -7};
    room.taken.push_back({box.corner + Vec2{170, 0}, {40, 40}});
    const auto moved = evo::caption_place(room, size, 1.5f, beside);
    CHECK(moved != box);
    CHECK_FALSE(overlap(moved, room.taken.front()));
    room.taken.clear();
    beside = moved.corner - room.subject;
    CHECK(evo::caption_place(room, size, 1.5f, beside) == moved);
}

TEST_CASE("a caption's line never runs over a taken place, however small (#647)") {
    evo::CaptionRoom room;
    room.window = {{6, 6}, {1268, 788}};
    room.subject = {640, 400};
    room.reach = 30;
    const Vec2 size{180, 50};
    const auto free = evo::caption_place(room, size, 1.5f);
    const auto line = evo::caption_line(room, free);
    REQUIRE(kinetra::distance(line.from, line.to) > 100);
    for (int step = 1; step < 64; ++step) {
        CAPTURE(step);
        const auto on_it = kinetra::lerp(line.from, line.to, static_cast<float>(step) / 64);
        room.taken = {{on_it - Vec2{1, 1}, {2, 2}}};
        CHECK(evo::caption_place(room, size, 1.5f) != free);
    }
}

TEST_CASE("without a free place a caption takes the one that hides least, inside the window, and stays there "
          "(#647)") {
    evo::CaptionRoom room;
    room.window = {{6, 6}, {378, 832}};
    room.subject = {195, 422};
    room.reach = 30;
    room.taken = {{{0, 0}, {390, 700}}, {{0, 690}, {390, 154}}};
    const Vec2 size{200, 50};
    const auto box = evo::caption_place(room, size, 1.3f);
    CHECK(box.left() >= 6);
    CHECK(box.right() <= 384);
    CHECK(box.top() >= 6);
    CHECK(box.bottom() <= 838);
    CHECK_FALSE(box.contains(room.subject));
    CHECK(evo::caption_place(room, size, 1.3f, box.corner - room.subject) == box);
}

TEST_CASE(
    "where every place beside the subject covers a panel, the caption takes the free room elsewhere in the "
    "window (#1854)") {
    const Vec2 size{128, 28};
    const ui::Rect map{{10, 82}, {185, 162}}, creature{{40, 250}, {340, 588}}, zoom{{286, 139}, {94, 102}},
        top{{0, 0}, {390, 78}};
    evo::CaptionRoom room;
    room.window = {{6, 6}, {378, 832}};
    room.reach = 30;
    room.taken = room.panels = {map, creature, zoom, top};
    const auto free_of_panels = [&](const ui::Rect &box) {
        return std::ranges::none_of(room.panels, [&](const ui::Rect &panel) { return overlap(box, panel); });
    };
    for (const Vec2 subject : {Vec2{195, 260}, Vec2{195, 422}, Vec2{60, 700}, Vec2{380, 838}}) {
        CAPTURE(subject.x);
        CAPTURE(subject.y);
        room.subject = subject;
        const auto box = evo::caption_place(room, size, 1.3f);
        CHECK(box.size == size);
        CHECK(free_of_panels(box));
        CHECK(box.left() >= room.window.left());
        CHECK(box.right() <= room.window.right());
        CHECK(evo::caption_place(room, size, 1.3f, box.corner - subject) == box);
        const Vec2 over_the_map = map.corner - subject;
        CHECK(free_of_panels(evo::caption_place(room, size, 1.3f, over_the_map)));
    }
    room.taken.push_back({{195, 78}, {195, 61}});
    CHECK_MESSAGE(free_of_panels(evo::caption_place(room, size, 1.3f)),
                  "a name gives way before a panel does");
    room.panels.push_back(room.taken.back());
    const auto box = evo::caption_place(room, size, 1.3f);
    CHECK_FALSE(free_of_panels(box));
    CHECK(box.left() >= room.window.left());
    CHECK(box.right() <= room.window.right());
    CHECK(box.top() >= room.window.top());
    CHECK(box.bottom() <= room.window.bottom());
}

TEST_CASE("a caption that fits between the panels covers none of them, wherever its subject is, also at "
          "fractions of a pixel (#1854)") {
    std::mt19937 random{1854};
    int with_room = 0;
    for (int layout = 0; layout < 300; ++layout) {
        CAPTURE(layout);
        evo::CaptionRoom room;
        room.window = {{6, 6}, {348, 628}};
        room.subject = {kinetra::uniform_between(random, 0, 360), kinetra::uniform_between(random, 0, 640)};
        room.reach = kinetra::uniform_between(random, 22, 60);
        for (int panel = 0; panel < 4; ++panel) {
            const Vec2 size{kinetra::uniform_between(random, 60, 340),
                            kinetra::uniform_between(random, 40, 330)};
            room.panels.push_back({{kinetra::uniform_between(random, 0, 360 - size.x),
                                    kinetra::uniform_between(random, 0, 640 - size.y)},
                                   size});
        }
        room.taken = room.panels;
        const Vec2 size{kinetra::uniform_between(random, 90, 220), kinetra::uniform_between(random, 24, 60)};
        const auto covered = [&](const ui::Rect &box) {
            return std::ranges::any_of(room.panels, [&](const ui::Rect &panel) {
                return overlap({box.corner + Vec2{0.01f, 0.01f}, box.size - Vec2{0.02f, 0.02f}}, panel);
            });
        };
        bool fits = false;
        for (float x = room.window.left(); !fits && x + size.x <= room.window.right(); x += 3)
            for (float y = room.window.top(); !fits && y + size.y <= room.window.bottom(); y += 3)
                fits = !covered({{x, y}, size});
        if (!fits)
            continue;
        ++with_room;
        const auto box = evo::caption_place(room, size, 1.3f);
        CHECK(box.size == size);
        CHECK_FALSE(covered(box));
        CHECK(box.left() >= room.window.left());
        CHECK(box.top() >= room.window.top());
        CHECK(box.right() <= room.window.right() + 0.01f);
        CHECK(box.bottom() <= room.window.bottom() + 0.01f);
    }
    CHECK(with_room > 100);
}

TEST_CASE("sent away from its subject by a panel, the caption lies against that panel on the subject's side, "
          "at every fraction of a pixel (#1854)") {
    int farther = 0;
    for (int step = 0; step < 100; ++step) {
        const float part = static_cast<float>(step) / 100;
        evo::CaptionRoom room;
        room.window = {{6, 6}, {1268, 788}};
        room.subject = {900, 400};
        room.reach = 30;
        room.taken = room.panels = {{{500 + part, 0}, {780 - part, 800}}};
        const auto box = evo::caption_place(room, {180.3f + part / 7, 50}, 1.3f);
        CHECK(box.right() <= 500 + part + 0.01f);
        farther += box.right() < 500 + part - 0.01f ? 1 : 0;
    }
    CHECK_MESSAGE(farther == 0, "of 100 captions lie farther from their subject than the free room asks");
}

TEST_CASE("a caption against a panel keeps its place when a creature walks under it, at every fraction of a "
          "pixel (#647, #1854)") {
    int jumps = 0;
    for (int step = 0; step < 100; ++step) {
        const float part = static_cast<float>(step) / 100;
        evo::CaptionRoom room;
        room.window = {{6, 6}, {378, 832}};
        room.subject = {195 + part, 500 + part / 3};
        room.reach = 30;
        room.taken = room.panels = {{{0, 0}, {390, 100}}, {{0, 180 + part}, {390, 664}}};
        const Vec2 size{128.7f, 28.3f + part / 7};
        const auto box = evo::caption_place(room, size, 1.3f);
        room.better_seen = {{box.corner + Vec2{20, 5}, {12, 12}}};
        const auto next = evo::caption_place(room, size, 1.3f, box.corner - room.subject);
        jumps += kinetra::distance(next.corner, box.corner) > 1 ? 1 : 0;
    }
    CHECK_MESSAGE(jumps == 0, "of 100 captions jump while no panel moved");
}

TEST_CASE("a caption against any side of a panel keeps its place when a creature walks under it (#1854)") {
    struct Side {
        std::string_view name;
        Vec2 corner, size, subject;
    };
    for (const auto &side : {Side{"right", {-10, -10}, {900, 820}, {50, 400}},
                             Side{"bottom", {-10, -10}, {1300, 600}, {640, 50}},
                             Side{"left", {400, -10}, {900, 820}, {850, 400}},
                             Side{"top", {-10, 200}, {1300, 620}, {640, 510}}}) {
        CAPTURE(side.name);
        int jumps = 0;
        for (int step = 0; step < 100; ++step) {
            const float part = static_cast<float>(step) / 100;
            evo::CaptionRoom room;
            room.window = {{6, 6}, {1268, 788}};
            room.reach = 30;
            room.taken = room.panels = {{side.corner + Vec2{part, part}, side.size}};
            room.subject = side.subject + Vec2{part / 3, part / 7};
            const Vec2 size{128.7f, 28.3f + part / 7};
            const auto box = evo::caption_place(room, size, 1.3f);
            CHECK_FALSE(overlap(box, room.panels.front()));
            room.better_seen = {{box.corner + Vec2{20, 5}, {12, 12}}};
            const auto next = evo::caption_place(room, size, 1.3f, box.corner - room.subject);
            jumps += kinetra::distance(next.corner, box.corner) > 1 ? 1 : 0;
        }
        CHECK_MESSAGE(jumps == 0, "of 100 captions jump while no panel moved");
    }
}

TEST_CASE(
    "a kept caption that a panel reaches moves off it, also where only a name's place is left beside the "
    "subject (#1854)") {
    evo::CaptionRoom room;
    room.window = {{6, 6}, {1268, 788}};
    room.subject = {640, 400};
    room.reach = 30;
    room.panels = {{{0, 0}, {1280, 40}}};
    room.taken = {room.panels.front(), {{200, 60}, {880, 680}}};
    const auto box = evo::caption_place(room, {180, 50}, 1, Vec2{10, 39} - room.subject);
    CHECK_FALSE(overlap(box, room.panels.front()));
}

TEST_CASE("names alone never send a caption away from its subject (#1854)") {
    evo::CaptionRoom room;
    room.window = {{6, 6}, {1268, 788}};
    room.subject = {640, 400};
    room.reach = 30;
    room.taken = {{{200, 60}, {880, 680}}};
    room.panels = {{{0, 0}, {1280, 40}}};
    room.taken.push_back(room.panels.front());
    const Vec2 size{180, 50};
    const auto box = evo::caption_place(room, size, 1);
    CHECK(kinetra::distance(box.center(), room.subject) < 350);
    room.panels = room.taken;
    const auto away = evo::caption_place(room, size, 1);
    CHECK_FALSE(overlap(away, room.taken.front()));
    CHECK_FALSE(overlap(away, room.taken.back()));
}

TEST_CASE("the caption's line runs from the edge of its subject to the nearest side of the box (#647)") {
    evo::CaptionRoom room;
    room.subject = {200, 200};
    room.reach = 20;
    const auto right = evo::caption_line(room, {{300, 180}, {100, 40}});
    CHECK(right.to == Vec2{300, 200});
    CHECK(right.from.x == doctest::Approx(220));
    const auto left = evo::caption_line(room, {{20, 180}, {100, 40}});
    CHECK(left.to == Vec2{120, 200});
    const auto above = evo::caption_line(room, {{150, 60}, {100, 40}});
    CHECK(above.to == Vec2{200, 100});
    CHECK(above.from.y == doctest::Approx(180));
    CHECK(evo::caption_line(room, {{150, 260}, {100, 40}}).to == Vec2{200, 260});
    const auto over = evo::caption_line(room, {{150, 170}, {100, 40}});
    CHECK_MESSAGE(over.from == over.to, "a box over its subject has no line");
}

TEST_CASE("CINEMA and C start and stop the documentary camera, by mouse, finger and key, in PLAY and LAB "
          "(#647)") {
    for (const auto viewport : {phone, desktop})
        for (const bool lab : {false, true}) {
            CAPTURE(viewport.x);
            CAPTURE(lab);
            Play play(open_world(), viewport);
            auto &application = play.application();
            application.set_view(lab ? evo::View::lab : evo::View::play);
            play.frames(1);
            const auto button = play.button(button_card);
            CHECK(button.left() >= play.button("evo.hud.stats").right());
            CHECK(play.rect("evo.lab.rules").has_value() == lab);
            if (lab)
                CHECK(play.button("evo.lab.rules").left() >= button.right());
            CHECK(play.button("evo.lab.play").left() >= button.right());
            for (const bool finger : {false, true}) {
                play.press(button.center(), finger);
                CHECK(application.documentary());
                CHECK_FALSE(application.statistics);
                play.frames(30);
                CHECK(application.documentary());
                play.press(button.center(), finger);
                CHECK_FALSE(application.documentary());
                play.frames(2);
            }
            play.input.press(Key::c);
            play.frames(40);
            CHECK_MESSAGE(application.documentary(), "a key held down starts it once");
            play.input.release(Key::c);
            play.frames(2);
            play.input.tap(Key::c);
            play.frames(2);
            CHECK_FALSE(application.documentary());
            CHECK(play.explained());
        }
}

TEST_CASE(
    "on a dense screen CINEMA and STATS take no tap from RULES and its panel, PLAY, LAB, SEE or the map "
    "(#647)") {
    std::size_t tried = 0;
    for (const auto viewport : {phone, desktop})
        for (const auto &[lab, panel] : {std::pair{false, false}, {true, false}, {true, true}})
            for (const float density : {1.f, 2.f}) {
                CAPTURE(viewport.x);
                CAPTURE(lab);
                CAPTURE(panel);
                CAPTURE(density);
                Play play(panel ? quiet_world() : open_world({"YARA"}), viewport);
                auto &application = play.application();
                application.time().set_paused(true);
                application.set_view(lab ? evo::View::lab : evo::View::play);
                application.rules_open = false;
                play.touch();
                application.clear_selection();
                application.rules_open = panel;
                play.frames(1);
                REQUIRE(play.rect("evo.lab.rule_panel").has_value() == panel);
                const auto cinema = play.button(button_card), stats = play.button("evo.hud.stats");
                std::vector<ui::Rect> others;
                for (const auto &entry : play.session->explained().entries())
                    if (!entry.world && entry.card != button_card && entry.card != "evo.hud.stats" &&
                        !entry.card.starts_with("evo.habitat."))
                        others.push_back(entry.rect);
                CHECK(others.size() > 2);
                std::size_t missed = 0;
                const auto tap = [&](Vec2 at) {
                    application.set_view(lab ? evo::View::lab : evo::View::play);
                    application.rules_open = panel;
                    application.map_folded = false;
                    application.clear_selection();
                    application.set_documentary(false);
                    play.input.touch_tap(2, at);
                    play.frame(density);
                    const auto taken = std::pair{application.documentary(), application.statistics};
                    application.set_documentary(false);
                    application.statistics = false;
                    play.frames(1);
                    return taken;
                };
                const float reach = density * kinetra::min_touch_target / 2;
                if (panel && viewport == desktop && density == 2)
                    REQUIRE(overlap(play.button("evo.lab.rule_panel"),
                                    {cinema.center() - Vec2{reach, reach}, Vec2{reach, reach} * 2}));
                for (float x = stats.left(); x < cinema.right() + reach; x += 5)
                    for (float y = 1; y < cinema.center().y + reach; y += 5) {
                        const Vec2 at{x, y};
                        if (cinema.contains(at) || stats.contains(at) ||
                            std::ranges::none_of(others,
                                                 [&](const ui::Rect &other) { return other.contains(at); }))
                            continue;
                        ++tried;
                        missed += tap(at) != std::pair{false, false} ? 1u : 0u;
                    }
                CHECK(missed == 0);
                CHECK(tap(cinema.center()) == std::pair{true, false});
                CHECK(tap(stats.center()) == std::pair{false, true});
            }
    CHECK(tried > 100);
}

TEST_CASE("beside a narrow bar CINEMA keeps every other button in place, and goes only where none fits "
          "(#647)") {
    for (const bool lab : {false, true})
        for (const bool debug : {false, true})
            for (const bool gif : {false, true})
                for (const float wide : {320.f, 360.f, 375.f, 390.f, 412.f, 844.f, 1280.f}) {
                    CAPTURE(lab);
                    CAPTURE(debug);
                    CAPTURE(gif);
                    CAPTURE(wide);
                    evo::Application application(open_world());
                    application.set_view(lab ? evo::View::lab : evo::View::play);
                    application.debug = debug;
                    application.gif_button = gif;
                    const Vec2 viewport{wide, 844};
                    const auto bar = evo::top_bar(application, viewport);
                    const auto rules = evo::rules_button(application, viewport);
                    REQUIRE(rules.has_value() == lab);
                    CHECK(bar.cinema.has_value() ==
                          (wide > 366 || (wide > 320 ? !(debug && gif) : !debug && !gif)));
                    float free = evo::stats_button(application).right();
                    for (const auto &button : {bar.cinema, rules, std::optional(bar.views[0])})
                        if (button) {
                            CHECK(button->left() >= free);
                            free = button->right();
                        }
                    CHECK(bar.views[1].right() <= wide);
                }
}

TEST_CASE("over a run in PLAY on a phone the caption lies free of every panel, name and button, tells one "
          "story from begin to end, and does not jump (#647)") {
    Play play(open_world({"YARA", "Zed"}), phone);
    expect_free_run(play, false);
}

TEST_CASE("over a run in LAB on a phone the caption lies free, tells one story and does not jump (#647)") {
    Play play(open_world({"YARA", "Zed"}), phone);
    expect_free_run(play, true);
}

TEST_CASE("over a run in PLAY on the desktop the caption lies free, tells one story and does not jump "
          "(#647)") {
    Play play(open_world({"YARA", "Zed"}), desktop);
    expect_free_run(play, false);
}

TEST_CASE("over a run in LAB on the desktop the caption lies free, tells one story and does not jump "
          "(#647)") {
    Play play(open_world({"YARA", "Zed"}), desktop);
    expect_free_run(play, true);
}

TEST_CASE("in a world with a ladder, a clock and named places the caption lies free of them at both sizes "
          "(#647)") {
    for (const auto viewport : {phone, desktop}) {
        CAPTURE(viewport.x);
        Play play(one_line(evo::regions_settings(evo::Region::meadow)), viewport);
        play.application().ups = 4 * evo::Application::real_time_ups;
        expect_free_run(play, false);
    }
}

TEST_CASE("the caption lies free of a sheet, the debug menu and a chosen creature's panel that were open "
          "before the mode began (#647)") {
    for (const auto viewport : {phone, desktop})
        for (const std::string_view open : {"statistics", "creature", "rules", "menu"}) {
            CAPTURE(viewport.x);
            CAPTURE(open);
            Play play(open_world(), viewport);
            auto &application = play.application();
            if (open == "statistics")
                application.statistics = true;
            if (open == "rules") {
                application.set_view(evo::View::lab);
                application.rules_open = true;
            }
            if (open == "creature") {
                application.set_view(evo::View::lab);
                application.follow(application.world().creatures().front().id);
            }
            if (open == "menu") {
                application.debug = true;
                play.frames(1);
                play.press(play.button("evo.settings.debug_button").center());
                REQUIRE(play.rect("evo.menu.panel"));
            }
            play.film();
            if (viewport == desktop || open != "menu")
                play.expect_free_caption();
            CHECK(play.explained());
        }
}

TEST_CASE(
    "over a run in LAB on a phone the caption covers neither the map nor the panel of a creature or the "
    "rules (#1854)") {
    struct Run {
        Vec2 viewport;
        bool rules{};
        int frames_before{};
    };
    for (const auto &run : {Run{phone, false, 10}, Run{{360, 640}, true, 1}}) {
        CAPTURE(run.viewport.x);
        CAPTURE(run.rules);
        Play play(open_world(), run.viewport);
        auto &application = play.application();
        application.set_view(evo::View::lab);
        if (!run.rules)
            application.follow(application.world().creatures().front().id);
        application.rules_open = run.rules;
        play.frames(run.frames_before, 0.05);
        REQUIRE(play.rect(run.rules ? "evo.lab.rule_panel" : "evo.lab.panel"));
        application.set_documentary(true);
        std::size_t shown = 0;
        for (int frame = 0; frame < 200; ++frame) {
            play.frames(1, 0.1);
            shown += play.rect(caption_card) ? 1u : 0u;
            play.expect_free_caption();
        }
        CHECK(shown > 100);
    }
}

TEST_CASE("the settings panel hides the caption and keeps the mode, and STATISTICS in it gives the camera "
          "back (#647)") {
    Play play(open_world());
    auto &application = play.application();
    play.film();
    play.input.tap(Key::control);
    play.frames(2);
    REQUIRE(play.rect("evo.settings.panel"));
    CHECK_FALSE(play.rect(caption_card));
    CHECK(application.documentary());
    play.press(play.button("evo.settings.resume").center());
    play.frames(2);
    CHECK(application.documentary());
    CHECK(play.rect(caption_card));
    play.input.tap(Key::control);
    play.frames(2);
    play.press(play.button("evo.settings.statistics").center());
    CHECK(application.statistics);
    CHECK_FALSE(application.documentary());
}

TEST_CASE("a press on any panel or button in PLAY gives the camera back and does what it always does "
          "(#647)") {
    expect_given_back("evo.hud.stats", desktop, false, as_it_is,
                      shown([](Shown it) { return it.statistics; }));
    expect_given_back("evo.hud.statistics_close", desktop, false, with_sheet,
                      shown([](Shown it) { return !it.statistics; }));
    expect_given_back("evo.lab.lab", desktop, false, as_it_is, shown([](Shown it) { return it.lab(); }));
    expect_given_back("evo.hud.map_fold", desktop, false, as_it_is,
                      shown([](Shown it) { return it.map_folded; }));
    expect_given_back("evo.hud.next_group", desktop, false, as_it_is, [](Play &play) {
        const auto &clusters = play.application().clusters();
        return std::ranges::any_of(clusters, [&](const evo::CreatureCluster &cluster) {
            return cluster.center == play.camera.position;
        });
    });
    expect_given_back("evo.newcomer.panel", desktop, false, as_it_is,
                      shown([](Shown it) { return it.selected() != nullptr; }));
}

TEST_CASE(
    "the hand's menu closes when the film starts, and a right click that opens it gives the camera back "
    "(#647, #694)") {
    Play play(open_world());
    auto &application = play.application();
    play.frames(1);
    const Vec2 at = play.camera.viewport / 2;
    evo::testing::open_hand(*play.session, play.input, play.camera, at);
    REQUIRE(evo::testing::hand_open(*play.session));
    play.film();
    CHECK_FALSE(evo::testing::hand_open(*play.session));
    REQUIRE(application.documentary());
    evo::testing::open_hand(*play.session, play.input, play.camera, at);
    CHECK_FALSE(application.documentary());
    CHECK(evo::testing::hand_open(*play.session));
    CHECK_FALSE(application.world().tally().touched());
}

TEST_CASE("a press on LAB's buttons and the legend gives the camera back and does what it always does "
          "(#647)") {
    expect_given_back("evo.hud.stats", phone, true, as_it_is, shown([](Shown it) { return it.statistics; }));
    expect_given_back("evo.lab.rules", desktop, true, as_it_is,
                      shown([](Shown it) { return it.rules_open == true; }));
    expect_given_back("evo.lab.rules", phone, true, as_it_is,
                      shown([](Shown it) { return it.rules_open == true; }));
    expect_given_back("evo.lab.see_trails", desktop, true, as_it_is,
                      shown([](Shown it) { return it.sees(evo::SeeLayer::trails); }));
    expect_given_back("evo.lab.play", desktop, true, as_it_is, shown([](Shown it) { return !it.lab(); }));
    expect_given_back(
        "evo.overlay.legend", desktop, true,
        [](evo::Application &application) { application.debug = application.overlays.territory = true; },
        shown([](Shown it) { return !it.legend_open; }), Vec2{0.5f, 0.1f});
}

TEST_CASE("a press on a chosen creature's panel gives the camera back and does what it always does (#647)") {
    expect_given_back("evo.lab.tab_goal", {390, 620}, true, with_creature,
                      shown([](Shown it) { return it.lab_tab == evo::LabTab::goal; }));
    expect_given_back("evo.lab.panel", desktop, true, with_creature,
                      shown([](Shown it) { return it.selected() && !it.documentary(); }));
    expect_given_back("evo.lab.close", desktop, true, with_creature,
                      shown([](Shown it) { return it.panel_creature() == nullptr; }));
    expect_given_back(
        "evo.lab.keep", desktop, true,
        [](evo::Application &application) {
            with_creature(application);
            application.lab_tab = evo::LabTab::goal;
        },
        [](Play &play) { return play.rect("evo.file.note").has_value(); });
}

TEST_CASE("in LAB a drag along SEE and a slider give the camera back, and SPEED keeps it on (#647)") {
    Play lab(open_world());
    auto &application = lab.application();
    application.set_view(evo::View::lab);
    application.rules_open = true;
    lab.film();
    lab.press(lab.button("evo.lab.rule_speed").center() + Vec2{60, 0});
    CHECK(application.speed() != 1);
    CHECK(application.documentary());
    lab.press(lab.button("evo.lab.rule_food").center() + Vec2{60, 0});
    CHECK_FALSE(application.documentary());
    Play narrow(open_world(), phone);
    narrow.application().set_view(evo::View::lab);
    narrow.film();
    const auto row = narrow.button("evo.lab.see").center();
    narrow.input.touch_down(3, row);
    narrow.frames(1);
    narrow.input.touch_move(3, row - Vec2{60, 0});
    narrow.frames(1);
    CHECK_FALSE(narrow.application().documentary());
}

TEST_CASE("a press on a creature, a line's name or the caption gives the camera back, and the first two "
          "choose as always (#647)") {
    for (const bool finger : {false, true}) {
        CAPTURE(finger);
        Play play(open_world());
        auto &application = play.application();
        play.film();
        application.time().set_paused(true);
        play.frames(1);
        const auto *subject = application.scene_subject();
        const auto id = subject ? subject->id : 0;
        play.press(play.button(caption_card).center(), finger);
        CHECK_FALSE(application.documentary());
        CHECK_FALSE(application.selected());
        play.frames(1);
        const auto &nearest = *std::ranges::min_element(
            application.world().creatures(), {}, [&](const evo::Creature &creature) {
                return kinetra::distance(creature.position, play.camera.position);
            });
        const auto chosen = subject ? id : nearest.id;
        application.set_documentary(true);
        const auto place =
            application.drawn(*std::ranges::find(application.world().creatures(), chosen, &evo::Creature::id))
                .position;
        play.press(play.camera.world_to_screen(place), finger);
        CHECK_FALSE(application.documentary());
        REQUIRE(application.selected());
        CHECK(application.selected()->id == chosen);
        Play sent(open_world({"YARA"}));
        auto &world = sent.application();
        world.time().set_paused(true);
        world.follow(world.world().arrivals()[0]->first);
        sent.frames(2);
        world.clear_selection();
        world.set_documentary(true);
        sent.frames(1);
        sent.press(sent.button("evo.newcomer.name").center(), finger);
        CHECK_FALSE(world.documentary());
        REQUIRE(world.selected());
        CHECK(world.selected()->id == evo::name_bearer(world.world(), 4)->id);
    }
}

TEST_CASE(
    "a tap, a hold, a right click or a drag on the caption gives the camera back, and never opens the hand's "
    "menu on the ground under it (#647)") {
    for (const std::string_view gesture : {"tap", "hold", "right click", "drag"}) {
        CAPTURE(gesture);
        Play play(open_world());
        auto &application = play.application();
        if (gesture != "right click")
            play.touch();
        application.clear_selection();
        play.film();
        std::vector<std::string> told;
        application.executed = [&](std::string_view line) { told.emplace_back(line); };
        const auto at = play.button(caption_card).center();
        const auto place = play.camera.position;
        const auto act = [&](std::int64_t finger) {
            if (gesture == "tap")
                play.input.touch_tap(finger, at);
            else if (gesture == "right click")
                play.input.move_to(at).click(kinetra::MouseButton::right);
            else
                play.input.touch_down(finger, at);
            play.frames(gesture == "hold" ? 40 : 1);
            if (gesture == "drag") {
                play.input.touch_move(finger, at + Vec2{80, 0});
                play.frames(1);
            }
            if (gesture != "tap" && gesture != "right click")
                play.input.touch_up(finger);
            play.frames(2);
        };
        act(6);
        CHECK(told == std::vector<std::string>{"documentary off"});
        CHECK_FALSE(application.documentary());
        CHECK_FALSE(application.selected());
        CHECK_FALSE(application.world().tally().touched());
        CHECK((play.camera.position != place) == (gesture == "drag"));
        CHECK_FALSE(play.rect(caption_card));
        CHECK_FALSE(evo::testing::hand_open(*play.session));
        if (gesture == "tap" || gesture == "drag")
            continue;
        act(7);
        CHECK_MESSAGE(evo::testing::hand_open(*play.session),
                      "the same press opens the hand's menu once the caption is gone");
    }
}

TEST_CASE(
    "a hold, a tap or a click that began on the caption never reaches the ground when the scene ends under "
    "it (#647)") {
    const auto two = quiet_world();
    for (const std::string_view gesture : {"hold", "tap", "mouse"}) {
        CAPTURE(gesture);
        Play play(evo::testing::with_age(two, 1, two.settings().lifespan - 1));
        auto &application = play.application();
        play.touch();
        application.clear_selection();
        play.film();
        for (int frame = 0; frame < 400 && application.scene()->seconds < 19.8; ++frame)
            play.frames(1, 0.05);
        const auto at = play.button(caption_card).center();
        Pressed press(play, gesture, at);
        for (int frame = 0; frame < 4; ++frame)
            play.frames(1, 0.05);
        REQUIRE_FALSE(play.rect(caption_card));
        REQUIRE(press.told.empty());
        press.finish();
        CHECK(press.told == std::vector<std::string>{"documentary off"});
        CHECK_FALSE(application.selected());
        CHECK_FALSE(application.world().tally().touched());
    }
}

TEST_CASE("a hold, a tap or a click that began on open ground does what it always does when a caption comes "
          "under it (#647)") {
    const auto begin = [](Play &play) {
        play.touch();
        play.application().clear_selection();
        play.application().set_documentary(true);
        const auto gliding = [&] {
            const auto *scene = play.application().scene();
            return scene && !scene->cuts && scene->seconds > 1.2 && scene->seconds < 1.3;
        };
        for (int frame = 0; frame < 2000 && !gliding(); ++frame)
            play.frames(1, 0.05);
        REQUIRE(gliding());
        REQUIRE_FALSE(play.rect(caption_card));
    };
    Play before(open_world());
    begin(before);
    before.to_caption();
    const auto at = before.button(caption_card).center();
    for (const std::string_view gesture : {"hold", "tap", "mouse"}) {
        CAPTURE(gesture);
        Play play(open_world());
        begin(play);
        auto &application = play.application();
        Pressed press(play, gesture, at);
        play.to_caption();
        REQUIRE(play.button(caption_card).contains(at));
        REQUIRE(press.told.empty());
        press.finish();
        CHECK_FALSE(application.documentary());
        if (gesture == "hold") {
            CHECK_MESSAGE(evo::testing::hand_open(*play.session), "the hold opens the menu where it rests");
        } else {
            REQUIRE(application.selected());
            CHECK(application.selected()->id == press.id);
        }
    }
}

TEST_CASE("with CALM MODE every scene cuts and has its caption at once (#647)") {
    std::array<std::size_t, 2> glides{}, scenes{};
    for (const bool calm : {false, true}) {
        CAPTURE(calm);
        auto memory = std::make_shared<kinetra_lab::GuideMemory>();
        memory->accessibility->calm = calm;
        Play play(evo::create_session(open_world(), memory, evo::stored_open_world_hunter()), desktop);
        auto &application = play.application();
        application.set_documentary(true);
        for (int frame = 0; frame < 180; ++frame) {
            play.frames(1, 0.1);
            const auto *scene = application.scene();
            if (!scene || scene->seconds > 0)
                continue;
            ++scenes[calm];
            glides[calm] += scene->cuts ? 0u : 1u;
            CHECK((play.camera.position == application.scene_place()) == scene->cuts);
            CHECK(play.rect(caption_card).has_value() == scene->cuts);
        }
    }
    CHECK(scenes[0] == scenes[1]);
    CHECK(glides[0] > 0);
    CHECK(glides[1] == 0);
}

TEST_CASE("CALM MODE turned on in the middle of a glide brings the camera to its scene at once (#647)") {
    auto memory = std::make_shared<kinetra_lab::GuideMemory>();
    Play play(evo::create_session(open_world(), memory, evo::stored_open_world_hunter()), desktop);
    auto &application = play.application();
    application.set_documentary(true);
    const auto gliding = [&] {
        const auto *scene = application.scene();
        return scene && !scene->cuts && scene->seconds > 0.4 && scene->seconds < 1;
    };
    for (int frame = 0; frame < 6000 && !gliding(); ++frame)
        play.frames(1);
    REQUIRE(gliding());
    REQUIRE(play.camera.position != application.scene_place());
    memory->accessibility->calm = true;
    play.frames(1);
    CHECK(play.camera.position == application.scene_place());
}

TEST_CASE("a press on the whole brain's panel gives the camera back and does what it always does (#647)") {
    for (const bool finger : {false, true})
        for (const bool on_name : {false, true}) {
            CAPTURE(finger);
            CAPTURE(on_name);
            Play play(open_world());
            auto &application = play.application();
            application.debug = true;
            with_creature(application);
            const auto chosen = application.selected()->id;
            application.set_documentary(true);
            play.frames(2);
            const auto name = play.button("evo.brain.name");
            const auto panel = play.button("evo.brain.panel");
            const Vec2 title = panel.corner + Vec2{3, 3};
            REQUIRE_FALSE(name.contains(title));
            play.press(on_name ? name.center() : title, finger);
            play.frames(1);
            CHECK_FALSE(application.documentary());
            REQUIRE(application.selected());
            CHECK(application.selected()->id == chosen);
            CHECK(play.rect("evo.brain.naming").has_value() == on_name);
        }
}

TEST_CASE("SOUND, VOLUME, FRAME TIMES and CALM MODE in SETTINGS keep the mode on (#647)") {
    for (const bool finger : {false, true}) {
        CAPTURE(finger);
        auto memory = std::make_shared<kinetra_lab::GuideMemory>();
        Play play(evo::create_session(open_world(), memory, evo::stored_open_world_hunter()), desktop);
        auto &application = play.application();
        play.film();
        play.input.tap(Key::control);
        play.frames(2);
        const bool sound = memory->sound->on, calm = memory->accessibility->calm;
        for (const std::string_view card : {"evo.settings.sound", "evo.settings.volume",
                                            "evo.settings.frame_times", "evo.settings.calm_mode"}) {
            CAPTURE(card);
            play.press(play.button(card).center(), finger);
            play.frames(1);
            CHECK(application.documentary());
        }
        CHECK(memory->sound->on != sound);
        CHECK(memory->accessibility->calm != calm);
        play.input.tap(Key::control);
        play.to_caption();
        CHECK(application.documentary());
    }
}

TEST_CASE("the card of a line's end stops the world and its scene at once, and closing it keeps the mode on "
          "(#647)") {
    evo::WorldSettings rules;
    rules.lifespan = 5;
    for (const auto viewport : {phone, desktop})
        for (const bool finger : {false, true}) {
            CAPTURE(viewport.x);
            CAPTURE(finger);
            Play play(open_world({"YARA"}, rules), viewport, Ticks::until_an_end_card);
            auto &application = play.application();
            application.set_documentary(true);
            application.ups = 600;
            for (int frame = 0; frame < 3000 && !play.session->end_screen(); ++frame)
                play.frames(1);
            REQUIRE(play.session->end_screen());
            application.ups = evo::Application::real_time_ups;
            play.frames(40);
            const auto ticks = application.world().ticks();
            REQUIRE(application.scene());
            const auto seconds = application.scene()->seconds;
            CHECK_FALSE(play.rect(caption_card));
            play.frames(60);
            CHECK(application.world().ticks() == ticks);
            CHECK(application.scene()->seconds == seconds);
            play.press(play.button("evo.end.go_on").center(), finger);
            CHECK_FALSE(play.session->end_screen());
            CHECK(application.documentary());
            play.frames(20);
            CHECK(application.world().ticks() > ticks);
            play.to_caption();
            CHECK(application.documentary());
        }
}

TEST_CASE("the card at the end of a run stops the scene, hides its caption and keeps the mode on (#647)") {
    auto short_lives = evo::regions_settings(evo::Region::meadow);
    short_lives.lifespan = 15;
    for (const auto viewport : {phone, desktop}) {
        CAPTURE(viewport.x);
        Play play(one_line(short_lives), viewport, Ticks::until_an_end_card);
        auto &application = play.application();
        application.set_documentary(true);
        application.ups = 600;
        for (int frame = 0; frame < 3000 && !play.session->end_screen(); ++frame)
            play.frames(1);
        REQUIRE(application.run_end());
        REQUIRE(play.session->end_screen());
        play.frames(2);
        REQUIRE(application.scene());
        const auto seconds = application.scene()->seconds;
        play.frames(60);
        CHECK_FALSE(play.rect(caption_card));
        CHECK(application.scene()->seconds == seconds);
        CHECK(application.documentary());
        CHECK(play.explained());
    }
}

TEST_CASE("LOOK IN LAB on the card of a run gives the camera back, as LAB does (#647)") {
    auto short_lives = evo::regions_settings(evo::Region::meadow);
    short_lives.lifespan = 15;
    for (const bool finger : {false, true}) {
        CAPTURE(finger);
        Play play(one_line(short_lives), desktop, Ticks::until_an_end_card);
        auto &application = play.application();
        application.set_documentary(true);
        application.ups = 600;
        for (int frame = 0; frame < 3000 && !play.session->end_screen(); ++frame)
            play.frames(1);
        REQUIRE(play.session->end_screen());
        application.ups = evo::Application::real_time_ups;
        play.frames(40);
        REQUIRE(application.documentary());
        play.press(play.button("evo.end.lab").center(), finger);
        CHECK(application.lab());
        CHECK_FALSE(application.documentary());
        CHECK_FALSE(play.session->end_screen());
    }
}

TEST_CASE("the help lists C, and the button and the caption each have their card (#647)") {
    Play play(open_world());
    play.film();
    const auto &cards = play.session->cards();
    REQUIRE(cards.find(button_card));
    REQUIRE(cards.find(caption_card));
    CHECK(play.explained());
    kinetra::Accessibility accessibility;
    kinetra::SoundSettings sound;
    const auto rows = evo::settings_panel_rows(play.application(), accessibility, sound);
    const bool listed = std::ranges::any_of(rows, [](const kinetra::SettingsRow &row) {
        const auto *help = std::get_if<kinetra::HelpSection>(&row);
        return help && std::ranges::find(help->lines, "C  CINEMA") != help->lines.end();
    });
    CHECK(listed);
}

TEST_CASE("a tribe that dies out at night is never called a parent, also when its last grazer had many "
          "children (#647)") {
    for (const std::uint32_t children : {0U, 4U, 5U, 12U}) {
        CAPTURE(children);
        CHECK(joined(evo::caption_lines(parent_of(scene_of(StoryKind::died_in_night), children))) ==
              "A tribe dies out at night.");
    }
}

TEST_CASE("a press on a rule's knob gives the camera back before the knob moves, and changes no rule "
          "(#647)") {
    for (const bool finger : {false, true}) {
        CAPTURE(finger);
        Play play(open_world());
        auto &application = play.application();
        application.set_view(evo::View::lab);
        application.rules_open = true;
        play.film();
        const auto food = application.rule(evo::LiveRule::food);
        const auto panel = evo::rule_panel(application, desktop, nullptr, evo::theme());
        REQUIRE(panel);
        const auto knob = panel->slider(evo::LiveRule::food).at(evo::rule_share(evo::LiveRule::food, food));
        if (finger)
            play.input.touch_down(3, knob);
        else
            play.input.move_to(knob).press_button(kinetra::MouseButton::left);
        play.frames(2);
        CHECK(application.rule(evo::LiveRule::food) == food);
        CHECK_FALSE(application.documentary());
    }
}

TEST_CASE("the wheel, a drag, a pinch and the hand give the camera back halfway a glide, from where it is "
          "then (#647)") {
    for (const std::string_view gesture : {"wheel", "drag", "pinch", "hand"}) {
        CAPTURE(gesture);
        Play play(open_world());
        auto &application = play.application();
        application.set_documentary(true);
        const auto gliding = [&] {
            const auto *scene = application.scene();
            return scene && !scene->cuts && scene->seconds > 0.4 && scene->seconds < 1;
        };
        for (int frame = 0; frame < 6000 && !gliding(); ++frame)
            play.frames(1);
        REQUIRE(gliding());
        const auto at = play.camera.viewport / 2 + Vec2{0, 60};
        auto glided = play.camera;
        if (gesture == "wheel")
            play.input.move_to(at).scroll(1);
        else if (gesture == "hand")
            play.input.move_to(at).click(kinetra::MouseButton::right);
        else {
            play.input.touch_down(1, at);
            if (gesture == "pinch")
                play.input.touch_down(2, at + Vec2{60, 0});
            play.frames(1);
            glided = play.camera;
            play.input.touch_move(1, at - Vec2{50, 0});
        }
        play.frames(1);
        CHECK_FALSE(application.documentary());
        const auto left = play.camera;
        CHECK(kinetra::distance(left.position, glided.position) < 200 / glided.pixels_per_unit);
        if (gesture == "hand") {
            CHECK(left.position == glided.position);
            CHECK(left.pixels_per_unit == glided.pixels_per_unit);
        } else if (gesture == "drag") {
            CHECK(left.position != glided.position);
            CHECK(left.pixels_per_unit == glided.pixels_per_unit);
        } else
            CHECK(left.pixels_per_unit != glided.pixels_per_unit);
    }
}

TEST_CASE("the caption stays free, inside the window and off its subject when the world is seen in 2.5D or "
          "3D and when the window changes size (#647)") {
    for (const auto mode : {kinetra::ViewMode::angled, kinetra::ViewMode::perspective}) {
        CAPTURE(static_cast<int>(mode));
        auto memory = std::make_shared<kinetra_lab::GuideMemory>();
        memory->chosen_view->mode = mode;
        memory->view_switch = kinetra::ViewSwitch{mode};
        memory->view = memory->view_switch.view();
        Play play(evo::create_session(open_world(), memory, evo::stored_open_world_hunter()), desktop);
        auto &application = play.application();
        play.film();
        std::size_t shown = 0;
        for (int frame = 0; frame < 240; ++frame) {
            play.camera.viewport = frame % 80 < 40 ? desktop : phone;
            play.frames(1, 0.1);
            const auto box = play.rect(caption_card);
            if (!box || play.session->end_screen())
                continue;
            ++shown;
            CHECK(memory->view.mode == mode);
            play.expect_free_caption();
            CHECK(play.camera.position == application.scene_place());
            const auto subject = kinetra::SceneCamera{play.camera, memory->view}.screen(
                kinetra::at_height(application.scene_place(), 0));
            REQUIRE(subject);
            CHECK_FALSE(box->contains(*subject));
        }
        CHECK(shown > 100);
        CHECK(application.documentary());
    }
}

TEST_CASE(
    "every touch of WORLD RULES gives the camera back, also one that changes nothing, and SPEED keeps it "
    "(#647)") {
    using evo::LiveRule;
    Play play(open_world());
    auto &application = play.application();
    application.set_view(evo::View::lab);
    application.rules_open = true;
    play.frames(1);
    const auto panel = evo::rule_panel(application, desktop, nullptr, evo::theme());
    REQUIRE(panel);
    const auto ends = [&](const auto &act) {
        play.input.move_to({640, 700});
        play.frames(1);
        application.set_documentary(true);
        act();
        play.frames(1);
        return !application.documentary();
    };
    CHECK_FALSE(ends([] {}));
    CHECK(ends([&] { play.input.move_to(panel->bounds.corner + Vec2{4, 4}).scroll(1); }));
    for (const auto rule : evo::live_rules) {
        const auto &slider = panel->slider(rule);
        const auto track = slider.at(0.9f);
        const bool speed = rule == LiveRule::speed;
        CAPTURE(static_cast<int>(rule));
        CHECK(ends([&] { play.input.move_to(track).click(); }) == !speed);
        const auto value = application.rule(rule);
        CHECK(ends([&] { play.input.move_to(track).click(); }) == !speed);
        CHECK(ends([&] { play.input.move_to(track).scroll(0.25f); }) == !speed);
        CHECK(ends([&] { play.input.move_to(track).scroll(-0.25f); }) == !speed);
        CHECK(application.rule(rule) == value);
        if (!application.rule_counts(rule))
            continue;
        application.change_rule(rule, evo::rule_at(rule, evo::rule_steps(rule) - 1));
        const auto most = application.rule(rule);
        CHECK(ends([&] { play.input.move_to(track).scroll(1); }) == !speed);
        CHECK(application.rule(rule) == most);
        CHECK(ends([&] { play.input.tap(Key::r); }) == !speed);
        CHECK(ends([&] { play.input.tap(Key::e); }) == !speed);
        CHECK(application.rule(rule) == most);
        CHECK(ends([&] { play.input.tap(Key::q); }) == !speed);
        CHECK(application.rule(rule) != most);
    }
}

TEST_CASE("the digits, which once picked a tool, are no keys of Evo and leave the film alone (#647, #694)") {
    Play play(open_world());
    auto &application = play.application();
    application.set_view(evo::View::lab);
    application.set_documentary(true);
    for (const auto key : {Key::one, Key::two, Key::three, Key::four, Key::five, Key::six}) {
        play.input.tap(key);
        play.frames(1);
        CHECK(application.documentary());
    }
    CHECK_FALSE(application.world().tally().touched());
}

TEST_CASE(
    "a press in the debug menu keeps the mode on, as SETTINGS does, and only its ZOOM row gives the camera "
    "back (#647)") {
    for (const bool finger : {false, true}) {
        CAPTURE(finger);
        Play play(open_world());
        auto &application = play.application();
        application.debug = true;
        play.frames(1);
        application.set_documentary(true);
        play.press(play.button("evo.settings.debug_button").center(), finger);
        CHECK(application.documentary());
        const auto press_row = [&](std::string_view card, float along) {
            const auto row = play.button(card);
            play.press({row.left() + row.size.x * along, row.center().y}, finger);
        };
        play.press(play.button("evo.menu.panel").corner + Vec2{6, 6}, finger);
        CHECK(application.documentary());
        const bool velocity = application.layers.velocity, food = application.overlays.food;
        for (const std::string_view card :
             {"evo.menu.running", "evo.menu.single_tick", "evo.menu.running", "evo.menu.ups", "evo.menu.fps",
              "evo.menu.layers", "evo.layer.velocity", "evo.menu.layers", "evo.menu.overlays",
              "evo.overlay.food", "evo.menu.overlays"}) {
            CAPTURE(card);
            press_row(card, 0.2f);
            CHECK(application.documentary());
        }
        CHECK(application.layers.velocity != velocity);
        CHECK(application.overlays.food != food);
        const auto ticks = application.world().ticks();
        press_row("evo.menu.restart", 0.2f);
        CHECK(application.world().ticks() < ticks);
        CHECK(application.documentary());
        const auto zoom = play.camera.pixels_per_unit;
        press_row("evo.menu.zoom", 0.95f);
        play.frames(1);
        CHECK_FALSE(application.documentary());
        CHECK(play.camera.pixels_per_unit != zoom);
    }
}

namespace {
struct Watched {
    explicit Watched(evo::World world, Vec2 viewport) : application(std::move(world)) {
        camera.viewport = viewport;
        application.advance(0, {}, camera);
        application.set_documentary(true);
    }
    const evo::Caption *next(const kinetra::SceneView &view = {}) {
        application.advance(0.1, {}, camera);
        documentary.follow(application, kinetra::SceneCamera{camera, view}, nullptr, evo::theme());
        return documentary.caption();
    }
    evo::Application application;
    kinetra::Camera2D camera;
    evo::DocumentaryView documentary;
};
}

TEST_CASE("the caption's line starts at the edge of its subject as it is seen, also in 2.5D and 3D (#647)") {
    for (const auto &view : {kinetra::SceneView{}, kinetra::angled_view, kinetra::perspective_view}) {
        CAPTURE(static_cast<int>(view.mode));
        Watched watched(open_world(), desktop);
        std::size_t shown = 0;
        float farthest = 0, nearest = 1000;
        for (int frame = 0; frame < 120; ++frame) {
            const auto *caption = watched.next(view);
            if (!caption)
                continue;
            ++shown;
            const auto subject = kinetra::SceneCamera{watched.camera, view}.screen(
                kinetra::at_height(watched.application.scene_place(), 0));
            REQUIRE(subject);
            const float away = kinetra::distance(caption->line.from, *subject);
            farthest = std::max(farthest, away);
            nearest = std::min(nearest, away);
        }
        CHECK(shown > 40);
        CHECK(nearest > 20);
        CHECK(farthest < 45);
    }
}

TEST_CASE("a story whose place is not on screen has no caption, and the caption is there again when it is "
          "(#647)") {
    Watched watched(open_world(), desktop);
    const evo::Caption *caption = nullptr;
    for (int frame = 0; frame < 100 && !caption; ++frame)
        caption = watched.next();
    REQUIRE(caption);
    const auto box = caption->box;
    auto elsewhere = watched.camera;
    elsewhere.position.y += 1000;
    const kinetra::SceneCamera eye{elsewhere, kinetra::perspective_view};
    REQUIRE_FALSE(eye.screen(kinetra::at_height(watched.application.scene_place(), 0)));
    watched.documentary.follow(watched.application, eye, nullptr, evo::theme());
    CHECK_FALSE(watched.documentary.caption());
    watched.documentary.follow(watched.application, kinetra::SceneCamera{watched.camera, {}}, nullptr,
                               evo::theme());
    REQUIRE(watched.documentary.caption());
    CHECK(watched.documentary.caption()->box == box);
}

TEST_CASE("names too long for a phone are cut with a point, the longest first, and stay whole on the desktop "
          "(#647)") {
    auto settings = evo::testing::bare(24, 1);
    settings.half_extents = {24, 16};
    settings.food_at_start = 60;
    settings.population_limit = 24;
    const evo::World world(settings, 3,
                           std::vector<evo::Founder>{{evo::testing::chaser(), 0},
                                                     {evo::testing::chaser(), 1, evo::Role::hunter}});
    auto scout = world;
    evo::Stories stories;
    std::optional<evo::Story> caught;
    for (int tick = 0; tick < 6000 && !caught; ++tick) {
        stories.observe(scout);
        for (const auto &story : stories.fresh())
            if (story.kind == StoryKind::caught && story.subject && !story.guessed)
                caught = story;
        scout.tick();
    }
    REQUIRE(caught);
    const std::string hunter = "Wilhelmina-of-the-meadow", prey = "Bartholomeus-the-Grazer";
    for (const auto viewport : {phone, desktop}) {
        CAPTURE(viewport.x);
        Watched watched(world, viewport);
        auto &application = watched.application;
        application.follow(*caught->subject);
        application.rename_selected(hunter);
        application.follow(*caught->other);
        REQUIRE(application.selected());
        application.rename_selected(prey);
        while (application.world().ticks() + 1 < caught->tick)
            application.advance(frame_seconds, {}, watched.camera);
        application.set_documentary(true);
        const evo::Caption *caption = nullptr;
        for (int frame = 0; frame < 60 && !caption; ++frame)
            caption = watched.next();
        REQUIRE(caption);
        REQUIRE(application.scene()->story.kind == StoryKind::caught);
        CHECK(caption->box.left() >= 0);
        CHECK(caption->box.right() <= viewport.x);
        const Lines cut{"Wilhelmina-of-the-m. catches Bartholomeus-the-Gra.,", "the first caught here."},
            whole{hunter + " catches " + prey + ",", "the first caught here."};
        CHECK(caption->lines == (viewport == phone ? cut : whole));
    }
}

TEST_CASE("a window at sixty pictures a second shows the scenes that a run without one lists (#647)") {
    evo::Application application(evo::testing::one_line());
    const auto list = evo::list_scenes(application, 40);
    REQUIRE(list.scenes.size() == 3);
    Play play(evo::testing::one_line(), phone);
    play.application().set_documentary(true);
    std::vector<evo::Scene> shown;
    for (int frame = 0; frame < 40 * 60; ++frame) {
        play.frames(1);
        const auto *scene = play.application().scene();
        if (scene && (shown.empty() || shown.back().story != scene->story))
            shown.push_back(*scene);
    }
    REQUIRE(shown.size() == list.scenes.size());
    for (std::size_t at = 0; at < shown.size(); ++at) {
        CHECK(shown[at].story == list.scenes[at].scene.story);
        CHECK(evo::caption_lines(shown[at]) == evo::caption_lines(list.scenes[at].scene));
    }
}

TEST_CASE(
    "the film of a scene shows the caption of the list from the event on, beside its subject, and moves "
    "nothing by itself (#647)") {
    evo::Application application(evo::testing::one_line());
    const auto list = evo::list_scenes(application, 25);
    REQUIRE(list.scenes.size() == 2);
    const auto &listed = list.scenes.back();
    Play play(evo::testing::one_line());
    evo::SceneFilm film(play.application(), listed);
    std::size_t before = 0, after = 0;
    constexpr int steps = 5;
    for (; !film.over(); film.step()) {
        if (play.application().world().ticks() % steps != 0)
            continue;
        const auto ticks = play.application().world().ticks();
        const auto shown = film.shown();
        film.aim(play.camera);
        const auto camera = play.camera;
        play.session->show(shown, play.camera);
        REQUIRE(play.application().world().ticks() == ticks);
        REQUIRE(play.camera.position == camera.position);
        const auto box = play.rect(caption_card);
        REQUIRE(box.has_value() == (ticks >= listed.scene.story.told_at));
        if (!box) {
            ++before;
            continue;
        }
        ++after;
        REQUIRE(kinetra::ui::Rect{{0, 0}, desktop}.contains(box->center()));
        REQUIRE_FALSE(box->contains(play.camera.world_to_screen(shown.place)));
        evo::DocumentaryView view;
        view.follow(play.application(), shown, kinetra::SceneCamera{play.camera, {}}, nullptr, evo::theme());
        REQUIRE(view.caption());
        REQUIRE(view.caption()->lines == evo::caption_lines(listed.scene));
    }
    CHECK(before == 4 * evo::SceneRun::steps_per_second / steps);
    CHECK(after == (listed.steps + steps - 1) / steps);
}

TEST_CASE("a film explains the squares and rocks that nobody uncovered as if they were, and uncovers none "
          "(#647)") {
    const auto on_land = [](const evo::Session &session) {
        std::vector<std::pair<std::string, Vec2>> found;
        for (const auto &entry : session.explained().entries())
            if (entry.card == "evo.object.square" || entry.card == "evo.object.rock")
                found.emplace_back(entry.card, session.explained().core(entry).front());
        return found;
    };
    kinetra::Camera2D far_away;
    far_away.viewport = desktop;
    far_away.pixels_per_unit = 8;
    far_away.position = {-700, 900};
    auto uncovered = evo::testing::one_line();
    uncovered.explore(evo::camera_view(far_away));
    Play covered(evo::testing::one_line()), whole(std::move(uncovered));
    const auto tiles = covered.application().world().open_terrain()->size();
    covered.session->show({}, far_away);
    whole.session->show({}, far_away);
    const auto shown = on_land(*covered.session);
    CHECK(shown == on_land(*whole.session));
    CHECK(std::ranges::count(shown, "evo.object.square", &std::pair<std::string, Vec2>::first) > 5);
    CHECK(std::ranges::count(shown, "evo.object.rock", &std::pair<std::string, Vec2>::first) > 5);
    CHECK(covered.application().world().open_terrain()->size() == tiles);
}
