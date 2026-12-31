#include "capture/stage.h"

#include "capture/png.h"
#include "demo/presentation/session.h"
#include "dotio/application.h"
#include "dotio/presentation/session.h"
#include "dotio/zoom.h"
#include "evo/presentation/recording.h"
#include "evo/presentation/session.h"
#include "i4sim/presentation/session.h"
#include <algorithm>

#include "kinetra_lab/session.h"
#include "kinetra_lab/settings.h"
#include "reversi/presentation/game_files.h"
#include "reversi/presentation/ladder_file.h"
#include "reversi/presentation/session.h"
#include "skatepark/presentation/session.h"
#include <kinetra/runtime/debug_menu.h>
#include <kinetra/runtime/launcher.h>
#include <kinetra/runtime/settings_view.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace capture {
namespace {
using kinetra::Input;
using kinetra::Key;
using kinetra::MouseButton;
using kinetra::Vec2;

Vec2 shown_row(const kinetra::ui::ExplainRegistry &shown, std::string_view lab, std::string_view label) {
    const auto rows = kinetra_lab::with_cards({kinetra::HelpSection{std::string(label), {}}}, lab);
    const std::string &card = std::get<kinetra::HelpSection>(rows.front()).card;
    for (const auto &entry : shown.entries())
        if (entry.card == card)
            return entry.rect.center();
    throw std::runtime_error("The settings panel shows no row '" + std::string(label) + "'");
}
}

launcher::Options capture_options() {
    return {.agents = demo::default_agent_count,
            .seed = capture_seed,
            .dotio_difficulty = dotio::default_difficulty,
            .store = std::make_shared<kinetra_lab::MemoryStore>()};
}

void run_every_due_tick(kinetra::Session *session) {
    if (auto *lab = dynamic_cast<kinetra_lab::Session *>(session))
        lab->run_every_due_tick();
}

std::vector<kinetra::LaunchChoice> launcher_choices() {
    return kinetra::SessionHost(launcher::applications(capture_options())).choices();
}

Stage::Stage(kinetra::Runtime &runtime, std::filesystem::path output, std::string scene)
    : runtime_(runtime), output_(std::move(output)), scene_(std::move(scene)),
      pointer_(runtime.camera.viewport - Vec2{2, 2}) {
    runtime_.reader().read_back(true);
}

void Stage::start(launcher::Variant variant, std::optional<std::size_t> configuration) {
    session_.reset();
    dotio_ = nullptr;
    settings_actions_ = variant == launcher::Variant::dotio ? dotio::settings_action_rows : 0;
    const auto options = capture_options();
    auto registrations = launcher::applications(options);
    const auto selection = launcher::selection(variant, options);
    session_ = registrations.at(selection.application)
                   .create(runtime_.camera, configuration.value_or(selection.configuration));
    if (auto *played = dynamic_cast<dotio::Session *>(session_.get()))
        played->application().simulation().set_after_death(dotio::AfterDeath::restart);
    run_every_due_tick(session_.get());
}

void Stage::start_dotio() {
    session_.reset();
    dotio_ = nullptr;
    settings_actions_ = dotio::settings_action_rows;
    runtime_.camera.position = {};
    runtime_.camera.pixels_per_unit = dotio::initial_zoom;
    auto session = dotio::create_session(capture_seed, dotio::default_difficulty);
    dotio_ = &session->application();
    dotio_->simulation().set_after_death(dotio::AfterDeath::restart);
    session_ = std::move(session);
    run_every_due_tick(session_.get());
}

const demo::Application &Stage::demo() const {
    const auto *running = dynamic_cast<const demo::Session *>(session_.get());
    if (!running)
        throw std::logic_error("Scene " + scene_ + " asked for Demo's application while Demo does not run");
    return running->application();
}

const kinetra::ui::ExplainRegistry &Stage::explained() const {
    const auto *running = dynamic_cast<const kinetra_lab::Session *>(session_.get());
    if (!running)
        throw std::logic_error("Scene " + scene_ + " asked for what a Lab session explains while none runs");
    return running->explained();
}

std::string Stage::status() {
    auto *running = dynamic_cast<kinetra_lab::Session *>(session_.get());
    if (!running)
        throw std::logic_error("Scene " + scene_ + " asked for a Lab session's status while none runs");
    return running->status();
}

evo::Application &Stage::evo() {
    auto *running = dynamic_cast<evo::Session *>(session_.get());
    if (!running)
        throw std::logic_error("Scene " + scene_ + " asked for Evo's application while Evo does not run");
    return running->application();
}

dotio::Application &Stage::dotio() {
    if (!dotio_)
        throw std::logic_error("Scene " + scene_ + " asked for Dotio's application without start_dotio()");
    return *dotio_;
}

void Stage::start_i4sim(std::string_view blueprint) {
    session_.reset();
    dotio_ = nullptr;
    settings_actions_ = 0;
    runtime_.camera.position = {};
    runtime_.camera.pixels_per_unit = i4sim::initial_zoom;
    const auto directory = i4sim::default_blueprint_directory();
    session_ = i4sim::create_session(capture_seed, directory, directory / std::string(blueprint), false,
                                     i4sim_updates_per_second, std::make_shared<kinetra_lab::GuideMemory>());
    run_every_due_tick(session_.get());
}

void Stage::start_reversi(reversi::MatchSettings settings, std::span<const reversi::Match> played) {
    session_.reset();
    dotio_ = nullptr;
    settings_actions_ = 0;
    auto memory = std::make_shared<kinetra_lab::GuideMemory>();
    std::chrono::system_clock::time_point ended =
        std::chrono::sys_days{std::chrono::December / 20 / 2026} + std::chrono::hours{12};
    for (const auto &match : played) {
        const auto result = match.result();
        if (!result)
            throw std::logic_error("Scene " + scene_ + " keeps a Reversi game that is not over");
        reversi::keep_result(*memory->store, match.settings().opponent, *result);
        reversi::keep_game(*memory->store, reversi::saved_game(match, ended));
        ended += std::chrono::hours{8};
    }
    session_ = reversi::create_session(settings, memory);
    run_every_due_tick(session_.get());
}

const reversi::Session &Stage::reversi() const {
    const auto *running = dynamic_cast<const reversi::Session *>(session_.get());
    if (!running)
        throw std::logic_error("Scene " + scene_ + " asked for Reversi's session while Reversi does not run");
    return *running;
}

kinetra::Session &Stage::session() {
    if (!session_)
        throw std::logic_error("Scene " + scene_ + " used its session before starting one");
    return *session_;
}

void Stage::advance() {
    session().advance(step_seconds, input_.move_to(pointer_).next_frame(), runtime_.camera);
}

Input Stage::state() const {
    kinetra::SyntheticInput copy = input_;
    return copy.next_frame();
}

void Stage::release() {
    hold({});
    hold_button(false);
}

void Stage::hold(std::initializer_list<Key> keys) {
    const Input now = state();
    for (std::size_t index = 0; index < now.held.size(); ++index) {
        const auto key = static_cast<Key>(index);
        const bool wanted = std::ranges::find(keys, key) != keys.end();
        if (wanted && !now.held[index])
            input_.press(key);
        else if (!wanted && now.held[index])
            input_.release(key);
    }
}

void Stage::hold_button(bool down) {
    const bool is_down = state().mouse_down;
    if (down && !is_down)
        input_.press_button(MouseButton::left);
    else if (!down && is_down)
        input_.release_button(MouseButton::left);
}

void Stage::step() {
    release();
    advance();
}

void Stage::steps(int count) {
    for (int i = 0; i < count; ++i)
        step();
}

void Stage::wait(double seconds) {
    steps(static_cast<int>(std::lround(seconds / step_seconds)));
}

void Stage::advance_frame(const FrameScript &script, int frame) {
    script(frame);
    for (int i = 0; i < frame_steps_; ++i)
        advance();
}

void Stage::play(int frames, const FrameScript &script) {
    for (int frame = 0; frame < frames; ++frame)
        advance_frame(script, frame);
}

int Stage::play_until(int limit, const FrameScript &script, const std::function<bool()> &done) {
    int frame = 0;
    while (frame < limit && !done())
        advance_frame(script, frame++);
    return frame;
}

void Stage::press(Key key) {
    release();
    input_.press(key);
    advance();
    input_.release(key);
}

void Stage::scroll(float notches) {
    release();
    input_.scroll(notches);
    advance();
}

void Stage::click(Vec2 point) {
    release();
    pointer_ = point;
    input_.press_button(MouseButton::left);
    advance();
    input_.release_button(MouseButton::left);
}

void Stage::point_at(Vec2 point) {
    pointer_ = point;
    step();
}

Vec2 Stage::settings_point(std::string_view label) const {
    if (const auto *played = dynamic_cast<const reversi::Session *>(session_.get()))
        return shown_row(played->explained(), "reversi", label);
    if (const auto *ride = dynamic_cast<const skatepark::RideSession *>(session_.get()))
        return shown_row(ride->explained(), "skatepark", label);
    const std::size_t actions = settings_actions_;
    bool statistics{}, debug{}, frame_times{};
    kinetra::Accessibility accessibility;
    kinetra::SoundSettings sound;
    kinetra::ViewSettings view;
    const kinetra::SettingsOverlay panel(kinetra_lab::settings_rows(
        statistics, debug, frame_times, accessibility, sound, {"LINE"}, {"LINE"},
        std::vector<kinetra::ActionRow>(actions, kinetra::ActionRow{"ACTION", [] {}}),
        kinetra::view_row(view)));
    return panel.row_point(viewport(), kinetra_lab::settings_row(label, actions, true));
}

void Stage::toggle_debug_menu() {
    release();
    input_.tap(Key::shift).tap(Key::control);
    advance();
}

void Stage::open_settings() {
    release();
    input_.tap(Key::control);
    advance();
}

void Stage::click_setting(std::string_view label) {
    click(settings_point(label));
}

void Stage::toggle_setting(std::string_view label) {
    const Vec2 rest = pointer_;
    open_settings();
    click_setting(label);
    open_settings();
    pointer_ = rest;
}

void Stage::click_debug_label(std::string_view label) {
    auto *lab = dynamic_cast<kinetra_lab::Session *>(&session());
    if (!lab)
        throw std::logic_error("Scene " + scene_ + " clicked a row by label in a session without labels");
    try {
        click(kinetra_lab::debug_row_point(viewport(), lab->debug_rows(), label));
    } catch (const std::runtime_error &error) {
        throw std::runtime_error("Scene " + scene_ + ": " + error.what());
    }
}

void Stage::render() {
    session().render(runtime_);
}

void Stage::shot() {
    session().render(runtime_);
    write_frame();
}

void Stage::record(int frames, const FrameScript &script) {
    record_until(frames, script, [] { return false; });
}

void Stage::record_until(int limit, const FrameScript &script, const std::function<bool()> &done) {
    begin_clip();
    for (int frame = 0; frame < limit && !done(); ++frame) {
        advance_frame(script, frame);
        session().render(runtime_);
        write_picture(frame + 1);
    }
}

void Stage::record_drawn(int frames, const FrameScript &draw) {
    begin_clip();
    for (int frame = 0; frame < frames; ++frame) {
        draw(frame);
        write_picture(frame + 1);
    }
}

void Stage::record_scene(evo::World world, std::uint64_t seconds, const evo::SceneChoice &wanted) {
    evo::Application looked{evo::World(world)};
    const auto list = evo::list_scenes(looked, seconds, wanted);
    if (list.scenes.empty() || !wanted(list.scenes.back()))
        throw std::runtime_error("Scene " + scene_ + " looks for a scene that this world does not have");
    session_.reset();
    dotio_ = nullptr;
    settings_actions_ = 0;
    auto session = evo::create_session(std::move(world), std::make_shared<kinetra_lab::GuideMemory>());
    begin_clip();
    int picture = 0;
    evo::film_scene(runtime_, *session, list.scenes.back(), frames_per_second(),
                    [&] { write_picture(++picture); });
    session_ = std::move(session);
}

void Stage::begin_clip() const {
    std::filesystem::create_directories(clip_directory());
    std::ofstream(clip_directory() / "framerate") << frames_per_second() << '\n';
}

void Stage::write_picture(int number) const {
    std::array<char, 32> name{};
    std::snprintf(name.data(), name.size(), "frame-%04d.png", number);
    save(clip_directory() / name.data());
}

void Stage::write_frame() const {
    save(output_ / (scene_ + ".png"));
}

void Stage::save(const std::filesystem::path &path) const {
    const auto &frame = runtime_.reader().frame();
    const auto width = static_cast<std::uint32_t>(frame.width),
               height = static_cast<std::uint32_t>(frame.height);
    std::vector<std::uint8_t> rgb(std::size_t(width) * height * 3);
    for (std::size_t pixel = 0; pixel < std::size_t(width) * height; ++pixel)
        std::copy_n(frame.rgba.data() + pixel * 4, 3, rgb.data() + pixel * 3);
    simulate_vision(rgb, vision_);
    write_png(path, width, height, rgb);
}
}
