#include "launcher/applications.h"
#include "demo/presentation/session.h"
#include "demo/zoom.h"
#include "dotio/presentation/session.h"
#include "dotio/zoom.h"
#include "evo/configuration.h"
#include "evo/open_world.h"
#include "evo/presentation/session.h"
#include "evo/school/founders.h"
#include "evo/school_summaries.h"
#include "i4sim/presentation/session.h"
#include "preview_pixels.h"

#include <cstddef>
#include <cstdint>
#include <iterator>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string>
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
    /// One line on where the row leads, for the preview card beside the HABITATS page.
    const char *summary;
    evo::Habitat habitat;
    bool hunters;
    bool tools{};
    bool settling{};
    /// The world of the release: the stored open world, which the graduates of the stored
    /// schools founded on the open world's own seed, whatever the launcher's.
    bool release{};
};
/// Indexed by EvoHabitat.
constexpr EvoStart evo_starts[]{
    {"MEADOW", "Grazers from the three labs' schools look for food that grows on an open meadow.",
     evo::Habitat::meadow, false},
    {"MEADOW WITH HUNTERS", "The meadow, with hunters that chase the grazers.", evo::Habitat::meadow, true},
    {"MAZE", "Grazers look for food in the corridors of a maze.", evo::Habitat::maze, false},
    {"MAZE WITH HUNTERS", "The maze, with hunters that chase the grazers through it.", evo::Habitat::maze,
     true},
    {"RIFT", "A walled meadow whose gate breaks open after twelve impacts, onto a food cache.",
     evo::Habitat::rift, false},
    {"RIFT WITH TOOLS",
     "The rift, where grazers make stone wedges to break the gate and learn from experience.",
     evo::Habitat::rift, false, true},
    {"MEADOW WITH CAMPS", "A meadow with hunters, whose grazers settle in camps and find fire.",
     evo::Habitat::meadow, true, false, true},
    {"OPEN WORLD", "The world of the release, going on from where the release stored it.", evo::Habitat::open,
     false, false, true, true}};
static_assert(std::size(evo_starts) == evo_habitat_count);
// The window names a world by evo::Configuration, whose order is the rows'.
static_assert(evo::configurations.size() == evo_habitat_count);
static_assert(static_cast<std::size_t>(evo::Configuration::open_world) ==
              static_cast<std::size_t>(EvoHabitat::open_world));
static_assert(static_cast<std::size_t>(evo::Configuration::meadow_with_camps) ==
              static_cast<std::size_t>(EvoHabitat::meadow_with_camps));

/// Evo's founders once they went to school: they follow from the seed alone, and the schools
/// take seconds, so the registration keeps them for its later starts.
struct EvoFounders {
    std::vector<evo::Founder> grazers;
    std::optional<evo::Founder> hunter;
};

/// An Evo session in the habitat of row `index` for `seed`, with the founders that `kept`
/// holds or that go to school now, and the launcher's explain guide memory for Evo.
std::unique_ptr<kinetra::Session> start_evo(std::uint32_t seed, std::size_t index, EvoFounders &kept,
                                            std::shared_ptr<kinetra_lab::GuideMemory> guide) {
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
    // from where the release stored it.
    if (start.release)
        return evo::create_session(evo::stored_open_world(settings), std::move(guide));
    // A habitat founded here moves as the program's founded worlds do (#713); the stored world
    // above keeps the movement it was stored with.
    settings.movement = evo::default_movement;
    if (kept.grazers.empty())
        kept.grazers = school::grazer_founders(seed, school::Schools::all);
    auto founders = kept.grazers;
    if (start.hunters) {
        if (!kept.hunter)
            kept.hunter = school::hunter_founder(seed, school::HunterSchool::demo);
        founders.push_back(*kept.hunter);
        settings.hunters = school::default_hunters;
    }
    return evo::create_session(seed, std::move(founders), settings, std::move(guide));
}
/// Evo's configuration page: HABITATS, the habitats on the seed; SCHOOLS, where its creatures
/// learned, which starts nothing; and OPEN WORLD, the world of the release.
std::vector<kinetra::LaunchEntry> evo_pages() {
    std::vector<kinetra::LaunchEntry> pages(evo_page_rows);
    auto &habitat_page = pages[static_cast<std::size_t>(EvoPage::habitats)];
    habitat_page.name = "HABITATS";
    habitat_page.text = "Opens the habitats to start a new world in, on the launcher's seed.";
    for (std::size_t habitat = 0; habitat < evo_habitat_rows; ++habitat)
        habitat_page.entries.push_back({.configuration = habitat, .text = evo_starts[habitat].summary});
    auto &school_page = pages[static_cast<std::size_t>(EvoPage::schools)];
    school_page.name = "SCHOOLS";
    school_page.text = "Opens where Evo's creatures learned, with a report per school; starts nothing.";
    for (auto &report : evo::school_summaries())
        school_page.entries.push_back({.name = std::move(report.name), .text = std::move(report.text)});
    if (school_page.entries.size() != evo_school_rows)
        throw std::logic_error("Evo's SCHOOLS page has " + std::to_string(school_page.entries.size()) +
                               " rows, and evo_school_rows says " + std::to_string(evo_school_rows));
    auto &open_world = pages[static_cast<std::size_t>(EvoPage::open_world)];
    open_world.configuration = static_cast<std::size_t>(EvoHabitat::open_world);
    open_world.text = evo_starts[static_cast<std::size_t>(EvoHabitat::open_world)].summary;
    return pages;
}
/// Demo's configuration page, in DemoPage's order: LEARN, the scenes that each show one thing of
/// the engine, from Gravity on; and PLAY, Terrain's streamed sandbox.
std::vector<kinetra::LaunchSection> demo_sections() {
    using kinetra::LaunchSectionKind;
    kinetra::LaunchSection learn{
        .kind = LaunchSectionKind::learn,
        .text = "Opens the scenes that each show one thing of the engine, from gravity and contacts to "
                "crowds and showcases."};
    kinetra::LaunchSection play{
        .kind = LaunchSectionKind::play,
        .text = "Opens Terrain, a seeded world to roam that streams in as you explore it."};
    for (std::size_t scene = 0; scene < demo::scenario_labels().size(); ++scene)
        (demo::scenario_at(scene) == demo::Scenario::terrain ? play : learn)
            .entries.push_back({.configuration = scene,
                                .text = std::string(demo::scenario_summary(demo::scenario_at(scene)))});
    return {std::move(learn), std::move(play)};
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
} // namespace

std::vector<kinetra::ApplicationRegistration> applications(const Options &options) {
    using detail::preview_height;
    using detail::preview_width;
    using kinetra::RgbaImage;
    static const auto demo_preview =
        std::make_shared<const RgbaImage>(preview_width, preview_height, detail::demo_preview);
    static const auto dotio_preview =
        std::make_shared<const RgbaImage>(preview_width, preview_height, detail::dotio_preview);
    static const auto i4sim_preview =
        std::make_shared<const RgbaImage>(preview_width, preview_height, detail::i4sim_preview);
    static const auto evo_preview =
        std::make_shared<const RgbaImage>(preview_width, preview_height, detail::evo_preview);
    std::vector<kinetra::ApplicationRegistration> result;
    // A lab's helper memory for the run: the one in the options, or a fresh one of its own.
    const auto memory = [&options] {
        return options.guide ? options.guide : std::make_shared<kinetra_lab::GuideMemory>();
    };
    kinetra::LaunchChoice demo{
        "DEMO", "Explore physics, navigation and crowd steering in twelve scenarios and showcases.",
        demo::scenario_labels(), options.demo_scenario, demo_preview};
    demo.sections = demo_sections();
    result.push_back(
        {std::move(demo),
         // One helper memory for the run: a skipped tour or a gone hint stays gone in every scene.
         [options, guide = memory()](kinetra::Camera2D &camera,
                                     std::size_t index) -> std::unique_ptr<kinetra::Session> {
             reset(camera, demo::initial_zoom);
             return demo::create_session(options.agents, options.seed, demo::scenario_at(index), guide);
         }});
    kinetra::LaunchChoice dotio{
        "DOTIO", "Move, aim and shoot to survive waves of enemies that pursue you and seek cover.",
        dotio::difficulty_names(), options.dotio_difficulty, dotio_preview};
    dotio.entries = dotio_entries();
    result.push_back({std::move(dotio),
                      // One helper memory for the run, as Demo's: a gone hint stays gone at every difficulty.
                      [options, guide = memory()](kinetra::Camera2D &camera, std::size_t difficulty)
                          -> std::unique_ptr<kinetra::Session> {
                          reset(camera, dotio::initial_zoom);
                          return dotio::create_session(options.seed, difficulty, guide);
                      }});
    result.push_back({{"I4SIM",
                       "Watch mobile robots carry products through a factory and compare traffic policies.",
                       {},
                       0,
                       i4sim_preview},
                      // One helper memory for the run, as Demo's: a skipped tour stays skipped.
                      [options, guide = memory()](kinetra::Camera2D &camera,
                                                  std::size_t) -> std::unique_ptr<kinetra::Session> {
                          reset(camera, i4sim::initial_zoom);
                          return i4sim::create_session(options.seed, i4sim::default_blueprint_directory(),
                                                       std::nullopt, false, 200, guide);
                      }});
    std::vector<std::string> habitats;
    for (const auto &start : evo_starts)
        habitats.emplace_back(start.label);
    kinetra::LaunchChoice evo{
        "EVO", "Watch creatures with a neural network learn from the other labs and then evolve.",
        std::move(habitats), 0, evo_preview};
    evo.entries = evo_pages();
    result.push_back(
        {std::move(evo),
         [options, kept = std::make_shared<EvoFounders>(), guide = memory()](
             kinetra::Camera2D &camera, std::size_t habitat) -> std::unique_ptr<kinetra::Session> {
             // Evo fits its camera to the meadow on its first frame.
             camera.position = {};
             return start_evo(options.seed, habitat, *kept, guide);
         }});
    return result;
}

DemoRow demo_scene_row(std::size_t scenario) {
    const auto sections = demo_sections();
    for (std::size_t section = 0; section < sections.size(); ++section) {
        const auto &entries = sections[section].entries;
        for (std::size_t row = 0; row < entries.size(); ++row)
            if (entries[row].configuration == scenario)
                return {static_cast<DemoPage>(section), row, entries.size()};
    }
    throw std::out_of_range("Demo has no scene " + std::to_string(scenario));
}

DemoRow demo_scene_row(demo::Scenario scenario) {
    return demo_scene_row(static_cast<std::size_t>(scenario));
}

kinetra::LaunchSelection selection(Variant variant, const Options &options) {
    const auto application = static_cast<std::size_t>(variant);
    switch (variant) {
    case Variant::demo:
        return {application, options.demo_scenario};
    case Variant::dotio:
        return {application, options.dotio_difficulty};
    case Variant::i4sim:
    case Variant::evo:
        return {application, 0};
    }
    return {application, 0};
}
} // namespace launcher
