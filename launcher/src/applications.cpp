#include "launcher/applications.h"
#include "demo/presentation/scene_file.h"
#include "demo/presentation/session.h"
#include "demo/presentation/theme.h"
#include "demo/world/scene_layout.h"
#include "demo/zoom.h"
#include "dotio/application.h"
#include "dotio/presentation/session.h"
#include "dotio/presentation/theme.h"
#include "dotio/zoom.h"
#include "evo/configuration.h"
#include "evo/graduates.h"
#include "evo/open_world.h"
#include "evo/presentation/session.h"
#include "evo/presentation/theme.h"
#include "evo/school/founders.h"
#include "i4sim/presentation/session.h"
#include "i4sim/presentation/theme.h"
#include "kinetra_lab/scene_file.h"
#include "kinetra_lab/session.h"
#include "kinetra_lab/storage.h"
#include "launcher/my_data.h"
#include "launcher/notice.h"
#include "launcher/school_wait.h"
#include "launcher/stills.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace launcher {
namespace {
/// Starts every application from the world origin at its own initial zoom.
void reset(kinetra::Camera2D &camera, float zoom) {
    camera.position = {};
    camera.pixels_per_unit = zoom;
}

/// One of Evo's configurations: a habitat, or the world of the release.
struct EvoStart {
    const char *label;
    evo::Habitat habitat;
    bool hunters;
    bool tools{};
    bool settling{};
    /// The world of the release: the stored open world, which the graduates of the stored
    /// schools founded on the open world's own seed, whatever the launcher's.
    bool release{};
    /// The release film's settling run, on evo_settlers_seed whatever the launcher's seed.
    bool film{};
    /// One line (evo::one_line_settings()): one graduate of the stored schools founds it, so
    /// it starts without a school, and the hand has no hunters.
    bool line{};
};
/// Indexed by EvoHabitat.
constexpr EvoStart evo_starts[]{{"MEADOW", evo::Habitat::meadow, false},
                                {"MEADOW WITH HUNTERS", evo::Habitat::meadow, true},
                                {"MAZE", evo::Habitat::maze, false},
                                {"MAZE WITH HUNTERS", evo::Habitat::maze, true},
                                {"RIFT", evo::Habitat::rift, false},
                                {"RIFT WITH TOOLS", evo::Habitat::rift, false, true},
                                {"MEADOW WITH CAMPS", evo::Habitat::meadow, true, false, true},
                                {"OPEN WORLD", evo::Habitat::open, false, false, true, true},
                                {"SETTLERS", evo::Habitat::meadow, false, false, true, false, true},
                                {"ONE LINE", evo::Habitat::meadow, false, false, true, false, false, true}};
static_assert(std::size(evo_starts) == evo_habitat_count);
// The launcher's rows are Evo's configurations, which name the window and its card.
static_assert(evo::configurations.size() == evo_habitat_count);
static_assert(static_cast<std::size_t>(evo::Configuration::open_world) ==
              static_cast<std::size_t>(EvoHabitat::open_world));
static_assert(static_cast<std::size_t>(evo::Configuration::meadow_with_camps) ==
              static_cast<std::size_t>(EvoHabitat::meadow_with_camps));
static_assert(static_cast<std::size_t>(evo::Configuration::settlers) ==
              static_cast<std::size_t>(EvoHabitat::settlers));
static_assert(static_cast<std::size_t>(evo::Configuration::one_line) ==
              static_cast<std::size_t>(EvoHabitat::one_line));

/// What the settlers' row adds to their card: that it is the film's run, and what to watch for.
// Measured with `kinetra_evo --seed 1 --settle --seconds 1800` on 2026-12-11: fire at 224 s, a
// kiln at 974 s, an engine at 1126 s and, since a mine keeps no metal back (#806), a mine at 1344 s.
constexpr const char *settlers_film =
    "Seed 1, the run of the release film, whatever the launcher's seed. Watch for a tribe's first "
    "fire at about minute 4, a kiln at about minute 16, an engine by minute 19 and a mine by minute 23; "
    "raise UPS in the debug menu (Shift+Ctrl) to get there sooner.";

/// The text of the preview card of Evo's world `habitat`: the world's explain card, what it is,
/// why, and what to try, as its card says it in the world (evo::configuration_explain_card()).
std::string evo_world_text(std::size_t habitat) {
    const auto card = evo::configuration_explain_card(static_cast<evo::Configuration>(habitat));
    auto text = card.what + "\n" + card.why + "\nTry: " + card.try_this;
    if (evo_starts[habitat].film)
        text += std::string("\n") + settlers_film;
    return text;
}

/// Evo's founders once they went to school: they follow from the seed alone, and the schools
/// take seconds, so the registration keeps them for its later starts.
struct EvoFounders {
    std::vector<evo::Founder> grazers;
    std::optional<evo::Founder> hunter;
};

/// An Evo session in the world of row `index` for `seed` (the settlers take their own), with
/// the founders that `kept` holds for that seed or that go to school now, and the launcher's
/// explain guide memory for Evo. The hunters' pupil of the seed is the hand's hunter founder
/// in every habitat (HUNTERS), and a founder of the world only in one with hunters.
std::unique_ptr<kinetra::Session> start_evo(std::uint32_t seed, std::size_t index,
                                            const std::shared_ptr<std::map<std::uint32_t, EvoFounders>> &kept,
                                            const std::shared_ptr<kinetra_lab::GuideMemory> &guide) {
    namespace school = evo::school;
    if (index >= std::size(evo_starts))
        throw std::out_of_range("Evo has no habitat " + std::to_string(index));
    const auto &start = evo_starts[index];
    evo::WorldSettings settings;
    settings.habitat = start.habitat;
    settings.tools = start.tools;
    settings.settling = start.settling;
    settings.experience_rate = start.tools ? evo::experience_learning_rate : 0.f;
    // The world of the release is compiled in, so it starts without a school and goes on
    // from where the release stored it; its hand releases the hunter stored with it (#910).
    if (start.release)
        return evo::create_session(evo::stored_open_world(settings), guide, evo::stored_open_world_hunter());
    // One line is founded by the first graduate of the stored schools, compiled in, so it
    // starts at once, on the web too; its hand has no hunter founder, so HUNTERS is dimmed.
    if (start.line)
        return evo::create_session(seed, evo::graduate_founders(evo::stored_schools()),
                                   evo::one_line_settings(), guide, std::nullopt);
    // A habitat founded here moves as the program's founded worlds do (#713); the stored world
    // above keeps the movement it was stored with.
    settings.movement = evo::default_movement;
    if (start.film)
        seed = evo_settlers_seed;
    auto &founded = (*kept)[seed];
    const bool grazers = founded.grazers.empty();
    // Every habitat's hand releases hunters (HUNTERS), so the hunters' pupil goes to school for
    // a world without hunters too; only a world with hunters makes it a founder of the world.
    const bool hunter = !founded.hunter;
    if (start.hunters)
        settings.hunters = school::default_hunters;
    // The world from the founders `kept` holds, once they all went to school.
    const auto found = [seed, settings, guide, hunters = start.hunters, &founded]() {
        auto founders = founded.grazers;
        if (hunters)
            founders.push_back(*founded.hunter);
        return evo::create_session(seed, std::move(founders), settings, guide, founded.hunter);
    };
    if (!grazers && !hunter)
        return found();
    // The schools take seconds: they run on a thread while the window shows the wait, and
    // their founders follow from the seed alone, whatever the thread's pace.
    // A grazer pupil per school of Schools::all, and the hunters' one.
    const std::size_t pupils = (grazers ? 3U : 0U) + (hunter ? 1U : 0U);
    auto job = [seed, grazers, hunter](const school::Graduated &graduated) {
        std::vector<evo::Founder> founders;
        if (grazers)
            founders = school::grazer_founders(seed, school::Schools::all, graduated);
        if (hunter)
            founders.push_back(school::hunter_founder(seed, school::HunterSchool::demo, graduated));
        return founders;
    };
    return std::make_unique<SchoolWait>(
        std::move(job), pupils, "Demo, Dotio and i4sim teach them.",
        // The map stays while the wait does, whatever the registration's life.
        [grazers, hunter, kept, &founded, found](std::vector<evo::Founder> founders) {
            if (hunter) {
                founded.hunter = std::move(founders.back());
                founders.pop_back();
            }
            if (grazers)
                founded.grazers = std::move(founders);
            return found();
        });
}
/// Evo's configuration page: a card per world, in evo_cards' order.
std::vector<kinetra::LaunchEntry> evo_entries() {
    std::vector<kinetra::LaunchEntry> cards;
    for (const auto habitat : evo_cards) {
        const auto index = static_cast<std::size_t>(habitat);
        cards.push_back({.configuration = index, .text = evo_world_text(index)});
    }
    return cards;
}
/// Demo's configuration page: a card per scene, those that each show one thing of the engine
/// from Gravity on, then Terrain's streamed sandbox.
std::vector<kinetra::LaunchEntry> demo_entries() {
    std::vector<kinetra::LaunchEntry> cards, terrain;
    for (std::size_t scene = 0; scene < demo::scenario_labels().size(); ++scene)
        (demo::scenario_at(scene) == demo::Scenario::terrain ? terrain : cards)
            .push_back({.configuration = scene,
                        .text = std::string(demo::scenario_summary(demo::scenario_at(scene)))});
    cards.insert(cards.end(), terrain.begin(), terrain.end());
    return cards;
}
/// Demo's segment of the store: its scene files are `demo/scenes/<slug>.json`.
constexpr std::string_view demo_lab = demo::scene_lab;

/// What a configuration of Demo past its built-ins starts (#502).
struct SceneStart {
    enum class Kind {
        /// A person's scene file, read again from the store when it starts.
        mine,
        /// SAVE AS FILE of a built-in: writes it into the store and says where.
        save,
        /// The scene file of the options (`kinetra --scene FILE`).
        file,
    } kind{};
    /// `mine`: the scene's store entry.
    std::string entry{};
    /// `save`: the built-in configuration it writes, and its label.
    std::size_t builtin{};
    std::string label{};
};

/// A built-in that SAVE AS FILE can write: its configuration and label.
struct Saveable {
    std::size_t configuration{};
    std::string label, summary;
};

/// A person's scene the run has listed, in the order it first listed them: its configuration
/// keeps its index for the whole run, so a refresh only appends (ApplicationRegistration::refresh).
struct KnownScene {
    /// The scene's store entry, and the name of its configuration as last listed.
    std::string entry, name;
};

/// A lab's configurations past its built-ins, and the rows that list them on its page.
struct SceneRows {
    /// Names of the configurations past the built-ins, and what each starts, in step.
    std::vector<std::string> configurations;
    std::vector<SceneStart> starts;
    /// MY SCENES (a page of the person's scenes, or a row that informs when there are none) and
    /// SAVE AS FILE (a page of the built-ins).
    kinetra::LaunchEntry mine, save;
};

/// `text` in capitals (ASCII letters), as every row of the launcher is.
std::string capitals(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](char letter) {
        return letter >= 'a' && letter <= 'z' ? static_cast<char>(letter - 'a' + 'A') : letter;
    });
    return text;
}

/// The lines of `problems`, at most listed_problems, then how many more there are.
std::string problem_lines(const std::vector<kinetra_lab::SceneProblem> &problems) {
    std::string text;
    const auto shown = std::min(problems.size(), listed_problems);
    for (std::size_t problem = 0; problem < shown; ++problem)
        text += "\n" + kinetra_lab::describe(problems[problem]);
    if (problems.size() > shown)
        text += "\nand " + std::to_string(problems.size() - shown) + " more";
    return text;
}

/// The rows of `scenes`, a person's scene files of lab `lab` in `store` as listed now, and SAVE AS
/// FILE of `saveable`, for a lab whose first `builtins` configurations are its built-ins. The
/// configurations after them never move during a run (#919): the scene file of the options, named
/// `file_name`, when there is one; one per SAVE AS FILE row; then one per scene of `known`, which
/// gains the scenes listed for the first time at its end; MY SCENES's cards follow `known`'s order. A
/// scene listed before and gone now keeps its configuration, which says it no longer exists, and a
/// card in its place that says so. A non-empty `unlisted` is why
/// the store could not list the scenes, which MY SCENES then says; without `saveable` (the web
/// build) MY SCENES names IMPORT as the way a scene comes in.
SceneRows scene_rows(const kinetra_lab::Store &store, std::string_view lab,
                     const std::vector<kinetra_lab::UserScene> &scenes, const std::string &unlisted,
                     std::size_t builtins, const std::vector<Saveable> &saveable,
                     const std::optional<std::string> &file_name, std::vector<KnownScene> &known) {
    SceneRows rows;
    if (file_name) {
        rows.configurations.push_back(capitals(*file_name));
        rows.starts.push_back({.kind = SceneStart::Kind::file});
    }
    const auto folder = scene_place(store, std::string(lab) + "/scenes");
    rows.save.name = save_as_file_row;
    rows.save.text = "Opens the built-ins to write one as a scene file in " + folder +
                     ", to change in a text editor; it never writes over a file.";
    for (const auto &builtin : saveable) {
        rows.save.entries.push_back(
            {.name = builtin.label,
             .configuration = builtins + rows.starts.size(),
             .text = "Writes " + builtin.label + " as a scene file in " + folder +
                     ", named after it, with a number added when that name is taken. " + builtin.summary});
        rows.configurations.push_back(save_as_file_row + std::string(" ") + builtin.label);
        rows.starts.push_back(
            {.kind = SceneStart::Kind::save, .builtin = builtin.configuration, .label = builtin.label});
    }
    // A scene keeps the configuration and the card place it got when first listed; a new one goes
    // at the end, so the menu's focus, which follows a configuration and a card's place, stays on
    // the scene it was on.
    for (const auto &scene : scenes) {
        auto found = std::ranges::find(known, scene.entry, &KnownScene::entry);
        if (found == known.end())
            found = known.insert(known.end(), {scene.entry, {}});
        found->name = capitals(scene.name);
    }
    const auto first_scene = builtins + rows.starts.size();
    for (const auto &scene : known) {
        rows.configurations.push_back(scene.name);
        rows.starts.push_back({.kind = SceneStart::Kind::mine, .entry = scene.entry});
    }
    std::size_t broken = 0;
    // A store that cannot list shows no cards: MY SCENES says why instead.
    for (std::size_t index = 0; unlisted.empty() && index < known.size(); ++index) {
        const auto scene = std::ranges::find(scenes, known[index].entry, &kinetra_lab::UserScene::entry);
        // Gone from the store: a card that says so keeps its place, so the cards after it never
        // move under the menu's focus.
        if (scene == scenes.end()) {
            rows.mine.entries.push_back(
                {.name = known[index].name,
                 .text = "This scene file no longer exists: " + scene_place(store, known[index].entry) +
                         ". The launcher lists it here until it starts again."});
            continue;
        }
        const auto place = "\nFile: " + scene_place(store, scene->entry);
        if (!scene->problems.empty()) {
            ++broken;
            // Listed but not started: a row that informs, with the file's problems.
            rows.mine.entries.push_back({.name = known[index].name,
                                         .text = "Cannot start: fix the file, then open " +
                                                 std::string(my_scenes_row) + " again." + place +
                                                 problem_lines(scene->problems)});
            continue;
        }
        rows.mine.entries.push_back(
            {.configuration = first_scene + index,
             .text = (scene->summary.empty() ? std::string("Your scene.") : scene->summary) + place});
    }
    rows.mine.name = my_scenes_row;
    if (!unlisted.empty())
        rows.mine.text = "Cannot list your scene files in " + folder + ": " + unlisted;
    else if (scenes.empty())
        rows.mine.text = "No scene files yet in " + folder + ". " +
                         (saveable.empty() ? std::string("IMPORT under MY DATA in the settings panel takes "
                                                         "one in; it is listed here at once.")
                                           : std::string("SAVE AS FILE writes a built-in as one, to change "
                                                         "in a text editor; it is listed here at once.")) +
                         " A file of your own is listed when its name has only lowercase letters, digits, "
                         "'.', '_' and '-', and ends in .json.";
    else
        rows.mine.text = "Opens your scene files in " + folder + ": " + std::to_string(scenes.size()) +
                         (broken == 0 ? std::string() : ", " + std::to_string(broken) + " with problems") +
                         ".";
    return rows;
}

/// Writes the scene file `text(name)` of built-in `label` into `store` under a free entry of
/// lab `lab`, and says where; or that the store had no room. `window` titles the notice.
std::unique_ptr<kinetra::Session> save_scene(kinetra_lab::Store &store, std::string_view lab,
                                             const std::string &label,
                                             const std::function<std::string(const std::string &)> &text,
                                             const std::string &window) {
    // A data folder that cannot be read or written throws: a notice says so, and the launcher
    // goes on.
    std::string name, entry;
    try {
        std::tie(name, entry) = free_scene_entry(store, lab, label);
        if (!store.write(entry, text(name)))
            return std::make_unique<Notice>("NOT SAVED",
                                            "There is no room to write " + label + " as " +
                                                scene_place(store, entry) + "; nothing changed.",
                                            window);
    } catch (const std::runtime_error &error) {
        return std::make_unique<Notice>("NOT SAVED", label + " could not be written: " + error.what(),
                                        window);
    }
    return std::make_unique<Notice>("SAVED AS FILE",
                                    label + " is now the scene file\n" + scene_place(store, entry) +
                                        "\nChange it in a text editor. " + std::string(my_scenes_row) +
                                        " lists it, and shows the problems of a file that has them.",
                                    window);
}

/// Reads entry `entry` of `store` into `text`; or, when it no longer exists or cannot be read,
/// returns the notice that says so, titled `window`.
std::unique_ptr<kinetra::Session> read_scene_text(const kinetra_lab::Store &store, const std::string &entry,
                                                  std::string &text, const std::string &window) {
    std::optional<std::string> read;
    try {
        read = store.read(entry);
    } catch (const std::runtime_error &error) {
        return std::make_unique<Notice>(
            "CANNOT START",
            "The scene file " + scene_place(store, entry) + " could not be read: " + error.what(), window);
    }
    if (!read)
        return std::make_unique<Notice>(
            "CANNOT START", "The scene file " + scene_place(store, entry) + " no longer exists.", window);
    text = std::move(*read);
    return nullptr;
}

/// A person's scenes of lab `lab` in `store` (kinetra_lab::user_scenes()); none, with why in
/// `unlisted`, when the store cannot list its entries.
std::vector<kinetra_lab::UserScene>
listed_scenes(const kinetra_lab::Store &store, std::string_view lab, std::string_view format,
              const std::vector<kinetra_lab::Document::Migration> &migrations,
              const kinetra_lab::SceneCheck &check, std::string &unlisted) {
    try {
        return kinetra_lab::user_scenes(store, lab, format, migrations, check);
    } catch (const std::runtime_error &error) {
        unlisted = error.what();
        return {};
    }
}

/// What a person's scene file that no longer reads well says when its row is confirmed.
std::unique_ptr<kinetra::Session> cannot_start(const kinetra_lab::Store &store, const std::string &entry,
                                               const std::vector<kinetra_lab::SceneProblem> &problems,
                                               const std::string &window) {
    return std::make_unique<Notice>("CANNOT START",
                                    "The scene file " + scene_place(store, entry) + " changed since " +
                                        std::string(my_scenes_row) + " listed it:" + problem_lines(problems),
                                    window);
}

/// Gives each card of `entries` that starts a configuration of `choice` the still of that
/// configuration in lab `lab` (launcher/stills.h), pages' cards included; a card without a
/// still keeps an empty picture slot.
void attach_stills(const kinetra::LaunchChoice &choice, std::string_view lab,
                   std::vector<kinetra::LaunchEntry> &entries) {
    for (auto &entry : entries) {
        if (entry.configuration)
            entry.preview = still(still_name(lab, choice.configurations.at(*entry.configuration)));
        attach_stills(choice, lab, entry.entries);
    }
}

/// Gives `choice` its stills: the card on the application list that of its configuration
/// `label`, and the cards of its pages theirs (attach_stills() above).
void attach_stills(kinetra::LaunchChoice &choice, std::string_view lab, std::string_view label) {
    choice.preview = still(still_name(lab, label));
    attach_stills(choice, lab, choice.entries);
}

/// Dotio's configuration page: a row per difficulty that starts it and says in a line what it
/// leads to.
std::vector<kinetra::LaunchEntry> dotio_entries() {
    std::vector<kinetra::LaunchEntry> rows;
    auto summaries = dotio::difficulty_summaries();
    for (std::size_t difficulty = 0; difficulty < summaries.size(); ++difficulty)
        rows.push_back({.configuration = difficulty, .text = std::move(summaries[difficulty])});
    return rows;
}
/// Demo's configurations past its built-ins in one run, which its registration's refresh lists
/// anew: the scenes listed so far and what each configuration starts.
struct DemoScenes {
    std::vector<KnownScene> known;
    std::vector<SceneStart> starts;
};

/// Demo's choice with a person's scenes as `options.store` holds them now (Options::scene_files),
/// which `scenes` keeps for the session factory.
kinetra::LaunchChoice demo_choice(const Options &options, DemoScenes &scenes) {
    const auto labels = demo::scenario_labels();
    // SAVE AS FILE writes a file to change in a text editor: only where the store is a folder, not
    // in the browser's storage (Options::page_files), from which only EXPORT gets a file out.
    std::vector<Saveable> saveable;
    if (options.scene_files && !options.page_files)
        for (std::size_t scene = 0; scene < labels.size(); ++scene)
            if (demo::scenario_at(scene) != demo::Scenario::terrain)
                saveable.push_back(
                    {scene, labels[scene], std::string(demo::scenario_summary(demo::scenario_at(scene)))});
    std::string unlisted;
    const auto listed = options.scene_files ? listed_scenes(*options.store, demo_lab, demo::scene_format, {},
                                                            demo::read_scene_data, unlisted)
                                            : std::vector<kinetra_lab::UserScene>{};
    auto rows = scene_rows(
        *options.store, demo_lab, listed, unlisted, labels.size(), saveable,
        options.demo_file ? std::optional<std::string>(options.demo_file->name) : std::nullopt, scenes.known);
    kinetra::LaunchChoice demo{
        "DEMO", "Explore physics, navigation and crowd steering in twelve scenarios and showcases.", labels,
        options.demo_scenario};
    demo.configurations.insert(demo.configurations.end(), rows.configurations.begin(),
                               rows.configurations.end());
    demo.entries = demo_entries();
    // The application list shows Doorway's still, where two groups squeeze past each other.
    attach_stills(demo, "demo", "DOORWAY");
    if (options.scene_files) {
        demo.entries.push_back(std::move(rows.mine));
        if (!saveable.empty())
            demo.entries.push_back(std::move(rows.save));
    }
    scenes.starts = std::move(rows.starts);
    return demo;
}
} // namespace

std::vector<kinetra::ApplicationRegistration> applications(const Options &options) {
    std::vector<kinetra::ApplicationRegistration> result;
    // A lab's helper memory for the run: the one in the options, or one for the lab in the
    // run's saved settings, which share one accessibility value, one sound value and the run's
    // one store, so CALM MODE and SOUND hold in every lab and outlive the run.
    auto settings = options.settings;
    // MY DATA's rows in every lab's settings panel, for a run a person started (Options::my_data).
    const auto data = options.my_data && !options.guide
                          ? std::make_shared<MyData>(options.store, options.page_files)
                          : nullptr;
    const auto memory = [&options, &settings, &data](std::string lab) {
        if (options.guide)
            return options.guide;
        if (!settings)
            settings = std::make_shared<kinetra_lab::RunSettings>(options.store);
        auto made = kinetra_lab::lab_memory(settings, std::move(lab));
        if (data)
            made->data_rows = [data] { return data->rows(); };
        return made;
    };
    // Demo: the built-ins, then a person's scenes and SAVE AS FILE when listed (#502), listed anew
    // whenever Demo's page opens or a scene returns to it (#919).
    const auto demo_scenes = std::make_shared<DemoScenes>();
    auto demo = demo_choice(options, *demo_scenes);
    const auto demo_labels = demo::scenario_labels();
    // The overlay plays a built-in scene silently, on a memory that writes nothing (preview_memory());
    // a person's scene and SAVE AS FILE keep the still: SAVE AS FILE writes.
    auto demo_preview =
        [options, guide = kinetra_lab::preview_memory(memory("demo")), builtins = demo_labels.size()](
            kinetra::Camera2D &camera, std::size_t index) -> std::unique_ptr<kinetra::Session> {
        if (index >= builtins)
            return nullptr;
        reset(camera, demo::initial_zoom);
        return demo::create_session(options.agents, options.seed, demo::scenario_at(index), guide);
    };
    result.push_back(
        {std::move(demo),
         // One helper memory for the run: CALM MODE and SOUND hold in every scene.
         [options, guide = memory("demo"), builtins = demo_labels.size(),
          demo_scenes](kinetra::Camera2D &camera, std::size_t index) -> std::unique_ptr<kinetra::Session> {
             reset(camera, demo::initial_zoom);
             if (index < builtins)
                 return demo::create_session(options.agents, options.seed, demo::scenario_at(index), guide);
             const auto start = demo_scenes->starts.at(index - builtins);
             auto &store = *options.store;
             switch (start.kind) {
             case SceneStart::Kind::mine: {
                 std::string text;
                 if (auto failed = read_scene_text(store, start.entry, text, "Demo"))
                     return failed;
                 const auto file = demo::read_scene(text);
                 if (!file.playable())
                     return cannot_start(store, start.entry, file.problems, "Demo");
                 return demo::create_session(options.seed, file.layout, file.name, guide);
             }
             case SceneStart::Kind::save: {
                 const auto scenario = demo::scenario_at(start.builtin);
                 return save_scene(
                     store, demo_lab, start.label,
                     [scenario](const std::string &name) {
                         return demo::scene_json(demo::builtin_layout(scenario), name,
                                                 demo::scenario_summary(scenario));
                     },
                     "Demo");
             }
             case SceneStart::Kind::file:
                 return demo::create_session(options.seed, options.demo_file->layout, options.demo_file->name,
                                             guide);
             }
             throw std::logic_error("Demo has no start of that kind");
         },
         demo::theme(), std::move(demo_preview),
         // Off without a person's scenes: Demo's page then never changes.
         options.scene_files ? std::function<kinetra::LaunchChoice()>(
                                   [options, demo_scenes] { return demo_choice(options, *demo_scenes); })
                             : nullptr});
    // Dotio: the difficulties alone; a pick plays (#941).
    const auto difficulties = dotio::difficulty_names();
    kinetra::LaunchChoice dotio{
        "DOTIO", "Move, aim and shoot to survive waves of enemies that pursue you and seek cover.",
        difficulties, options.dotio_difficulty};
    dotio.entries = dotio_entries();
    attach_stills(dotio, "dotio", difficulties.at(dotio::default_difficulty));
    // As Demo's: a difficulty plays; its memory keeps no settings, so a preview never becomes the
    // difficulty last started.
    auto dotio_preview = [options, guide = kinetra_lab::preview_memory(memory("dotio"))](
                             kinetra::Camera2D &camera,
                             std::size_t index) -> std::unique_ptr<kinetra::Session> {
        reset(camera, dotio::initial_zoom);
        auto session = dotio::create_session(options.seed, index, guide);
        // Nobody plays a preview: its rounds start over at once instead of waiting (#476).
        session->application().simulation().set_after_death(dotio::AfterDeath::restart);
        return session;
    };
    result.push_back({std::move(dotio),
                      // One helper memory for the run, as Demo's.
                      [options, guide = memory("dotio")](
                          kinetra::Camera2D &camera, std::size_t index) -> std::unique_ptr<kinetra::Session> {
                          reset(camera, dotio::initial_zoom);
                          return dotio::create_session(options.seed, index, guide);
                      },
                      dotio::theme(), std::move(dotio_preview)});
    // i4sim: configuration 0, which no card shows, opens its blueprint screen; then a card per
    // showcase scene and blueprint of its catalog, the cards that screen shows.
    kinetra::LaunchChoice i4sim{
        "I4SIM",
        "Watch mobile robots carry products through a factory and compare traffic policies.",
        {"BLUEPRINTS"},
        0};
    std::vector<std::filesystem::path> i4sim_files;
    try {
        for (auto &card : i4sim::catalog_cards(i4sim::default_blueprint_directory())) {
            i4sim.entries.push_back({.configuration = i4sim.configurations.size(), .text = card.text});
            i4sim.configurations.push_back(std::move(card.name));
            i4sim_files.push_back(std::move(card.path));
        }
    } catch (const std::exception &) {
        // No catalog: the card starts the blueprint screen, which shows why.
        i4sim.entries.clear();
        i4sim.configurations.resize(1);
        i4sim_files.clear();
    }
    if (i4sim.entries.empty())
        i4sim.configurations.clear();
    // The application list shows the small original floor, calm and sharp at a card's size.
    attach_stills(i4sim, "i4sim", "1680x960+");
    // A card's blueprint plays, running; the blueprint screen keeps its still.
    auto i4sim_preview = [options, guide = kinetra_lab::preview_memory(memory("i4sim")),
                          files = i4sim_files](kinetra::Camera2D &camera,
                                               std::size_t index) -> std::unique_ptr<kinetra::Session> {
        if (index == 0)
            return nullptr;
        reset(camera, i4sim::initial_zoom);
        return i4sim::create_session(options.seed, i4sim::default_blueprint_directory(), files.at(index - 1),
                                     true, 200, guide);
    };
    result.push_back({std::move(i4sim),
                      // One helper memory for the run, as Demo's.
                      [options, guide = memory("i4sim"), files = std::move(i4sim_files)](
                          kinetra::Camera2D &camera, std::size_t index) -> std::unique_ptr<kinetra::Session> {
                          reset(camera, i4sim::initial_zoom);
                          std::optional<std::filesystem::path> blueprint;
                          if (index > 0)
                              blueprint = files.at(index - 1);
                          return i4sim::create_session(options.seed, i4sim::default_blueprint_directory(),
                                                       blueprint, false, 200, guide);
                      },
                      i4sim::theme(), std::move(i4sim_preview)});
    std::vector<std::string> habitats;
    for (const auto &start : evo_starts)
        habitats.emplace_back(start.label);
    kinetra::LaunchChoice evo{
        "EVO", "Watch creatures with a neural network learn from the other labs and then evolve.",
        std::move(habitats),
        // Evo opens on one line (#1032): `--variant evo` starts it, and its card is selected.
        static_cast<std::size_t>(EvoHabitat::one_line)};
    evo.entries = evo_entries();
    attach_stills(evo, "evo", "MEADOW");
    result.push_back(
        {std::move(evo),
         [options, kept = std::make_shared<std::map<std::uint32_t, EvoFounders>>(), guide = memory("evo")](
             kinetra::Camera2D &camera, std::size_t habitat) -> std::unique_ptr<kinetra::Session> {
             // Evo fits its camera to the meadow on its first frame.
             camera.position = {};
             return start_evo(options.seed, habitat, kept, guide);
         },
         evo::theme(),
         // Evo's worlds keep their stills: their schools take seconds (#945 redesigns Evo).
         [](kinetra::Camera2D &, std::size_t) -> std::unique_ptr<kinetra::Session> { return nullptr; }});
    // Each start of a lab goes into the run's log, by the lab's own category, and the session
    // writes to it (attach_log), before MY DATA wraps it. A Variant's
    // registration is at the Variant's value, as selection() reads it.
    if (options.log) {
        constexpr std::array<std::pair<Variant, std::string_view>, 4> labs{{{Variant::demo, "demo.session"},
                                                                            {Variant::dotio, "dotio.session"},
                                                                            {Variant::i4sim, "i4sim.session"},
                                                                            {Variant::evo, "evo.session"}}};
        for (const auto &[variant, lab_category] : labs) {
            auto &registration = result.at(static_cast<std::size_t>(variant));
            registration.create =
                [create = std::move(registration.create), log = options.log,
                 category = std::string(lab_category), names = registration.choice.configurations,
                 seed = options.seed](kinetra::Camera2D &camera, std::size_t configuration) {
                    auto session = create(camera, configuration);
                    attach_log(session.get(), log);
                    log->info(category, "started",
                              {{"configuration", configuration},
                               // A refresh only appends, so an index the first choice lists keeps its name.
                               {"name", configuration < names.size() ? names[configuration] : std::string()},
                               {"seed", seed}});
                    return session;
                };
        }
    }
    // A press of a MY DATA row shows its notice in the lab's place (WithMyData).
    if (data)
        for (auto &registration : result)
            registration.create = [create = std::move(registration.create), data](kinetra::Camera2D &camera,
                                                                                  std::size_t configuration) {
                return std::unique_ptr<kinetra::Session>(
                    std::make_unique<WithMyData>(create(camera, configuration), data));
            };
    return result;
}

void attach_log(kinetra::Session *session, kinetra::Log *log) {
    if (auto *lab = dynamic_cast<kinetra_lab::Session *>(session))
        lab->attach_log(log);
    // Evo's schools build the world later: the wait hands the log on.
    else if (auto *wait = dynamic_cast<SchoolWait *>(session))
        wait->attach_log(log);
}

std::size_t demo_card(std::size_t scenario) {
    const auto cards = demo_entries();
    for (std::size_t card = 0; card < cards.size(); ++card)
        if (cards[card].configuration == scenario)
            return card;
    throw std::out_of_range("Demo has no scene " + std::to_string(scenario));
}

std::size_t demo_card(demo::Scenario scenario) {
    return demo_card(static_cast<std::size_t>(scenario));
}

std::pair<std::string, std::string> free_scene_entry(const kinetra_lab::Store &store, std::string_view lab,
                                                     const std::string &label) {
    auto name = label;
    auto entry = kinetra_lab::scene_entry(lab, name);
    // Different names can share a slug (`Maze #1`, `Maze 1`): what decides is the entry. The
    // number goes on the label's slug, shortened so that `-<number>` always fits.
    const auto slug = kinetra_lab::scene_slug(label);
    for (int number = 2; store.read(entry); ++number) {
        const auto suffix = "-" + std::to_string(number);
        name = label + " " + std::to_string(number);
        entry = kinetra_lab::scene_entry(
            lab,
            slug.substr(0, std::min(slug.size(), kinetra_lab::scene_slug_longest - suffix.size())) + suffix);
    }
    return {std::move(name), std::move(entry)};
}

std::string scene_place(const kinetra_lab::Store &store, const std::string &entry) {
    if (const auto *folder = dynamic_cast<const kinetra_lab::FolderStore *>(&store))
        return kinetra_lab::utf8_text(
            (folder->root() / std::filesystem::path(entry)).make_preferred().u8string());
    if (dynamic_cast<const kinetra_lab::MemoryStore *>(&store))
        return entry + " in this run's memory, gone when the program ends";
    return entry + " in the browser's storage";
}

std::string evo_habitat_name(EvoHabitat habitat) {
    constexpr std::string_view lab = "evo";
    return still_name(lab, evo_starts[static_cast<std::size_t>(habitat)].label).substr(lab.size() + 1);
}

EvoHabitat evo_habitat_named(std::string_view name) {
    std::string names;
    for (std::size_t index = 0; index < evo_habitat_count; ++index) {
        const auto habitat = static_cast<EvoHabitat>(index);
        const auto known = evo_habitat_name(habitat);
        if (name == known)
            return habitat;
        // The world of one line was called ADA'S LINE before its founder's name came from the
        // seed (#1050): its old name still starts it.
        if (habitat == EvoHabitat::one_line && name == "ada-s-line")
            return habitat;
        names += (index == 0 ? "" : index + 1 == evo_habitat_count ? " or " : ", ") + known;
    }
    throw std::invalid_argument("Habitat must be " + names);
}

kinetra::LaunchSelection selection(Variant variant, const Options &options) {
    const auto application = static_cast<std::size_t>(variant);
    switch (variant) {
    case Variant::demo:
        return {application, options.demo_scenario};
    case Variant::dotio:
        return {application, options.dotio_difficulty};
    case Variant::i4sim:
        return {application, 0};
    case Variant::evo:
        // Evo opens on one line (#1032), unless `--habitat` names another world.
        return {application, static_cast<std::size_t>(options.evo_habitat)};
    }
    return {application, 0};
}
kinetra::LaunchSelection scene_selection(const Options &options,
                                         const std::vector<kinetra::ApplicationRegistration> &registrations) {
    // The file's configuration is the first after Demo's built-ins (scene_rows()).
    if (!options.demo_file)
        throw std::invalid_argument("The options hold no scene file to start");
    const auto application = static_cast<std::size_t>(Variant::demo);
    const auto configuration = demo::scenario_labels().size();
    if (configuration >= registrations.at(application).choice.configurations.size())
        throw std::invalid_argument("Demo's registration holds no scene file to start");
    return {application, configuration};
}
} // namespace launcher
