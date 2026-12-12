#include "launcher/applications.h"
#include "demo/presentation/session.h"
#include "demo/presentation/theme.h"
#include "demo/zoom.h"
#include "dotio/presentation/session.h"
#include "dotio/presentation/theme.h"
#include "dotio/zoom.h"
#include "evo/configuration.h"
#include "evo/open_world.h"
#include "evo/presentation/session.h"
#include "evo/presentation/theme.h"
#include "evo/school/founders.h"
#include "evo/school_summaries.h"
#include "i4sim/presentation/session.h"
#include "i4sim/presentation/theme.h"
#include "launcher/school_wait.h"
#include "preview_pixels.h"

#include <cstddef>
#include <cstdint>
#include <iterator>
#include <map>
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
    evo::Habitat habitat;
    bool hunters;
    bool tools{};
    bool settling{};
    /// The world of the release: the stored open world, which the graduates of the stored
    /// schools founded on the open world's own seed, whatever the launcher's.
    bool release{};
    /// The release film's settling run, on evo_settlers_seed whatever the launcher's seed.
    bool film{};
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
                                {"SETTLERS", evo::Habitat::meadow, false, false, true, false, true}};
static_assert(std::size(evo_starts) == evo_habitat_count);
// The launcher's rows are Evo's configurations, which name the window and its card.
static_assert(evo::configurations.size() == evo_habitat_count);
static_assert(static_cast<std::size_t>(evo::Configuration::open_world) ==
              static_cast<std::size_t>(EvoHabitat::open_world));
static_assert(static_cast<std::size_t>(evo::Configuration::meadow_with_camps) ==
              static_cast<std::size_t>(EvoHabitat::meadow_with_camps));
static_assert(static_cast<std::size_t>(evo::Configuration::settlers) ==
              static_cast<std::size_t>(EvoHabitat::settlers));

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
    // from where the release stored it; so its hand has no hunter founder, and no HUNTERS.
    if (start.release)
        return evo::create_session(evo::stored_open_world(settings), guide);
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
/// Evo's configuration page, in EvoPage's order: LEARN, where its creatures learned, a report
/// per school; and PLAY, its worlds in evo_play_rows' order.
std::vector<kinetra::LaunchSection> evo_sections() {
    using kinetra::LaunchSectionKind;
    kinetra::LaunchSection learn{
        .kind = LaunchSectionKind::learn,
        .text = "Opens how Evo's creatures learn: each founder went to school with the AI of Demo, Dotio "
                "or i4sim, or in a habitat of its own, before it was born. A report per school; starts "
                "nothing."};
    for (auto &report : evo::school_summaries())
        learn.entries.push_back({.name = std::move(report.name), .text = std::move(report.text)});
    if (learn.entries.size() != evo_school_rows)
        throw std::logic_error("Evo's LEARN page has " + std::to_string(learn.entries.size()) +
                               " rows, and evo_school_rows says " + std::to_string(evo_school_rows));
    kinetra::LaunchSection play{
        .kind = LaunchSectionKind::play,
        .text = "Opens Evo's worlds: the open world of the release, the settlers of the film, and habitats "
                "that each test one thing, such as hunters, a maze or a gate to break."};
    for (const auto habitat : evo_play_rows) {
        const auto index = static_cast<std::size_t>(habitat);
        play.entries.push_back({.configuration = index, .text = evo_world_text(index)});
    }
    return {std::move(learn), std::move(play)};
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
    // A lab's helper memory for the run: the one in the options, or a fresh one of its own that
    // shares the run's one accessibility value and one sound value, so CALM MODE and SOUND hold
    // in every lab, and the run's one store.
    const auto accessibility = std::make_shared<kinetra::Accessibility>();
    const auto sound = std::make_shared<kinetra::SoundSettings>();
    const auto memory = [&options, &accessibility, &sound] {
        if (options.guide)
            return options.guide;
        auto fresh = std::make_shared<kinetra_lab::GuideMemory>();
        fresh->accessibility = accessibility;
        fresh->sound = sound;
        if (options.store)
            fresh->store = options.store;
        return fresh;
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
         },
         demo::theme()});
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
                      },
                      dotio::theme()});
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
                      },
                      i4sim::theme()});
    std::vector<std::string> habitats;
    for (const auto &start : evo_starts)
        habitats.emplace_back(start.label);
    kinetra::LaunchChoice evo{
        "EVO", "Watch creatures with a neural network learn from the other labs and then evolve.",
        std::move(habitats), 0, evo_preview};
    evo.sections = evo_sections();
    result.push_back(
        {std::move(evo),
         [options, kept = std::make_shared<std::map<std::uint32_t, EvoFounders>>(), guide = memory()](
             kinetra::Camera2D &camera, std::size_t habitat) -> std::unique_ptr<kinetra::Session> {
             // Evo fits its camera to the meadow on its first frame.
             camera.position = {};
             return start_evo(options.seed, habitat, kept, guide);
         },
         evo::theme()});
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
