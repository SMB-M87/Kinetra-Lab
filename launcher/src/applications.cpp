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
#include "evo/application.h"
#include "evo/configuration.h"
#include "evo/graduates.h"
#include "evo/open_world.h"
#include "evo/presentation/session.h"
#include "evo/presentation/theme.h"
#include "i4sim/presentation/floor_files.h"
#include "i4sim/presentation/session.h"
#include "i4sim/presentation/start_cards.h"
#include "i4sim/presentation/theme.h"
#include "kinetra_lab/scene_file.h"
#include "kinetra_lab/session.h"
#include "kinetra_lab/storage.h"
#include "launcher/gif.h"
#include "launcher/my_data.h"
#include "launcher/notice.h"
#include "launcher/stills.h"
#include "reversi/ladder.h"
#include "reversi/opponents.h"
#include "reversi/presentation/ladder_file.h"
#include "reversi/presentation/session.h"
#include "reversi/presentation/theme.h"
#include "skatepark/park.h"
#include "skatepark/presentation/session.h"
#include "skatepark/presentation/theme.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <iterator>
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
void reset(kinetra::Camera2D &camera, float zoom) {
    camera.position = {};
    camera.pixels_per_unit = zoom;
}

struct EvoStart {
    const char *label;
    std::string_view name;
    std::optional<evo::Region> start;
};
constexpr EvoStart evo_starts[]{{"ONE LINE", "one-line", evo::Region::meadow},
                                {"MAZE", "maze", evo::Region::maze},
                                {"RIFT", "rift", evo::Region::rift},
                                {"RIVER", "river", evo::Region::river},
                                {"OPEN WORLD", "release-world", std::nullopt}};
static_assert(std::size(evo_starts) == evo_habitat_count);

struct EarlierHabitat {
    std::string_view name;
    EvoHabitat habitat;
};
constexpr EarlierHabitat earlier_habitats[]{{"ada-s-line", EvoHabitat::one_line},
                                            {"open-world", EvoHabitat::one_line},
                                            {"meadow", EvoHabitat::one_line},
                                            {"meadow-with-hunters", EvoHabitat::one_line},
                                            {"meadow-with-camps", EvoHabitat::one_line},
                                            {"settlers", EvoHabitat::one_line},
                                            {"maze-with-hunters", EvoHabitat::maze},
                                            {"rift-with-tools", EvoHabitat::rift}};

evo::WorldSettings evo_settings(const EvoStart &start) {
    if (start.start)
        return evo::regions_settings(*start.start);
    evo::WorldSettings settings;
    settings.habitat = evo::Habitat::open;
    return settings;
}

std::string evo_world_text(std::size_t habitat) {
    const auto card = evo::world_explain_card(evo_settings(evo_starts[habitat]));
    return card.what + "\n" + card.why + "\nTry: " + card.try_this;
}

std::unique_ptr<evo::Session> start_evo(std::uint32_t seed, std::size_t index, int after,
                                        const std::shared_ptr<kinetra_lab::GuideMemory> &guide) {
    if (index >= std::size(evo_starts))
        throw std::out_of_range("Evo has no habitat " + std::to_string(index));
    const bool of_release = !evo_starts[index].start;
    const auto settings = evo_settings(evo_starts[index]);
    const auto founders = evo::graduate_founders(evo::stored_schools());
    if (after == 0 && !of_release)
        return evo::create_session(seed, founders, settings, guide, evo::stored_open_world_hunter());
    auto world = of_release ? evo::stored_open_world() : evo::World(settings, seed, founders);
    const auto ticks = static_cast<std::int64_t>(after) * evo::ticks_per_second(world.settings());
    for (std::int64_t tick = 0; tick < ticks; ++tick)
        world.tick();
    return evo::create_session(std::move(world), guide, evo::stored_open_world_hunter());
}

std::vector<kinetra::LaunchEntry> evo_entries() {
    std::vector<kinetra::LaunchEntry> cards;
    for (const auto habitat : evo_cards) {
        const auto index = static_cast<std::size_t>(habitat);
        cards.push_back({.configuration = index, .text = evo_world_text(index)});
    }
    return cards;
}
std::vector<kinetra::LaunchEntry> demo_entries() {
    std::vector<kinetra::LaunchEntry> cards, terrain;
    for (std::size_t scene = 0; scene < demo::scenario_labels().size(); ++scene)
        (demo::scenario_at(scene) == demo::Scenario::terrain ? terrain : cards)
            .push_back({.configuration = scene,
                        .text = std::string(demo::scenario_summary(demo::scenario_at(scene)))});
    cards.insert(cards.end(), terrain.begin(), terrain.end());
    return cards;
}
constexpr std::string_view demo_lab = demo::scene_lab;

struct SceneStart {
    enum class Kind {
        mine,
        save,
        file,
    } kind{};
    std::string entry{};
    std::size_t builtin{};
    std::string label{};
};

struct Saveable {
    std::size_t configuration{};
    std::string label, summary;
};

struct KnownScene {
    std::string entry, name;
};

struct SceneRows {
    std::vector<std::string> configurations;
    std::vector<SceneStart> starts;
    kinetra::LaunchEntry mine, save;
};

std::string capitals(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(), [](char letter) {
        return letter >= 'a' && letter <= 'z' ? static_cast<char>(letter - 'a' + 'A') : letter;
    });
    return text;
}

std::string problem_lines(const std::vector<kinetra_lab::SceneProblem> &problems) {
    std::string text;
    const auto shown = std::min(problems.size(), listed_problems);
    for (std::size_t problem = 0; problem < shown; ++problem)
        text += "\n" + kinetra_lab::describe(problems[problem]);
    if (problems.size() > shown)
        text += "\nand " + std::to_string(problems.size() - shown) + " more";
    return text;
}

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
    for (std::size_t index = 0; unlisted.empty() && index < known.size(); ++index) {
        const auto scene = std::ranges::find(scenes, known[index].entry, &kinetra_lab::UserScene::entry);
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

std::unique_ptr<kinetra::Session> save_scene(kinetra_lab::Store &store, std::string_view lab,
                                             const std::string &label,
                                             const std::function<std::string(const std::string &)> &text,
                                             const std::string &window) {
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

std::unique_ptr<kinetra::Session> cannot_start(const kinetra_lab::Store &store, const std::string &entry,
                                               const std::vector<kinetra_lab::SceneProblem> &problems,
                                               const std::string &window) {
    return std::make_unique<Notice>("CANNOT START",
                                    "The scene file " + scene_place(store, entry) + " changed since " +
                                        std::string(my_scenes_row) + " listed it:" + problem_lines(problems),
                                    window);
}

void attach_stills(const kinetra::LaunchChoice &choice, std::string_view lab,
                   std::vector<kinetra::LaunchEntry> &entries) {
    for (auto &entry : entries) {
        if (entry.configuration)
            entry.preview = still(still_name(lab, choice.configurations.at(*entry.configuration)));
        attach_stills(choice, lab, entry.entries);
    }
}

void attach_stills(kinetra::LaunchChoice &choice, std::string_view lab, std::string_view label) {
    choice.preview = still(still_name(lab, label));
    attach_stills(choice, lab, choice.entries);
}

std::vector<kinetra::LaunchEntry> dotio_entries() {
    std::vector<kinetra::LaunchEntry> rows;
    auto summaries = dotio::difficulty_summaries();
    for (std::size_t difficulty = 0; difficulty < summaries.size(); ++difficulty)
        rows.push_back({.configuration = difficulty, .text = std::move(summaries[difficulty])});
    return rows;
}
struct DemoScenes {
    std::vector<KnownScene> known;
    std::vector<SceneStart> starts;
};

kinetra::LaunchChoice demo_choice(const Options &options, DemoScenes &scenes) {
    const auto labels = demo::scenario_labels();
    std::vector<Saveable> saveable;
    if (options.scene_files && !options.page_files)
        for (std::size_t scene = 0; scene < labels.size(); ++scene)
            if (demo::scenario_at(scene) != demo::Scenario::terrain)
                saveable.push_back(
                    {scene, labels[scene], std::string(demo::scenario_summary(demo::scenario_at(scene)))});
    std::string unlisted;
    const auto listed = options.scene_files
                            ? listed_scenes(*options.store, demo_lab, demo::scene_format,
                                            demo::scene_migrations(), demo::read_scene_data, unlisted)
                            : std::vector<kinetra_lab::UserScene>{};
    auto rows = scene_rows(
        *options.store, demo_lab, listed, unlisted, labels.size(), saveable,
        options.demo_file ? std::optional<std::string>(options.demo_file->name) : std::nullopt, scenes.known);
    kinetra::LaunchChoice demo{
        "DEMO", "Explore physics, navigation and crowd steering in thirteen scenarios and showcases.", labels,
        options.demo_scenario};
    demo.configurations.insert(demo.configurations.end(), rows.configurations.begin(),
                               rows.configurations.end());
    demo.entries = demo_entries();
    attach_stills(demo, "demo", "DOORWAY");
    if (options.scene_files) {
        demo.entries.push_back(std::move(rows.mine));
        if (!saveable.empty())
            demo.entries.push_back(std::move(rows.save));
    }
    scenes.starts = std::move(rows.starts);
    return demo;
}

struct FactoryFloors {
    std::vector<i4sim::CatalogCard> shipped;
    std::vector<std::string> own;

    std::size_t new_floor() const { return shipped.size() + 1; }
    std::size_t open_file() const { return new_floor() + 1; }
    std::size_t configuration_of(const std::string &entry) {
        auto found = std::ranges::find(own, entry);
        if (found == own.end())
            found = own.insert(own.end(), entry);
        return open_file() + 1 + static_cast<std::size_t>(std::distance(own.begin(), found));
    }
    const std::string &entry_of(std::size_t configuration) const {
        return own.at(configuration - open_file() - 1);
    }
};

kinetra::LaunchChoice i4sim_choice(FactoryFloors &floors, const std::shared_ptr<kinetra_lab::Store> &store) {
    kinetra::LaunchChoice choice{
        "I4SIM", "Watch mobile robots carry products through a factory and compare traffic policies.", {}, 0};
    if (floors.shipped.empty()) {
        attach_stills(choice, "i4sim", "1680x960+");
        return choice;
    }
    choice.configurations.emplace_back("BLUEPRINTS");
    for (const auto &card : floors.shipped) {
        choice.entries.push_back({.configuration = choice.configurations.size(), .text = card.text});
        choice.configurations.push_back(card.name);
    }
    attach_stills(choice, "i4sim", "1680x960+");
    i4sim::FloorFiles files(store);
    std::vector<kinetra::LaunchEntry> own;
    for (auto &card : i4sim::own_cards(files)) {
        kinetra::LaunchEntry entry{
            .name = std::move(card.name), .text = std::move(card.text), .preview = std::move(card.picture)};
        if (card.kind == i4sim::StartCardKind::new_floor)
            entry.configuration = floors.new_floor();
        else if (card.kind == i4sim::StartCardKind::open_file)
            entry.configuration = floors.open_file();
        else if (card.kind == i4sim::StartCardKind::own)
            entry.configuration = floors.configuration_of(card.floor->entry);
        if (entry.configuration) {
            choice.configurations.resize(std::max(choice.configurations.size(), *entry.configuration + 1));
            choice.configurations[*entry.configuration] = entry.name;
        }
        own.push_back(std::move(entry));
    }
    choice.entries.insert(choice.entries.begin(), std::make_move_iterator(own.begin()),
                          std::make_move_iterator(own.end()));
    return choice;
}

kinetra::ApplicationRegistration i4sim_registration(const Options &options,
                                                    const std::shared_ptr<kinetra_lab::GuideMemory> &guide) {
    auto floors = std::make_shared<FactoryFloors>();
    try {
        floors->shipped = i4sim::catalog_cards(i4sim::default_blueprint_directory());
    } catch (const std::exception &) {
        floors->shipped.clear();
    }
    auto store = guide->store;
    auto choice = [floors, store] { return i4sim_choice(*floors, store); };
    auto create = [seed = options.seed, guide, floors](
                      kinetra::Camera2D &camera, std::size_t index) -> std::unique_ptr<kinetra::Session> {
        const auto directory = i4sim::default_blueprint_directory();
        reset(camera, i4sim::initial_zoom);
        if (!floors->shipped.empty() && index >= floors->new_floor()) {
            const bool own = index > floors->open_file();
            return i4sim::create_floor_session({.entry = own ? floors->entry_of(index) : std::string(),
                                                .open_file = index == floors->open_file()},
                                               seed, directory, 200, guide);
        }
        std::optional<std::filesystem::path> blueprint;
        if (index > 0)
            blueprint = floors->shipped.at(index - 1).path;
        return i4sim::create_session(seed, directory, blueprint, false, 200, guide);
    };
    auto preview = [seed = options.seed, guide = kinetra_lab::preview_memory(guide), floors, store](
                       kinetra::Camera2D &camera, std::size_t index) -> std::unique_ptr<kinetra::Session> {
        if (index == 0 || index == floors->new_floor() || index == floors->open_file())
            return nullptr;
        const auto directory = i4sim::default_blueprint_directory();
        reset(camera, i4sim::initial_zoom);
        if (index < floors->new_floor())
            return i4sim::create_session(seed, directory, floors->shipped.at(index - 1).path, true, 200,
                                         guide);
        auto floor = i4sim::FloorFiles(store).open(floors->entry_of(index));
        if (!floor)
            return nullptr;
        return i4sim::create_floor_session({.run = std::move(floor)}, seed, directory, 200, guide);
    };
    return {choice(), std::move(create), i4sim::theme(), std::move(preview), choice};
}

kinetra::LaunchChoice reversi_choice(reversi::Opponent start, kinetra_lab::Store &store) {
    kinetra::LaunchChoice choice{
        "REVERSI",
        "Enclose your opponent's discs and turn them over: most discs at the end wins.",
        {},
        static_cast<std::size_t>(start)};
    const auto ladder = reversi::load_ladder(store).ladder;
    for (const auto &opponent : reversi::opponent_cards) {
        const auto configuration = choice.configurations.size();
        const auto &tally = ladder.tally(static_cast<reversi::Opponent>(configuration));
        choice.entries.push_back({.configuration = configuration,
                                  .text = (tally.games() > 0 ? reversi::tally_line(tally) + ". " : "") +
                                          std::string(opponent.idea)});
        choice.configurations.emplace_back(opponent.name);
    }
    attach_stills(choice, "reversi", choice.configurations.front());
    return choice;
}

kinetra::ApplicationRegistration
reversi_registration(const Options &options, const std::shared_ptr<kinetra_lab::GuideMemory> &guide) {
    auto given = std::make_shared<std::optional<reversi::Side>>(options.reversi_color);
    auto choice = [start = options.reversi_opponent, store = guide->store] {
        return reversi_choice(start, *store);
    };
    return {choice(),
            [seed = options.seed, guide, given](kinetra::Camera2D &,
                                                std::size_t opponent) -> std::unique_ptr<kinetra::Session> {
                const auto color = std::exchange(*given, std::nullopt);
                return reversi::create_session({.seed = seed,
                                                .opponent = static_cast<reversi::Opponent>(opponent),
                                                .human = color.value_or(reversi::saved_color(*guide->store))},
                                               guide);
            },
            reversi::theme(),
            [](kinetra::Camera2D &, std::size_t) -> std::unique_ptr<kinetra::Session> { return nullptr; },
            choice};
}

kinetra::ApplicationRegistration
skatepark_registration(const std::shared_ptr<kinetra_lab::GuideMemory> &guide) {
    kinetra::LaunchChoice choice{
        "SKATEPARK",
        "Ride a skateboard through a park in 3D: push, lean, pump the bowl and jump.",
        {"THE PARK"},
        0};
    choice.entries.push_back({.configuration = 0,
                              .text = "A bowl, ramps, stairs, ledges and rails. W pushes, A and D lean, "
                                      "SPACE jumps when you let go; on a phone a stick and two buttons."});
    attach_stills(choice, "skatepark", choice.configurations.front());
    return {std::move(choice),
            [guide](kinetra::Camera2D &, std::size_t) -> std::unique_ptr<kinetra::Session> {
                return skatepark::create_session(skatepark::reference_park(), skatepark::reference_start(),
                                                 guide);
            },
            skatepark::theme(),
            [](kinetra::Camera2D &, std::size_t) -> std::unique_ptr<kinetra::Session> { return nullptr; }};
}
}

kinetra::LauncherBindings launcher_bindings(const Options &options) {
    auto result = bindings;
    if (options.guide)
        result.accessibility = options.guide->accessibility;
    else if (options.settings)
        result.accessibility = options.settings->accessibility();
    return result;
}

namespace {
std::shared_ptr<kinetra_lab::GifPress> gif_press(const Options &options) {
    return options.guide ? options.guide->gif : options.gif;
}
}

std::vector<kinetra::ApplicationRegistration> applications(const Options &options) {
    std::vector<kinetra::ApplicationRegistration> result;
    auto settings = options.settings;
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
        made->files = options.page_files;
        made->gif = options.gif;
        return made;
    };
    const auto demo_scenes = std::make_shared<DemoScenes>();
    auto demo = demo_choice(options, *demo_scenes);
    const auto demo_labels = demo::scenario_labels();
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
         options.scene_files ? std::function<kinetra::LaunchChoice()>(
                                   [options, demo_scenes] { return demo_choice(options, *demo_scenes); })
                             : nullptr});
    const auto difficulties = dotio::difficulty_names();
    kinetra::LaunchChoice dotio{
        "DOTIO", "Move, aim and shoot to survive waves of enemies that pursue you and seek cover.",
        difficulties, options.dotio_difficulty};
    dotio.entries = dotio_entries();
    attach_stills(dotio, "dotio", difficulties.at(dotio::default_difficulty));
    auto dotio_preview = [options, guide = kinetra_lab::preview_memory(memory("dotio"))](
                             kinetra::Camera2D &camera,
                             std::size_t index) -> std::unique_ptr<kinetra::Session> {
        reset(camera, dotio::initial_zoom);
        auto session = dotio::create_session(options.seed, index, guide);
        session->application().simulation().set_after_death(dotio::AfterDeath::restart);
        return session;
    };
    result.push_back({std::move(dotio),
                      [options, guide = memory("dotio")](
                          kinetra::Camera2D &camera, std::size_t index) -> std::unique_ptr<kinetra::Session> {
                          reset(camera, dotio::initial_zoom);
                          return dotio::create_session(options.seed, index, guide);
                      },
                      dotio::theme(), std::move(dotio_preview)});
    result.push_back(i4sim_registration(options, memory("i4sim")));
    std::vector<std::string> habitats;
    for (const auto &start : evo_starts)
        habitats.emplace_back(start.label);
    kinetra::LaunchChoice evo{
        "EVO", "Watch creatures with a neural network learn from the other labs and then evolve.",
        std::move(habitats), static_cast<std::size_t>(EvoHabitat::one_line)};
    evo.entries = evo_entries();
    attach_stills(evo, "evo", "ONE LINE");
    result.push_back(
        {std::move(evo),
         [seed = options.seed, asked = static_cast<std::size_t>(options.evo_habitat),
          after = std::make_shared<int>(options.evo_after), started = options.evo_started,
          guide = memory("evo")](kinetra::Camera2D &camera,
                                 std::size_t habitat) -> std::unique_ptr<kinetra::Session> {
             camera.position = {};
             auto session = start_evo(seed, habitat, habitat == asked ? std::exchange(*after, 0) : 0, guide);
             if (started && evo_starts[habitat].start)
                 started(*evo_starts[habitat].start);
             return session;
         },
         evo::theme(),
         [](kinetra::Camera2D &, std::size_t) -> std::unique_ptr<kinetra::Session> { return nullptr; }});
    result.push_back(reversi_registration(options, memory("reversi")));
    result.push_back(skatepark_registration(memory("skatepark")));
    if (options.log) {
        constexpr std::array<std::pair<Variant, std::string_view>, 6> labs{
            {{Variant::demo, "demo.session"},
             {Variant::dotio, "dotio.session"},
             {Variant::i4sim, "i4sim.session"},
             {Variant::evo, "evo.session"},
             {Variant::reversi, "reversi.session"},
             {Variant::skatepark, "skatepark.session"}}};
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
                               {"name", configuration < names.size() ? names[configuration] : std::string()},
                               {"seed", seed}});
                    return session;
                };
        }
    }
    if (data)
        for (auto &registration : result)
            registration.create = [create = std::move(registration.create), data](kinetra::Camera2D &camera,
                                                                                  std::size_t configuration) {
                return std::unique_ptr<kinetra::Session>(
                    std::make_unique<WithMyData>(create(camera, configuration), data));
            };
    if (gif_press(options))
        for (const auto variant : {Variant::demo, Variant::dotio, Variant::i4sim, Variant::evo,
                                   Variant::reversi, Variant::skatepark}) {
            auto &registration = result.at(static_cast<std::size_t>(variant));
            registration.create = [create = std::move(registration.create), variant,
                                   options](kinetra::Camera2D &camera, std::size_t configuration) {
                return with_gif(create(camera, configuration), variant, options);
            };
        }
    return result;
}

std::unique_ptr<kinetra::Session> with_gif(std::unique_ptr<kinetra::Session> lab, Variant variant,
                                           const Options &options) {
    auto press = gif_press(options);
    if (!press || !lab)
        return lab;
    constexpr std::array<std::string_view, 6> names{"demo", "dotio", "i4sim", "evo", "reversi", "skatepark"};
    return std::make_unique<WithGif>(std::move(lab),
                                     GifPlace{options.store, options.page_files,
                                              std::string(names.at(static_cast<std::size_t>(variant))),
                                              home_folder()},
                                     std::move(press));
}

void attach_log(kinetra::Session *session, kinetra::Log *log) {
    if (auto *lab = dynamic_cast<kinetra_lab::Session *>(session))
        lab->attach_log(log);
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
    return std::string(evo_starts[static_cast<std::size_t>(habitat)].name);
}

EvoHabitat evo_habitat_named(std::string_view name) {
    std::string names;
    for (std::size_t index = 0; index < evo_habitat_count; ++index) {
        const auto habitat = static_cast<EvoHabitat>(index);
        const auto known = evo_habitat_name(habitat);
        if (name == known)
            return habitat;
        names += (index == 0 ? "" : index + 1 == evo_habitat_count ? " or " : ", ") + known;
    }
    for (const auto &earlier : earlier_habitats)
        if (name == earlier.name)
            return earlier.habitat;
    throw std::invalid_argument("Habitat must be " + names);
}

EvoHabitat evo_habitat_at(evo::Region start) {
    const auto found = std::ranges::find(evo_starts, start, &EvoStart::start);
    if (found == std::end(evo_starts))
        throw std::invalid_argument("No card starts in the " + std::string(evo::region_name(start)));
    return static_cast<EvoHabitat>(std::distance(std::begin(evo_starts), found));
}

kinetra::LaunchSelection selection(Variant variant, const Options &options) {
    const auto application = static_cast<std::size_t>(variant);
    switch (variant) {
    case Variant::demo:
        return {application, options.demo_scenario};
    case Variant::dotio:
        return {application, options.dotio_difficulty};
    case Variant::i4sim:
    case Variant::skatepark:
        return {application, 0};
    case Variant::reversi:
        return {application, static_cast<std::size_t>(options.reversi_opponent)};
    case Variant::evo:
        return {application, static_cast<std::size_t>(options.evo_habitat)};
    }
    return {application, 0};
}
kinetra::LaunchSelection scene_selection(const Options &options,
                                         const std::vector<kinetra::ApplicationRegistration> &registrations) {
    if (!options.demo_file)
        throw std::invalid_argument("The options hold no scene file to start");
    const auto application = static_cast<std::size_t>(Variant::demo);
    const auto configuration = demo::scenario_labels().size();
    if (configuration >= registrations.at(application).choice.configurations.size())
        throw std::invalid_argument("Demo's registration holds no scene file to start");
    return {application, configuration};
}
}
