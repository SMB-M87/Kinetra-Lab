// The page of the web scenes check (tools/web/web_store.mjs, #919): a scene file that MY DATA's
// IMPORT took into the browser is listed under Demo's MY SCENES after a reload of the page, and
// runs. Opened with `?arg=import` it waits until the page sets `globalThis.kinetraLabChoose`
// (after a click, so the browser opens the picker), presses MY DATA's IMPORT and lets its wait
// (ImportWait) take the chosen file into the run's store. Opened again with `?arg=list`, as a new
// load of the page, it builds the launcher's registrations with a person's scenes
// (Options::scene_files) over the same storage, finds the scene under MY SCENES, starts it and
// advances it, then removes what the import and the run wrote. Each step prints `scenes check: …` lines; its
// last line is `scenes check: ok` or `scenes check: FAIL …`.
//
// The record check (#476, T12) shares the page: `?arg=record` plays a Dotio round to its end
// screen over the run's store, which must show NEW RECORD and save the book; `?arg=best`, as a
// new load, plays a shorter round, whose card must compare it with the saved record, and then
// removes what both wrote.
#include "dotio/application.h"
#include "dotio/presentation/record_file.h"
#include "dotio/presentation/session.h"
#include "kinetra_lab/guide.h"
#include "kinetra_lab/storage.h"
#include "launcher/applications.h"
#include "launcher/my_data.h"

#include <kinetra/view/synthetic_input.h>

// Only a web build has the page's files and main loop.
#ifdef __EMSCRIPTEN__
#include <emscripten/em_js.h>
#include <emscripten/emscripten.h>
#endif

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <exception>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

namespace {

/// The scene's name in the file the check imports (tools/web/web_store.mjs), and its configuration
/// name in the launcher.
constexpr const char *scene_name = "Web Import";
constexpr const char *configuration_name = "WEB IMPORT";

int fail(const std::string &why) {
    std::printf("scenes check: FAIL %s\n", why.c_str());
    return 1;
}

/// The configuration of Demo's card under MY SCENES named `configuration_name` in `demo`.
std::optional<std::size_t> listed(const kinetra::LaunchChoice &demo) {
    const auto mine =
        std::ranges::find(demo.entries, std::string(launcher::my_scenes_row), &kinetra::LaunchEntry::name);
    if (mine == demo.entries.end())
        return std::nullopt;
    for (const auto &card : mine->entries)
        if (card.configuration && demo.configurations.at(*card.configuration) == configuration_name)
            return card.configuration;
    return std::nullopt;
}

/// Demo's MY SCENES over `store` lists the imported scene, without SAVE AS FILE, and the scene
/// runs; then the store loses it again.
int list(const std::shared_ptr<kinetra_lab::Store> &store, std::shared_ptr<kinetra_lab::PageFiles> files) {
    launcher::Options options{12, 42, 0};
    options.scene_files = true;
    options.store = store;
    options.page_files = std::move(files);
    const auto registrations = launcher::applications(options);
    const auto &demo = registrations.at(static_cast<std::size_t>(launcher::Variant::demo));
    if (std::ranges::find(demo.choice.entries, std::string(launcher::save_as_file_row),
                          &kinetra::LaunchEntry::name) != demo.choice.entries.end())
        return fail("Demo's page shows SAVE AS FILE on the web");
    const auto configuration = listed(demo.choice);
    if (!configuration)
        return fail(std::string("MY SCENES does not list ") + configuration_name);
    std::printf("scenes check: MY SCENES lists %s\n", configuration_name);
    kinetra::Camera2D camera;
    kinetra::SyntheticInput input;
    auto session = demo.create(camera, *configuration);
    for (int frame = 0; frame < 30; ++frame)
        session->advance(frame == 0 ? 0 : 1.0 / 60, input.next_frame(), camera);
    if (session->title().find(scene_name) == std::string::npos)
        return fail("the scene did not start: " + session->title());
    std::printf("scenes check: %s runs\n", scene_name);
    // The page's storage holds only what this check wrote: the scene, and any setting the run
    // saved.
    for (const auto &entry : store->entries())
        store->remove(entry.name);
    return 0;
}

/// Plays a Dotio round of `frames` frames at MEDIUM over `store` as a person's run does, dies to
/// an arrow and returns its end screen, or nothing when none showed.
std::optional<kinetra::ui::EndScreen> dotio_round(const std::shared_ptr<kinetra_lab::Store> &store,
                                                  int frames) {
    auto session =
        dotio::create_session(42, dotio::default_difficulty, kinetra_lab::guide_memory(store, "dotio"));
    kinetra::Camera2D camera;
    camera.viewport = {1280, 800};
    kinetra::SyntheticInput input;
    for (int frame = 0; frame < frames + 240 && !session->end_screen(); ++frame) {
        if (frame == frames)
            session->application().simulation().end_round(dotio::DeathCause::arrow, {-1, 0});
        session->advance(1.0 / 60, input.next_frame(), camera);
    }
    if (!session->end_screen())
        return std::nullopt;
    return *session->end_screen();
}

/// The first round on an empty book is a new record, saved in the run's store.
int record(const std::shared_ptr<kinetra_lab::Store> &store) {
    const auto screen = dotio_round(store, 90);
    if (!screen)
        return fail("Dotio's end screen did not show");
    if (screen->badge != "NEW RECORD")
        return fail("the first round is no NEW RECORD");
    if (!dotio::load_records(*store).book.best(dotio::Difficulty::medium))
        return fail("the record was not saved");
    std::puts("scenes check: Dotio's record saved");
    return 0;
}

/// After a reload, a shorter round is compared with the saved record, which stays.
int best(const std::shared_ptr<kinetra_lab::Store> &store) {
    const auto before = dotio::load_records(*store).book.best(dotio::Difficulty::medium);
    if (!before)
        return fail("the record did not survive the reload");
    const auto screen = dotio_round(store, 30);
    if (!screen)
        return fail("Dotio's end screen did not show");
    const auto *figures = std::get_if<kinetra::ui::EndFigures>(&screen->sections.front());
    if (!screen->badge.empty() || !figures || figures->figures.front().comparison.empty())
        return fail("the shorter round is not compared with the record");
    if (dotio::load_records(*store).book.best(dotio::Difficulty::medium) != before)
        return fail("a shorter round changed the record");
    std::printf("scenes check: Dotio's record shown after a reload (%s)\n",
                figures->figures.front().comparison.c_str());
    for (const auto &entry : store->entries())
        store->remove(entry.name);
    return 0;
}

#ifdef __EMSCRIPTEN__
/// Where IMPORT keeps the scene.
constexpr const char *scene_entry = "demo/scenes/web-import.json";

// clang-format off
EM_JS(int, kinetra_lab_scenes_may_choose, (), {
    return globalThis.kinetraLabChoose === true ? 1 : 0;
});
// clang-format on

/// The import step's state between frames of the page's main loop.
struct Import {
    std::shared_ptr<kinetra_lab::Store> store;
    std::shared_ptr<kinetra_lab::PageFiles> files;
    std::shared_ptr<launcher::MyData> data{std::make_shared<launcher::MyData>(store, files)};
    std::unique_ptr<kinetra::Session> wait{};
    kinetra::Camera2D camera{};
    kinetra::SyntheticInput input{};
};

void finish(int status) {
    if (status == 0)
        std::puts("scenes check: ok");
    emscripten_cancel_main_loop();
}

/// One frame of the import step: press IMPORT once the page allows it, then let its wait take
/// the file.
void import_frame(void *state) {
    auto &import = *static_cast<Import *>(state);
    if (!import.wait) {
        if (kinetra_lab_scenes_may_choose() == 0)
            return;
        import.data->rows().at(launcher::my_data_import).on_press();
        import.wait = import.data->take();
        if (!dynamic_cast<launcher::ImportWait *>(import.wait.get()))
            return finish(fail("IMPORT left no wait for its file"));
        return;
    }
    const auto &wait = dynamic_cast<launcher::ImportWait &>(*import.wait);
    import.wait->advance(0, import.input.next_frame(), import.camera);
    if (import.wait->request() != kinetra::SessionRequest::none && !wait.result())
        return finish(fail("the picker gave no file"));
    if (!wait.result())
        return;
    std::printf("scenes check: %s\n", wait.text().c_str());
    if (wait.result()->added != std::vector<std::string>{scene_entry})
        return finish(fail(std::string("IMPORT did not write ") + scene_entry));
    finish(0);
}
#endif

} // namespace

int main(int argc, char **argv) {
    const std::string step = argc > 1 ? argv[1] : "";
#ifdef __EMSCRIPTEN__
    const std::shared_ptr<kinetra_lab::Store> store = kinetra_lab::run_store(std::nullopt);
    if (dynamic_cast<kinetra_lab::WebStore *>(store.get()) == nullptr)
        return fail("the run's store is no WebStore");
    const std::shared_ptr<kinetra_lab::PageFiles> files = kinetra_lab::page_files();
    try {
        if (step == "import") {
            // Lives as long as the page: the main loop's frames use it after main returns.
            static Import import{store, files};
            emscripten_set_main_loop_arg(import_frame, &import, 0, false);
            return 0;
        }
        if (step == "list" || step == "record" || step == "best") {
            const int status = step == "list"     ? list(store, files)
                               : step == "record" ? record(store)
                                                  : best(store);
            if (status == 0)
                std::puts("scenes check: ok");
            return status;
        }
    } catch (const std::exception &error) {
        return fail(std::string("threw: ") + error.what());
    }
    return fail("unknown step '" + step + "'");
#else
    (void)list;
    (void)record;
    (void)best;
    return fail("the check runs only in a web build, not '" + step + "'");
#endif
}
