#include "capture/walkthrough/walkthrough.h"

#include <kinetra/runtime/debug_menu.h>
#include <kinetra/runtime/renderer.h>
#include <kinetra/simulation/random.h>
#include <kinetra_lab/debug.h>
#include <kinetra_lab/session.h>
#include <kinetra_lab/settings.h>

#include <algorithm>
#include <cmath>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace capture {
namespace {
using kinetra::Color;
using kinetra::DebugMenu;
using kinetra::Input;
using kinetra::Key;
using kinetra::MouseButton;
using kinetra::SettingsOverlay;
using kinetra::Vec2;

constexpr double frame_seconds = 1.0 / walkthrough_frames_per_second;
constexpr double click_seconds = 0.09, chord_lead_seconds = 0.1;
constexpr double ring_seconds = 0.45;
constexpr float ring_start_radius = 7, ring_end_radius = 30, ring_thickness = 3;
constexpr Color ring_color{1, 1, 1};
constexpr double keycap_fade_seconds = 0.45;
constexpr float tracking_gain = 0.22f, tracking_step = 34;
constexpr float on_target = 3;
constexpr int frames_per_notch = 5;
constexpr double step_click_seconds = 0.17;

constexpr float keycap_bottom = 22, keycap_gap = 10;

constexpr std::pair<Key, std::string_view> keycaps[]{
    {Key::shift, "SHIFT"}, {Key::control, "CTRL"}, {Key::escape, "ESC"}, {Key::enter, "ENTER"},
    {Key::space, "SPACE"}, {Key::w, "W"},          {Key::a, "A"},        {Key::s, "S"},
    {Key::d, "D"},         {Key::q, "Q"},          {Key::e, "E"},        {Key::r, "R"},
    {Key::g, "G"},         {Key::f, "F"},          {Key::m, "M"},        {Key::up, "UP"},
    {Key::down, "DOWN"},   {Key::left, "LEFT"},    {Key::right, "RIGHT"}};

std::size_t index(Key key) {
    return static_cast<std::size_t>(key);
}

int frames_for(double seconds) {
    return std::max(1, static_cast<int>(std::lround(seconds * walkthrough_frames_per_second)));
}
}

struct Walkthrough::PanelMirror {
    bool statistics{}, debug{}, frame_times{};
    kinetra::Accessibility accessibility;
    kinetra::SoundSettings sound;
    kinetra::ViewSettings view;
    SettingsOverlay overlay;
    kinetra::Camera2D camera;
    kinetra::SyntheticInput input;

    PanelMirror(std::size_t sim_lines, std::size_t debug_lines, Vec2 viewport)
        : overlay(rows(sim_lines, debug_lines)) {
        camera.viewport = viewport;
        overlay.update(input.tap(Key::control).next_frame(), camera);
    }
    std::vector<kinetra::SettingsRow> rows(std::size_t sim_lines, std::size_t debug_lines) {
        return kinetra_lab::settings_rows(
            statistics, debug, frame_times, accessibility, sound, std::vector<std::string>(sim_lines, "LINE"),
            std::vector<std::string>(debug_lines > 2 ? debug_lines - 2 : 0, "LINE"), {},
            kinetra::view_row(view));
    }
    Vec2 screen(float x, float y) const { return overlay.screen_point(camera.viewport, {x, y}); }
    void click(Vec2 point) { overlay.update(input.move_to(point).click().next_frame(), camera); }
};

Walkthrough::Walkthrough(kinetra::Runtime &runtime, FrameSink sink, std::uint32_t seed)
    : runtime_(runtime), sink_(std::move(sink)), host_(launcher::applications(capture_options())),
      menu_(host_.choices()), random_(seed), pointer_(runtime.camera.viewport * 0.5f + Vec2{260, 200}),
      scene_(static_cast<int>(runtime.camera.viewport.x), static_cast<int>(runtime.camera.viewport.y)),
      canvas_(scene_) {
    runtime_.reader().read_back(true);
}

kinetra_lab::Session &Walkthrough::session() {
    auto *running = dynamic_cast<kinetra_lab::Session *>(host_.session());
    if (!running)
        throw std::logic_error("The walkthrough asked for its session while the launcher menu shows");
    return *running;
}

void Walkthrough::step(const Input &input) {
    auto &camera = runtime_.camera;
    bool switched = false;
    if (!host_.session()) {
        if (const auto selection = menu_.update(input, camera.viewport)) {
            host_.start(*selection, camera);
            run_every_due_tick(host_.session());
            switched = true;
        }
        menu_.advance(frame_seconds, runtime_.theme().motion);
        finished_ = menu_.exit_requested();
    } else {
        const auto outcome = host_.step(frame_seconds, input, camera, menu_);
        finished_ = outcome == kinetra::SessionStep::exit;
        switched = outcome == kinetra::SessionStep::menu;
    }
    if (finished_)
        return;
    if (switched)
        fade_.start(runtime_.theme().motion);
    else
        fade_.advance(frame_seconds, runtime_.theme().motion);
    {
        const kinetra::ScopedOpacity opacity(runtime_.renderer(), fade_.opacity());
        if (host_.session())
            host_.session()->render(runtime_);
        else
            menu_.draw(runtime_);
    }
    read_frame();
}

void Walkthrough::read_frame() {
    const auto &frame = runtime_.reader().frame();
    if (frame.width != scene_.width || frame.height != scene_.height)
        throw std::runtime_error(
            "The walkthrough needs a drawable of the window's size, without display scaling");
    for (std::size_t pixel = 0; pixel < scene_.rgb.size() / 3; ++pixel)
        std::copy_n(frame.rgba.data() + pixel * 4, 3, scene_.rgb.data() + pixel * 3);
}

void Walkthrough::draw_overlays() {
    canvas_ = scene_;
    const auto width = static_cast<float>(canvas_.width), height = static_cast<float>(canvas_.height);
    for (const auto &ring : rings_) {
        const auto progress = static_cast<float>(ring.age / ring_seconds);
        Color color = ring_color;
        color.a = 1 - progress;
        draw_ring(canvas_, ring.center, ring_start_radius + (ring_end_radius - ring_start_radius) * progress,
                  ring_thickness, color);
    }
    float row_width = 0;
    for (const auto &[key, label] : keycaps)
        if (key_glow_[index(key)] > 0)
            row_width += static_cast<float>(keycap_width(label)) + keycap_gap;
    const std::string_view wheel_label = wheel_up_ ? "WHEEL UP" : "WHEEL DOWN";
    if (wheel_glow_ > 0)
        row_width += static_cast<float>(keycap_width(wheel_label)) + keycap_gap;
    float x = (width - row_width + keycap_gap) / 2;
    const float y = height - keycap_bottom - static_cast<float>(keycap_height);
    for (const auto &[key, label] : keycaps)
        if (const float glow = key_glow_[index(key)]; glow > 0) {
            draw_keycap(canvas_, label, {x, y}, glow);
            x += static_cast<float>(keycap_width(label)) + keycap_gap;
        }
    if (wheel_glow_ > 0)
        draw_keycap(canvas_, wheel_label, {x, y}, wheel_glow_);
    draw_pointer(canvas_, pointer_);
}

void Walkthrough::frame() {
    const Input input = input_.move_to(pointer_).next_frame();
    if (!finished_)
        step(input);
    draw_overlays();
    sink_(canvas_);

    for (auto &ring : rings_)
        ring.age += frame_seconds;
    std::erase_if(rings_, [](const Ring &ring) { return ring.age >= ring_seconds; });
    const auto key_fade = static_cast<float>(frame_seconds / keycap_fade_seconds);
    for (std::size_t key = 0; key < key_count; ++key)
        key_glow_[key] = input.held[key] ? 1 : std::max(0.f, key_glow_[key] - key_fade);
    wheel_glow_ = std::max(0.f, wheel_glow_ - key_fade);
}

void Walkthrough::wait(double seconds) {
    for (int i = frames_for(seconds); i > 0; --i)
        frame();
}

void Walkthrough::pause(double shortest, double longest) {
    wait(shortest + (longest - shortest) * static_cast<double>(kinetra::uniform_unit(random_)));
}

void Walkthrough::move_to(Vec2 point) {
    const PointerPath path = plan_pointer_path(pointer_, point, random_);
    const int frames = static_cast<int>(std::ceil(path.duration * walkthrough_frames_per_second));
    for (int i = 1; i <= frames; ++i) {
        pointer_ = path.at(i * frame_seconds);
        frame();
    }
    pointer_ = point;
}

void Walkthrough::aim_at(Vec2 point) {
    const Vec2 way = (point - pointer_) * tracking_gain;
    const float distance = kinetra::length(way);
    pointer_ += distance > tracking_step ? way * (tracking_step / distance) : way;
}

void Walkthrough::click() {
    input_.press_button(MouseButton::left);
    rings_.push_back({pointer_});
    wait(click_seconds);
    input_.release_button(MouseButton::left);
    frame();
}

void Walkthrough::click_at(Vec2 point) {
    move_to(point);
    pause(0.1, 0.22);
    click();
}

void Walkthrough::click_on(const std::function<Vec2()> &target, double longest) {
    for (int i = frames_for(longest); i > 0; --i) {
        const Vec2 goal = target();
        if (kinetra::length(goal - pointer_) <= on_target)
            break;
        aim_at(goal);
        frame();
    }
    if (kinetra::length(target() - pointer_) > on_target)
        move_to(target());
    click();
}

void Walkthrough::scroll(int notches) {
    for (int i = 0; i < std::abs(notches); ++i) {
        input_.scroll(notches > 0 ? 1.f : -1.f);
        wheel_up_ = notches > 0;
        wheel_glow_ = 1;
        for (int rest = 0; rest < frames_per_notch; ++rest)
            frame();
    }
}

void Walkthrough::hold(std::initializer_list<Key> keys, double seconds) {
    for (const Key key : keys)
        input_.press(key);
    wait(seconds);
    for (const Key key : keys)
        input_.release(key);
    frame();
}

kinetra::MenuLayout Walkthrough::menu_layout() const {
    return menu_.layout(viewport());
}

void Walkthrough::click_menu_point(Vec2 target, std::optional<std::size_t> card) {
    if (!in_menu())
        throw std::logic_error("The walkthrough clicked the launcher's menu while a session runs");
    const Vec2 edge{target.x, target.y < viewport().y / 2 ? 1.f : viewport().y - 1};
    const auto covered = [&] {
        const auto overlay = menu_.overlay(viewport());
        return overlay && overlay->panel.contains(target) && menu_.overlay_card() != card;
    };
    move_to(target);
    if (covered()) {
        move_to(edge);
        move_to(target);
        if (covered())
            throw std::runtime_error(
                "The walkthrough cannot reach a point of the menu from under a card's overlay");
    }
    pause(0.1, 0.22);
    click();
}

void Walkthrough::click_menu_card(std::size_t slot) {
    click_menu_point(menu_layout().card(slot).center(), menu_.page() * kinetra::MenuLayout::page_size + slot);
}

void Walkthrough::click_menu_page(bool forward) {
    const auto layout = menu_layout();
    click_menu_point((forward ? layout.next_page : layout.previous_page).center(), std::nullopt);
}

void Walkthrough::click_listed_card(std::size_t card) {
    constexpr auto page_size = kinetra::MenuLayout::page_size;
    while (menu_.page() != card / page_size) {
        click_menu_page(card / page_size > menu_.page());
        pause(0.3, 0.5);
    }
    click_menu_card(card % page_size);
}

void Walkthrough::click_menu_button(kinetra::FooterButton button) {
    if (!menu_.shows(button))
        throw std::runtime_error("The menu page shows no such button");
    const auto layout = menu_layout();
    click_menu_point(
        (button == kinetra::FooterButton::launcher ? layout.launcher_button : layout.exit_button).center(),
        std::nullopt);
}

void Walkthrough::toggle_debug_menu() {
    input_.press(Key::shift);
    wait(chord_lead_seconds);
    input_.press(Key::control);
    wait(click_seconds);
    input_.release(Key::shift).release(Key::control);
    frame();
}

void Walkthrough::click_row(std::string_view label) {
    const auto rows = session().debug_rows();
    const float into = std::min(kinetra::text_width(label) / 2, 34.f);
    const auto row = kinetra_lab::debug_row(rows, label);
    click_at(
        kinetra_lab::debug_row_point(viewport(), rows, label, DebugMenu::label_left(rows[row].depth) + into));
}

void Walkthrough::step_row(std::string_view label, bool up, int times) {
    const auto rows = session().debug_rows();
    move_to(kinetra_lab::debug_row_point(viewport(), rows, label,
                                         (up ? DebugMenu::increase_left : DebugMenu::decrease_left) +
                                             DebugMenu::stepper_width / 2));
    pause(0.1, 0.22);
    for (int i = 0; i < times; ++i) {
        click();
        wait(step_click_seconds);
    }
}

void Walkthrough::open_settings(std::size_t sim_lines, std::size_t debug_lines) {
    tap({Key::control});
    panel_ = std::make_shared<PanelMirror>(sim_lines, debug_lines, viewport());
}

void Walkthrough::click_setting(std::string_view label) {
    if (!panel_)
        throw std::logic_error("The walkthrough clicked a settings row without an open panel");
    const Vec2 point =
        panel_->screen(64, panel_->overlay.row_y(kinetra_lab::settings_row(label, 0, true)) + 3);
    click_at(point);
    panel_->click(point);
}

void Walkthrough::click_settings_action(float x) {
    if (!panel_)
        throw std::logic_error("The walkthrough clicked a settings button without an open panel");
    click_at(panel_->screen(x, panel_->overlay.actions_y() + 3));
    panel_.reset();
}
}
