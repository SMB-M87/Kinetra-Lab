#include "launcher/school_wait.h"
#include "launcher/applications.h"

#include <kinetra/runtime/debug_menu.h>
#include <kinetra/runtime/overlay_style.h>
#include <kinetra/runtime/ui/draw.h>

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace launcher {

namespace {
/// The longest the schools take before the first pupil leaves, in seconds: about 2 s in a
/// Release build and half a minute in a Debug build (SMB-M87/Kinetra-Lab#550), with room.
#ifdef NDEBUG
constexpr int school_bound = 5;
#else
constexpr int school_bound = 60;
#endif
/// The wait panel's width, in panel pixels.
constexpr float panel_width = 230;
/// Frames a school without a thread (evo::school::Start::on_wait) draws before it runs and
/// the page holds: the browser shows a drawn frame only once the frame's callback returned.
constexpr int frames_before_hold = 2;
} // namespace

SchoolWait::SchoolWait(evo::school::SchoolRun::Job job, std::size_t pupils, std::string schools, Found found)
    : schools_(std::move(schools)), found_(std::move(found)) {
    if (!found_)
        throw std::invalid_argument("a school wait needs what to found");
    run_ = std::make_unique<evo::school::SchoolRun>(std::move(job), pupils);
}

void SchoolWait::advance(double elapsed, const kinetra::Input &input, kinetra::Camera2D &camera) {
    if (world_) {
        world_->advance(elapsed, input, camera);
        return;
    }
    seconds_ += elapsed;
    if (input.hit(kinetra::Key::escape)) {
        leaving_ = true;
        return;
    }
    // Without a thread the schools run here, once the wait was on screen.
    if (run_->start() == evo::school::Start::on_wait && frames_ >= frames_before_hold)
        run_->wait();
    if (run_->done())
        found(input, camera);
}

void SchoolWait::finish(kinetra::Camera2D &camera) {
    if (world_)
        return;
    run_->wait();
    found(kinetra::Input{}, camera);
}

void SchoolWait::attach_log(kinetra::Log *log) {
    log_ = log;
    if (world_)
        launcher::attach_log(world_.get(), log_);
}

void SchoolWait::found(const kinetra::Input &input, kinetra::Camera2D &camera) {
    auto founders = run_->take();
    run_.reset();
    world_ = found_(std::move(founders));
    launcher::attach_log(world_.get(), log_);
    // The world's first frame: no time passed in it yet.
    world_->advance(0, input, camera);
}

void SchoolWait::render(kinetra::Runtime &runtime) {
    if (world_) {
        world_->render(runtime);
        return;
    }
    namespace ui = kinetra::ui;
    const auto &theme = runtime.theme();
    const auto &colors = theme.colors;
    const auto viewport = runtime.camera.viewport;
    const float scale = kinetra::DebugMenu::scale(viewport);
    const float padding = theme.metrics.padding * scale;
    const float row = theme.metrics.row_height * scale;
    const kinetra::Vec2 size{panel_width * scale, 4 * row + 2 * padding};
    const ui::Rect panel{(viewport - size) / 2, size};
    const auto graduated = run_->graduated();
    const auto pupils = run_->pupils();
    // Without a thread the page holds on this frame while the schools run, so it says so
    // instead of counting.
    const bool holds = run_->start() == evo::school::Start::on_wait;
    ++frames_;
    runtime.begin();
    ui::draw_titled_panel(
        runtime, theme, panel, row, holds ? "PREPARING EVO" : "AT SCHOOL",
        holds ? std::string{} : "at most " + std::to_string(seconds_left(seconds_, graduated, pupils)) + " s",
        scale);
    const float left = panel.left() + padding;
    float y = panel.top() + row + padding;
    ui::draw_text(runtime, theme, ui::TextRole::body, "The founders are at school.", {left, y}, scale);
    y += row;
    ui::draw_text(runtime, theme, ui::TextRole::small, schools_, {left, y}, scale);
    y += row;
    // The progress bar: a pupil per step, filled as they leave school.
    const float track = panel.size.x - 2 * padding;
    const float high = std::max(2.f, row / 3);
    kinetra::overlay::draw_rectangle(runtime, {left, y}, {track, high}, colors.button);
    kinetra::overlay::draw_rectangle(
        runtime, {left, y}, {track * static_cast<float>(graduated) / static_cast<float>(pupils), high},
        colors.accent);
    y += row * 0.6f;
    ui::draw_text(runtime, theme, ui::TextRole::small,
                  holds ? "The page holds for a few seconds."
                        : std::to_string(graduated) + " of " + std::to_string(pupils) + " pupils graduated",
                  {left, y}, scale, colors.dim);
    runtime.end();
}

std::string SchoolWait::title() {
    return world_ ? world_->title() : "Evo";
}

kinetra::SessionRequest SchoolWait::request() const {
    if (world_)
        return world_->request();
    return leaving_ ? kinetra::SessionRequest::configurations : kinetra::SessionRequest::none;
}

bool SchoolWait::close_on_escape() const {
    return world_ ? world_->close_on_escape() : false;
}

int SchoolWait::seconds_left(double seconds, std::size_t graduated, std::size_t pupils) {
    if (graduated >= pupils)
        return 0;
    if (graduated == 0) {
        // A bound that passed grows, so the wait never promises what it cannot keep.
        const int waited = static_cast<int>(std::clamp(seconds, 0.0, 1e6));
        int bound = school_bound;
        while (bound <= waited)
            bound *= 2;
        return bound - waited;
    }
    const double pace = seconds / static_cast<double>(graduated);
    return std::max(1, static_cast<int>(std::ceil(pace * static_cast<double>(pupils - graduated))));
}

kinetra::Session *shown(kinetra::Session *session) {
    auto *wait = dynamic_cast<SchoolWait *>(session);
    return wait && wait->world() ? wait->world() : session;
}

std::unique_ptr<kinetra::Session> schooled(std::unique_ptr<kinetra::Session> session,
                                           kinetra::Camera2D &camera) {
    auto *wait = dynamic_cast<SchoolWait *>(session.get());
    if (!wait)
        return session;
    wait->finish(camera);
    return wait->release_world();
}

} // namespace launcher
