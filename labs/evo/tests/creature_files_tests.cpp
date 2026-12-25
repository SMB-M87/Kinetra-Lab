#include "evo/application.h"
#include "evo/configuration.h"
#include "evo/graduates.h"
#include "evo/newcomer.h"
#include "evo/open_world.h"
#include "evo/presentation/creature_files.h"
#include "evo/presentation/hand_controls.h"
#include "evo/presentation/lab_view.h"
#include "evo/presentation/presentation.h"
#include "evo/presentation/session.h"
#include "evo/presentation/theme.h"

#include "kinetra_lab/guide.h"
#include "kinetra_lab/storage.h"
#include "kinetra_lab/testing/temporary_path.h"

#include <kinetra/runtime/settings_view.h>
#include <kinetra/view/synthetic_input.h>
#include <kinetra/view/ui/explain.h>
#include <kinetra/view/ui/touch_target.h>

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace {
namespace ui = kinetra::ui;
using State = kinetra_lab::TakenIn::State;
using kinetra::Vec2;

constexpr std::string_view keep_card = "evo.lab.keep", note_card = "evo.file.note",
                           let_in_card = "evo.settings.let_one_in";

struct FakePage final : kinetra_lab::PageFiles {
    std::vector<std::string> names, texts, media_types;
    std::vector<kinetra_lab::FileWanted> wanted;
    kinetra_lab::TakenIn pick;
    bool refuses{};

    bool download(std::string_view name, std::string_view bytes, std::string_view media_type) override {
        if (refuses)
            return false;
        names.emplace_back(name);
        texts.emplace_back(bytes);
        media_types.emplace_back(media_type);
        return true;
    }
    void choose(const kinetra_lab::FileWanted &asked) override {
        wanted.push_back(asked);
        pick = {};
    }
    kinetra_lab::TakenIn chosen() override { return pick; }
    void restart() override {}
};

std::vector<evo::Founder> line_founders() {
    return evo::graduate_founders(evo::stored_schools());
}

std::string file_of(std::string_view name) {
    const auto world = evo::stored_open_world();
    const auto &creatures = world.creatures();
    const auto grazer = std::ranges::find(creatures, evo::Role::grazer, &evo::Creature::role);
    REQUIRE(grazer != creatures.end());
    return evo::newcomer_text(name, *grazer);
}

class Files {
  public:
    explicit Files(const std::string &name) : folder_(kinetra_lab::testing::unique_temporary_path(name)) {
        std::filesystem::create_directories(folder_);
    }
    Files(const Files &) = delete;
    Files &operator=(const Files &) = delete;
    ~Files() {
        std::error_code ignored;
        std::filesystem::remove_all(folder_, ignored);
    }
    std::string written(std::string_view name, std::string_view bytes) const {
        const auto path = folder_ / name;
        std::ofstream(path, std::ios::binary) << bytes;
        return kinetra_lab::utf8_text(path.u8string());
    }

  private:
    std::filesystem::path folder_;
};

struct Play {
    explicit Play(bool open, Vec2 viewport = {1280, 800}) {
        auto guide = std::make_shared<kinetra_lab::GuideMemory>();
        guide->files = page;
        session = open ? evo::create_session(evo::stored_open_world(), guide, evo::stored_open_world_hunter())
                       : evo::create_session(7, line_founders(), evo::one_line_settings(), guide);
        camera.viewport = viewport;
        frames(2);
    }
    void frames(int count) {
        for (int done = 0; done < count; ++done)
            session->advance(1.0 / 60, input.next_frame(), camera);
    }
    evo::Application &application() { return session->application(); }
    std::optional<ui::Rect> rect(std::string_view card) const {
        for (const auto &entry : session->explained().entries())
            if (entry.card == card)
                return entry.rect;
        return std::nullopt;
    }
    void press(std::string_view card, bool by_finger = false) {
        const auto found = rect(card);
        REQUIRE_MESSAGE(found, "no " << card);
        if (by_finger)
            input.touch_tap(1, found->center());
        else
            input.move_to(found->center()).click();
        frames(2);
    }
    void press_let_in() {
        const auto row = rect(let_in_card);
        REQUIRE(row);
        const float scale = row->size.x / kinetra::SettingsOverlay::panel_width;
        input.move_to({row->left() + (kinetra::SettingsOverlay::action_left + 4) * scale, row->center().y})
            .click();
        frames(2);
    }
    void open_lab_on(std::uint32_t id) {
        application().set_view(evo::View::lab);
        application().lab_tab = evo::LabTab::goal;
        application().follow(id);
        frames(2);
    }
    void answer(State state, std::string name, std::string bytes = {}, std::string refusal = {}) {
        page->pick = {state, std::move(name), std::move(bytes), std::move(refusal)};
        frames(2);
    }
    bool explained() const { return ui::unexplained(session->explained(), session->cards()).empty(); }

    std::shared_ptr<FakePage> page{std::make_shared<FakePage>()};
    std::unique_ptr<evo::Session> session;
    kinetra::Camera2D camera;
    kinetra::SyntheticInput input;
};
}

TEST_CASE("KEEP in LAB hands out the selected creature under its line's name, by a click and a tap (#615)") {
    for (const Vec2 viewport : {Vec2{390, 844}, Vec2{1280, 800}}) {
        CAPTURE(viewport.x);
        Play play(false, viewport);
        const bool phone = viewport.x < 480;
        if (phone) {
            play.input.touch_tap(1, viewport / 2);
            play.frames(2);
        }
        CHECK_FALSE(play.rect(keep_card));
        play.open_lab_on(play.application().world().creatures().front().id);
        const auto expected =
            evo::newcomer_text(play.application().line_name(), *play.application().selected());
        const auto ticks = play.application().world().ticks();
        play.press(keep_card, phone);
        REQUIRE(play.page->texts.size() == 1);
        CHECK(play.page->texts.front() == expected);
        CHECK(play.page->names.front().starts_with("evo-"));
        CHECK(play.page->names.front().ends_with(".txt"));
        CHECK(play.page->media_types.front() == "text/plain");
        CHECK(evo::read_newcomer(play.page->texts.front()).name == play.application().line_name());
        const auto note = play.rect(note_card);
        REQUIRE(note);
        CHECK(note->left() >= 0);
        CHECK(note->right() <= viewport.x);
        CHECK(note->bottom() <= viewport.y);
        CHECK(play.explained());
        CHECK_MESSAGE(play.application().world().ticks() > ticks, "keeping a creature stops nothing");
        CHECK(play.application().selected());
    }
}

TEST_CASE("the note of a kept creature goes by itself or by the next press, and tells a refusal (#615)") {
    Play play(false);
    play.open_lab_on(play.application().world().creatures().front().id);
    play.press(keep_card);
    CHECK(play.rect(note_card));
    play.frames(static_cast<int>(evo::file_note_seconds * 60));
    CHECK_FALSE(play.rect(note_card));
    play.page->refuses = true;
    play.press(keep_card);
    CHECK(play.rect(note_card));
    CHECK(play.page->texts.size() == 1);
    evo::CreatureFiles files(play.page);
    files.keep(play.application());
    CHECK(files.note() == "This browser refused the download.");
    play.frames(40);
    play.input.move_to({640, 700}).click();
    play.frames(2);
    CHECK_FALSE(play.rect(note_card));
}

TEST_CASE("the three buttons of a creature fit its panel, and a hunter has no KEEP (#615)") {
    for (const Vec2 viewport : {Vec2{360, 800}, Vec2{390, 844}, Vec2{844, 390}, Vec2{1280, 800}})
        for (const bool by_touch : {false, true}) {
            CAPTURE(viewport.x);
            CAPTURE(by_touch);
            evo::Application application(evo::stored_open_world());
            application.give_hunter_founder(evo::stored_open_world_hunter());
            application.set_view(evo::View::lab);
            application.lab_tab = evo::LabTab::goal;
            const auto &creatures = application.world().creatures();
            const auto grazer = std::ranges::find(creatures, evo::Role::grazer, &evo::Creature::role);
            REQUIRE(grazer != creatures.end());
            application.follow(grazer->id);
            auto controls = evo::touch_controls();
            controls.set_lab(true);
            if (by_touch) {
                evo::PlayActions touched;
                touched.device = kinetra::Device::touch;
                touched.read = true;
                controls.read(kinetra::SyntheticInput{}.next_frame(), evo::bindings(), touched, viewport);
            }
            const auto panel = evo::lab_panel(application, viewport, &controls, evo::theme());
            if (!panel)
                continue;
            REQUIRE(panel->keep);
            const std::array row{*panel->follow, *panel->rename, *panel->keep};
            for (std::size_t index = 0; index < row.size(); ++index) {
                CHECK(row[index].left() >= panel->bounds.left());
                CHECK(row[index].right() <= panel->bounds.right());
                if (index > 0)
                    CHECK(row[index].left() > row[index - 1].right());
                CHECK(ui::touch_hit(row, row[index].center(), kinetra::min_touch_target) == index);
            }
            const auto press =
                evo::press_lab(application, panel->keep->center(), 1, viewport, &controls, evo::theme());
            CHECK(press.keep);
            CHECK_FALSE(press.rename);
            CHECK_FALSE(press.tab);
            application.touch(evo::HandTool::hunters, grazer->position + Vec2{2, 0});
            const auto &pack = application.world().creatures();
            const auto hunter = std::ranges::find(pack, evo::Role::hunter, &evo::Creature::role);
            REQUIRE(hunter != pack.end());
            application.follow(hunter->id);
            const auto hunted = evo::lab_panel(application, viewport, &controls, evo::theme());
            REQUIRE(hunted);
            CHECK(hunted->rename);
            CHECK_FALSE(hunted->keep);
        }
}

TEST_CASE("the panel names a sent line: its bearer by its name, the others as of the line (#615)") {
    auto world = evo::stored_open_world();
    world.admit_line(line_founders().front(), "YARA");
    const auto first = world.arrivals()[0]->first;
    Play play(true);
    evo::Application application(std::move(world));
    application.set_view(evo::View::lab);
    const auto title = [&](std::uint32_t id) {
        application.follow(id);
        REQUIRE(application.selected());
        return evo::lab_panel_title(application, *application.selected(), 1000);
    };
    CHECK(title(first).starts_with("YARA  GEN "));
    CHECK(title(first + 1).starts_with("YARA'S LINE  GEN "));
    application.rename_selected("Bo");
    CHECK(title(first + 1).starts_with("Bo  GEN "));
    const auto &creatures = application.world().creatures();
    const auto own = std::ranges::find(creatures, evo::Role::grazer, &evo::Creature::role);
    CHECK(title(own->id).starts_with("GRAZER " + std::to_string(own->id) + "  GEN "));
}

TEST_CASE("LET ONE IN stands in the open world's settings alone, and its file walks in at once (#615)") {
    for (const Vec2 viewport : {Vec2{390, 844}, Vec2{1280, 800}}) {
        CAPTURE(viewport.x);
        Play line(false, viewport);
        line.input.tap(kinetra::Key::control);
        line.frames(2);
        CHECK(line.rect("evo.settings.sound"));
        CHECK_FALSE(line.rect(let_in_card));

        Play play(true, viewport);
        CHECK_FALSE(play.rect(let_in_card));
        play.input.tap(kinetra::Key::control);
        play.frames(2);
        play.press_let_in();
        REQUIRE(play.page->wanted.size() == 1);
        CHECK(play.page->wanted.front().limit == evo::newcomer_text_limit);
        CHECK(play.page->wanted.front().kinds.back().extensions.empty());
        const auto ticks = play.application().world().ticks();
        play.answer(State::waiting, {});
        CHECK_MESSAGE(play.application().world().ticks() == ticks, "the world waits under its settings");
        play.answer(State::chosen, "evo-yara.txt", file_of("YARA"));
        const auto &world = play.application().world();
        REQUIRE(world.arrivals()[0]);
        CHECK(world.arrivals()[0]->name == "YARA");
        CHECK(world.tally().newcomers == evo::newcomer_count);
        CHECK(play.application().selected_name() == "YARA");
        CHECK(play.camera.pixels_per_unit == evo::Application::line_zoom);
        CHECK_FALSE(play.rect(let_in_card));
        CHECK_FALSE(play.rect(note_card));
        play.frames(60);
        CHECK(world.ticks() > ticks + 50);
        CHECK_MESSAGE(play.application().newcomers().size() == 1, "one answer lets one line in");
        CHECK(play.explained());
    }
}

TEST_CASE("a file that is refused shows its reason, and a choice put away changes nothing (#615)") {
    Play play(true);
    play.input.tap(kinetra::Key::control);
    play.frames(2);
    const auto before = play.application().world().fingerprint();
    play.press_let_in();
    play.answer(State::cancelled, {});
    CHECK_FALSE(play.rect(note_card));
    play.press_let_in();
    play.answer(State::chosen, "notes.txt", "Dear diary");
    CHECK(play.rect(note_card));
    CHECK(play.explained());
    play.press_let_in();
    play.answer(State::too_large, "film.txt", {}, "film.txt is larger than 4096 bytes.");
    CHECK(play.rect(note_card));
    CHECK(play.application().world().fingerprint() == before);
    CHECK(play.application().newcomers().empty());

    evo::CreatureFiles files(play.page);
    files.ask();
    play.page->pick = {State::chosen, "notes.txt", "Dear diary", {}};
    CHECK_FALSE(files.take({}, play.application()));
    CHECK(files.note() ==
          "This creature cannot walk in: this holds no creature code, which starts with EVO.");
    files.ask();
    play.page->pick = {State::too_large, "film.txt", {}, "film.txt is larger than 4096 bytes."};
    CHECK_FALSE(files.take({}, play.application()));
    CHECK(files.note() == "film.txt is larger than 4096 bytes.");
}

TEST_CASE("a creature's file dropped on the window walks into the open world, and not into a run (#615)") {
    namespace fs = std::filesystem;
    const fs::path folder = kinetra_lab::testing::unique_temporary_path("evo-creature-files");
    fs::create_directories(folder);
    const auto written = [&](std::string_view name, std::string_view bytes) {
        const auto path = folder / name;
        std::ofstream(path, std::ios::binary) << bytes;
        return kinetra_lab::utf8_text(path.u8string());
    };
    const auto yara = written("evo-yara.txt", file_of("YARA"));
    const auto zed = written("zed.evo", file_of("Zed"));
    const auto large = written("large.txt", std::string(evo::newcomer_text_limit + 1, 'E'));
    Play play(true);
    play.input.drop(yara).drop(zed).drop(large);
    play.frames(1);
    const auto &world = play.application().world();
    REQUIRE(world.arrivals()[0]);
    REQUIRE(world.arrivals()[1]);
    CHECK(world.arrivals()[0]->name == "YARA");
    CHECK(world.arrivals()[1]->name == "Zed");
    CHECK_FALSE(world.arrivals()[2]);
    CHECK_MESSAGE(play.rect(note_card), "the large file is refused by name");

    Play line(false);
    line.input.drop(yara);
    line.frames(1);
    CHECK(line.application().one_line());
    CHECK(line.application().world().tally().newcomers == 0);
    CHECK(line.rect(note_card));
    std::error_code ignored;
    fs::remove_all(folder, ignored);
}

TEST_CASE("of five files dropped at once four walk in, in their order, and the fifth is refused by name "
          "(#615)") {
    const Files folder("evo-five-files");
    const std::vector<std::string> names{"Ann", "Bo", "Cy", "Di", "Ed"};
    Play play(true);
    evo::CreatureFiles files(play.page);
    kinetra::Input input;
    for (const auto &name : names)
        input.dropped.push_back(folder.written(name + ".txt", file_of(name)));
    CHECK(files.take(input, play.application()));
    const auto &arrivals = play.application().world().arrivals();
    for (std::size_t line = 0; line < evo::newcomer_lines; ++line) {
        REQUIRE(arrivals[line]);
        CHECK(arrivals[line]->name == names[line]);
    }
    CHECK(files.note() == "Ed cannot walk in: this world has no tribe left for another line.");
    CHECK(play.application().selected_name() == "Di");
}

TEST_CASE("a file that walks in later takes the note of an earlier refusal away (#615)") {
    const Files folder("evo-second-try");
    Play play(true);
    play.input.drop(folder.written("wrong.txt", "Dear diary"));
    play.frames(30);
    REQUIRE(play.rect(note_card));
    play.input.drop(folder.written("yara.txt", file_of("Yara")));
    play.frames(2);
    REQUIRE(play.application().world().arrivals()[0]);
    CHECK_MESSAGE(!play.rect(note_card), "NOT LET IN stands over a line that walked in");
}

TEST_CASE("a file dropped on the card of a line's end walks in, and KEEP WATCHING goes on with it (#615)") {
    const Files folder("evo-file-on-card");
    evo::WorldSettings brief;
    brief.lifespan = 5;
    auto first = evo::read_newcomer(file_of("Yara"));
    first.founder.brain = evo::Brain(evo::BrainKind::reflex,
                                     std::vector<float>(evo::gene_count_of(evo::BrainKind::reflex), 0.f));
    Play play(true);
    auto &application = play.application();
    application.send_to(evo::stored_open_world(brief), std::nullopt, first);
    application.ups = 1200;
    for (int frame = 0; frame < 3000 && !play.session->end_screen(); ++frame)
        play.frames(1);
    application.ups = evo::Application::real_time_ups;
    REQUIRE(play.session->end_screen());
    const auto ended = application.world().ticks();
    play.input.drop(folder.written("diary.txt", "Dear diary"));
    play.frames(2);
    CHECK_MESSAGE(play.rect(note_card), "the reason shows over the card");
    CHECK(play.explained());
    play.input.drop(folder.written("zed.txt", file_of("Zed")));
    play.frames(40);
    REQUIRE(play.session->end_screen());
    CHECK(play.session->end_screen()->title == "YARA'S LINE DIED OUT");
    CHECK(application.world().ticks() == ended);
    REQUIRE(application.world().arrivals()[1]);
    CHECK(application.world().arrivals()[1]->tick == ended);
    CHECK(application.selected_name() == "Zed");
    play.input.tap(kinetra::Key::space);
    play.frames(40);
    CHECK_FALSE(play.session->end_screen());
    CHECK(application.world().ticks() > ended + 30);
    REQUIRE(application.newcomers().size() == 2);
    CHECK(application.newcomers()[1].living == evo::newcomer_count);
}

TEST_CASE("without a file window LET ONE IN says to drop the file on this one (#615)") {
    evo::Application application(evo::stored_open_world());
    evo::CreatureFiles files;
    files.ask();
    CHECK(files.note() == "Drop the creature's file on this window.");
    CHECK_FALSE(files.take({}, application));
}

TEST_CASE("a file that walks in leaves the refusal of one dropped with it, and the note of a kept creature "
          "(#615)") {
    const Files folder("evo-mixed-files");
    Play play(true);
    evo::CreatureFiles files(play.page);
    kinetra::Input mixed, good;
    mixed.dropped = {folder.written("wrong.txt", "Dear diary"), folder.written("ann.txt", file_of("Ann"))};
    good.dropped = {folder.written("bo.txt", file_of("Bo"))};
    CHECK(files.take(mixed, play.application()));
    CHECK(files.note() ==
          "This creature cannot walk in: this holds no creature code, which starts with EVO.");
    CHECK(files.take(good, play.application()));
    CHECK(files.note().empty());
    files.keep(play.application());
    const auto kept = files.note();
    REQUIRE_FALSE(kept.empty());
    good.dropped = {folder.written("cy.txt", file_of("Cy"))};
    CHECK(files.take(good, play.application()));
    CHECK(files.note() == kept);
}

TEST_CASE("a dropped folder and a file that is gone are refused by name and change nothing (#615)") {
    const Files folder("evo-no-file");
    Play play(true);
    const auto before = play.application().world().fingerprint();
    evo::CreatureFiles files(play.page);
    const auto beside = std::filesystem::path(folder.written("ann.txt", file_of("Ann"))).parent_path();
    std::filesystem::create_directories(beside / "album");
    for (const std::string name : {"album", "gone.txt"}) {
        kinetra::Input input;
        input.dropped = {kinetra_lab::utf8_text((beside / name).u8string())};
        CHECK_FALSE(files.take(input, play.application()));
        CHECK(files.note() == "Could not read " + name + ".");
    }
    CHECK(play.application().world().fingerprint() == before);
}

TEST_CASE("after an earlier refusal, a file that walks in still leaves the refusal of one dropped with it "
          "(#615)") {
    const Files folder("evo-mixed-after-refusal");
    Play play(true);
    evo::CreatureFiles files(play.page);
    kinetra::Input wrong, mixed;
    wrong.dropped = {folder.written("large.txt", std::string(evo::newcomer_text_limit + 1, 'E'))};
    mixed.dropped = {folder.written("diary.txt", "Dear diary"), folder.written("ann.txt", file_of("Ann"))};
    CHECK_FALSE(files.take(wrong, play.application()));
    CHECK(files.note() == "large.txt is larger than 4096 bytes.");
    CHECK(files.take(mixed, play.application()));
    CHECK(files.note() ==
          "This creature cannot walk in: this holds no creature code, which starts with EVO.");
}
