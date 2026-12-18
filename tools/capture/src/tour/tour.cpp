#include "capture/tour/tour.h"
#include "launcher/school_wait.h"

#include <kinetra/runtime/debug_menu.h>
#include <kinetra/simulation/random.h>
#include <kinetra_lab/debug.h>
#include <kinetra_lab/session.h>
#include <kinetra_lab/settings.h>

#include <algorithm>
#include <cmath>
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

constexpr double frame_seconds = 1.0 / tour_frames_per_second;
/// How long a button stays down in a click, and a key in the second half of Shift+Ctrl.
constexpr double click_seconds = 0.09, chord_lead_seconds = 0.1;
/// A click ring grows from the first to the second radius while it fades.
constexpr double ring_seconds = 0.45;
constexpr float ring_start_radius = 7, ring_end_radius = 30, ring_thickness = 3;
constexpr Color left_ring{1, 1, 1}, right_ring{1, 0.6f, 0.2f};
/// Seconds a keycap takes to fade after its key is released, and a caption to fade in or out.
constexpr double keycap_fade_seconds = 0.45, caption_fade_seconds = 0.25;
/// Share of the remaining way the pointer covers per frame while it tracks a moving target,
/// and the longest step it takes then, in pixels.
constexpr float tracking_gain = 0.22f, tracking_step = 34;
/// Distance at which the pointer counts as being on a target it follows, in pixels.
constexpr float on_target = 3;
/// Frames between two notches of the wheel.
constexpr int frames_per_notch = 5;
/// Seconds between two clicks on a `[-]` or `[+]` button.
constexpr double step_click_seconds = 0.17;

/// Captions: text size, distance from the top edge, padding of the backdrop.
constexpr int caption_scale = 3, title_scale = 8;
constexpr float caption_top = 22, caption_padding = 14, title_padding = 36;
constexpr float backdrop_alpha = 0.68f;
/// Where a title's top edge sits, as a fraction of the picture's height: below the middle,
/// which the launcher's menu, its EXIT button and the settings panel occupy.
constexpr float title_height_fraction = 0.79f;
/// Keycaps: distance of the row from the bottom edge and between two caps.
constexpr float keycap_bottom = 22, keycap_gap = 10;
/// A term line sits below the caption, smaller and in the color of what is for programmers.
constexpr int term_scale = 2;
constexpr float term_top = 84, term_padding = 9;
constexpr Color accent{1, 0.74f, 0.25f};
/// A chapter's card: a band across the picture with the title on it, and how long it stays.
constexpr int card_scale = 6, card_mark_scale = 3;
constexpr float card_center_fraction = 0.44f, card_height = 210, card_alpha = 0.86f;
constexpr double card_seconds = 3.4;
constexpr std::string_view programmers_mark = "FOR PROGRAMMERS";
/// The chapter's name in the lower right corner: text size and distance from the edges.
constexpr int corner_scale = 2;
constexpr float corner_margin = 22, corner_padding = 8;
/// A slide: how dark the picture behind it gets, where its heading and lines sit, and how
/// fast it and each of its lines fade in.
constexpr float slide_brightness = 0.05f;
constexpr int slide_heading_scale = 6, slide_line_scale = 3;
constexpr float slide_left = 250, slide_heading_top = 190, slide_first_line_top = 330, slide_line_step = 74;
constexpr double slide_fade_seconds = 0.4;

/// The keys the tour shows as caps, in the order of the row, with their labels.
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
    return std::max(1, static_cast<int>(std::lround(seconds * tour_frames_per_second)));
}

/// `text` on a dark backdrop, centered on x `center` with its top at `top`.
void draw_caption(Canvas &canvas, std::string_view text, float center, float top, int scale, float padding,
                  float strength) {
    const auto width = static_cast<float>(text_width(text, scale));
    const auto height = static_cast<float>(glyph_height * scale);
    fill(canvas, {center - width / 2 - padding, top - padding}, {width + 2 * padding, height + 2 * padding},
         {0, 0, 0, backdrop_alpha * strength});
    draw_text(canvas, text, {center - width / 2, top}, scale, {1, 1, 1, strength});
}
} // namespace

struct Tour::PanelMirror {
    bool statistics{}, debug{}, frame_times{};
    kinetra::Accessibility accessibility;
    kinetra::SoundSettings sound;
    SettingsOverlay overlay;
    kinetra::Camera2D camera;
    kinetra::SyntheticInput input;
    /// The lab's own action rows after MY DATA's, which the tour has none of.
    std::size_t actions;

    PanelMirror(std::size_t sim_lines, std::size_t debug_lines, Vec2 viewport, std::size_t action_rows)
        : overlay(rows(sim_lines, debug_lines, action_rows)), actions(action_rows) {
        camera.viewport = viewport;
        overlay.update(input.tap(Key::control).next_frame(), camera);
    }
    std::vector<kinetra::SettingsRow> rows(std::size_t sim_lines, std::size_t debug_lines,
                                           std::size_t action_rows) {
        return kinetra_lab::settings_rows(
            statistics, debug, frame_times, accessibility, sound, std::vector<std::string>(sim_lines, "LINE"),
            // settings_rows adds the two lines every application shares.
            std::vector<std::string>(debug_lines > 2 ? debug_lines - 2 : 0, "LINE"),
            std::vector<kinetra::ActionRow>(action_rows, kinetra::ActionRow{"ACTION", [] {}}));
    }
    /// Screen position of panel point {x, y}.
    Vec2 screen(float x, float y) const { return overlay.screen_point(camera.viewport, {x, y}); }
    /// Applies the click the session's panel got at `point`, so sections open here too.
    void click(Vec2 point) { overlay.update(input.move_to(point).click().next_frame(), camera); }
};

Tour::Tour(kinetra::Runtime &runtime, FrameSink sink, std::uint32_t seed)
    : runtime_(runtime), sink_(std::move(sink)), host_(launcher::applications(capture_options())),
      menu_(host_.choices()), random_(seed), pointer_(runtime.camera.viewport * 0.5f + Vec2{260, 200}),
      scene_(static_cast<int>(runtime.camera.viewport.x), static_cast<int>(runtime.camera.viewport.y)),
      canvas_(scene_) {
    // read_frame() takes each picture from the frame that end() read back.
    runtime_.reader().read_back(true);
}

kinetra_lab::Session &Tour::session() {
    auto *running = dynamic_cast<kinetra_lab::Session *>(launcher::shown(host_.session()));
    if (!running)
        throw std::logic_error("The tour asked for its session while the launcher menu shows");
    return *running;
}

void Tour::step(const Input &input) {
    auto &camera = runtime_.camera;
    if (!host_.session()) {
        if (const auto selection = menu_.update(input, camera.viewport)) {
            host_.start(*selection, camera);
            // Evo's founders go to school on a thread: the tour films their world, never the
            // wait, so its frames do not depend on the thread's pace.
            if (auto *wait = dynamic_cast<launcher::SchoolWait *>(host_.session()))
                wait->finish(camera);
            run_every_due_tick(launcher::shown(host_.session()));
        }
        finished_ = menu_.exit_requested();
    } else if (host_.step(frame_seconds, input, camera, menu_) == kinetra::SessionStep::exit) {
        // The step run_launcher takes: a session that asks for the menu or its configurations
        // is gone before the menu draws, with the menu on the page of what ran.
        finished_ = true;
    }
    if (finished_)
        return;
    if (host_.session())
        host_.session()->render(runtime_);
    else
        menu_.draw(runtime_);
    read_frame();
}

void Tour::read_frame() {
    const auto &frame = runtime_.reader().frame();
    // The canvas has the window's logical size; with display scaling the drawable is larger.
    if (frame.width != scene_.width || frame.height != scene_.height)
        throw std::runtime_error("The tour needs a drawable of the window's size, without display scaling");
    // Both run top-down; the canvas has no alpha, and the window is opaque.
    for (std::size_t pixel = 0; pixel < scene_.rgb.size() / 3; ++pixel)
        std::copy_n(frame.rgba.data() + pixel * 4, 3, scene_.rgb.data() + pixel * 3);
}

void Tour::draw_overlays() {
    canvas_ = scene_;
    const auto width = static_cast<float>(canvas_.width), height = static_cast<float>(canvas_.height);
    for (const auto &ring : rings_) {
        const auto progress = static_cast<float>(ring.age / ring_seconds);
        Color color = ring.color;
        color.a = 1 - progress;
        draw_ring(canvas_, ring.center, ring_start_radius + (ring_end_radius - ring_start_radius) * progress,
                  ring_thickness, color);
    }
    if (caption_strength_ > 0 && !shown_caption_.empty())
        draw_caption(canvas_, shown_caption_, width / 2, caption_top + caption_padding, caption_scale,
                     caption_padding, static_cast<float>(caption_strength_));
    if (term_strength_ > 0 && !term_.empty()) {
        const auto strength = static_cast<float>(term_strength_);
        const auto text_wide = static_cast<float>(text_width(term_, term_scale));
        fill(canvas_, {width / 2 - text_wide / 2 - term_padding, term_top - term_padding},
             {text_wide + 2 * term_padding, static_cast<float>(glyph_height * term_scale) + 2 * term_padding},
             {0, 0, 0, backdrop_alpha * strength});
        draw_text(canvas_, term_, {width / 2 - text_wide / 2, term_top}, term_scale,
                  {accent.r, accent.g, accent.b, strength});
    }
    if (title_strength_ > 0 && !title_.empty())
        draw_caption(canvas_, title_, width / 2, height * title_height_fraction, title_scale, title_padding,
                     static_cast<float>(title_strength_));
    // The chapter's name stays in the lower right corner, the one no application draws in.
    if (!chapter_title_.empty() && slide_strength_ == 0) {
        const auto text_high = static_cast<float>(glyph_height * corner_scale);
        const auto name_wide = static_cast<float>(text_width(chapter_title_, corner_scale));
        const auto mark_wide =
            chapter_for_programmers_ ? static_cast<float>(text_width(programmers_mark, corner_scale)) : 0;
        const float box_wide = std::max(name_wide, mark_wide) + 2 * corner_padding;
        const float box_high =
            (chapter_for_programmers_ ? 2 * text_high + corner_padding : text_high) + 2 * corner_padding;
        const Vec2 corner{width - corner_margin - corner_inset_ - box_wide,
                          height - corner_margin - box_high};
        fill(canvas_, corner, {box_wide, box_high}, {0, 0, 0, backdrop_alpha});
        float y = corner.y + corner_padding;
        if (chapter_for_programmers_) {
            draw_text(canvas_, programmers_mark, {corner.x + corner_padding, y}, corner_scale, accent);
            y += text_high + corner_padding;
        }
        draw_text(canvas_, chapter_title_, {corner.x + corner_padding, y}, corner_scale, {1, 1, 1, 0.9f});
    }
    if (slide_strength_ > 0)
        draw_slide();
    // A slide has the chapter's name as its heading, so the card gives way as the slide comes.
    if (card_strength_ * (1 - slide_strength_) > 0)
        draw_chapter_card();
    // The keys that are down, or were a moment ago, as a centered row of caps.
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
    if (brightness_ < 1)
        dim(canvas_, brightness_);
}

void Tour::draw_slide() {
    const auto strength = static_cast<float>(slide_strength_);
    dim(canvas_, 1 - (1 - slide_brightness) * strength);
    draw_text(canvas_, slide_heading_, {slide_left, slide_heading_top}, slide_heading_scale,
              {accent.r, accent.g, accent.b, strength});
    float top = slide_first_line_top;
    for (const auto &line : slide_lines_) {
        draw_text(canvas_, line.text, {slide_left, top}, slide_line_scale,
                  {1, 1, 1, strength * static_cast<float>(line.strength)});
        top += slide_line_step;
    }
}

void Tour::draw_chapter_card() {
    const auto strength = static_cast<float>(card_strength_ * (1 - slide_strength_));
    const auto width = static_cast<float>(canvas_.width);
    const float top = static_cast<float>(canvas_.height) * card_center_fraction - card_height / 2;
    fill(canvas_, {0, top}, {width, card_height}, {0, 0, 0, card_alpha * strength});
    const auto title_high = static_cast<float>(glyph_height * card_scale);
    const auto mark_high = static_cast<float>(glyph_height * card_mark_scale);
    // The mark sits above the title, and the two are centered in the band together.
    const float gap = 26;
    float y = top + (card_height - title_high - (chapter_for_programmers_ ? mark_high + gap : 0)) / 2;
    if (chapter_for_programmers_) {
        draw_text(canvas_, programmers_mark,
                  {(width - static_cast<float>(text_width(programmers_mark, card_mark_scale))) / 2, y},
                  card_mark_scale, {accent.r, accent.g, accent.b, strength});
        y += mark_high + gap;
    }
    draw_text(canvas_, chapter_title_,
              {(width - static_cast<float>(text_width(chapter_title_, card_scale))) / 2, y}, card_scale,
              {1, 1, 1, strength});
}

Input Tour::state() const {
    kinetra::SyntheticInput copy = input_;
    return copy.next_frame();
}

void Tour::frame() {
    // An edge happens once; what is held stays for the next frame.
    const Input input = input_.move_to(pointer_).next_frame();
    // After EXIT nothing runs any more; the last picture stays, for a fade-out.
    if (!finished_)
        step(input);
    draw_overlays();
    sink_(canvas_);
    ++frames_;

    for (auto &ring : rings_)
        ring.age += frame_seconds;
    std::erase_if(rings_, [](const Ring &ring) { return ring.age >= ring_seconds; });
    const auto key_fade = static_cast<float>(frame_seconds / keycap_fade_seconds);
    for (std::size_t key = 0; key < key_count; ++key)
        key_glow_[key] = input.held[key] ? 1 : std::max(0.f, key_glow_[key] - key_fade);
    wheel_glow_ = std::max(0.f, wheel_glow_ - key_fade);
    // A new caption waits until the old one has faded.
    const double caption_fade = frame_seconds / caption_fade_seconds;
    if (shown_caption_ != caption_) {
        caption_strength_ = std::max(0.0, caption_strength_ - caption_fade);
        if (caption_strength_ == 0)
            shown_caption_ = caption_;
    } else if (!caption_.empty())
        caption_strength_ = std::min(1.0, caption_strength_ + caption_fade);
    title_remaining_ = std::max(0.0, title_remaining_ - frame_seconds);
    title_strength_ = title_remaining_ > 0 ? std::min(1.0, title_strength_ + caption_fade)
                                           : std::max(0.0, title_strength_ - caption_fade);
    term_remaining_ = std::max(0.0, term_remaining_ - frame_seconds);
    term_strength_ = term_remaining_ > 0 ? std::min(1.0, term_strength_ + caption_fade)
                                         : std::max(0.0, term_strength_ - caption_fade);
    card_remaining_ = std::max(0.0, card_remaining_ - frame_seconds);
    card_strength_ = card_remaining_ > 0 ? std::min(1.0, card_strength_ + caption_fade)
                                         : std::max(0.0, card_strength_ - caption_fade);
    const double slide_fade = frame_seconds / slide_fade_seconds;
    slide_strength_ = slide_shown_ ? std::min(1.0, slide_strength_ + slide_fade)
                                   : std::max(0.0, slide_strength_ - slide_fade);
    for (auto &line : slide_lines_)
        line.strength = std::min(1.0, line.strength + slide_fade);
}

void Tour::wait(double seconds) {
    for (int i = frames_for(seconds); i > 0; --i)
        frame();
}

void Tour::pause(double shortest, double longest) {
    wait(shortest + (longest - shortest) * static_cast<double>(kinetra::uniform_unit(random_)));
}

void Tour::play(double seconds, const std::function<void(int frame)> &before) {
    const int frames = frames_for(seconds);
    for (int i = 0; i < frames; ++i) {
        before(i);
        frame();
    }
}

void Tour::fade_in(double seconds) {
    const int frames = frames_for(seconds);
    for (int i = 1; i <= frames; ++i) {
        brightness_ = static_cast<float>(i) / static_cast<float>(frames);
        frame();
    }
}

void Tour::fade_out(double seconds) {
    const int frames = frames_for(seconds);
    for (int i = frames - 1; i >= 0; --i) {
        brightness_ = static_cast<float>(i) / static_cast<float>(frames);
        frame();
    }
}

void Tour::move_to(Vec2 point) {
    const PointerPath path = plan_pointer_path(pointer_, point, random_);
    const int frames = static_cast<int>(std::ceil(path.duration * tour_frames_per_second));
    for (int i = 1; i <= frames; ++i) {
        pointer_ = path.at(i * frame_seconds);
        frame();
    }
    pointer_ = point;
}

void Tour::aim_at(Vec2 point) {
    const Vec2 way = (point - pointer_) * tracking_gain;
    const float distance = kinetra::length(way);
    pointer_ += distance > tracking_step ? way * (tracking_step / distance) : way;
}

void Tour::press_mouse(bool down) {
    const bool is_down = state().mouse_down;
    if (down && !is_down)
        input_.press_button(MouseButton::left);
    else if (!down && is_down)
        input_.release_button(MouseButton::left);
}

void Tour::press_button(bool right) {
    const auto button = right ? MouseButton::right : MouseButton::left;
    input_.press_button(button);
    rings_.push_back({pointer_, 0, right ? right_ring : left_ring});
    wait(click_seconds);
    input_.release_button(button);
    frame();
}

void Tour::click() {
    press_button(false);
}

void Tour::right_click() {
    press_button(true);
}

void Tour::click_at(Vec2 point) {
    move_to(point);
    pause(0.1, 0.22);
    click();
}

void Tour::click_on(const std::function<Vec2()> &target, double longest) {
    for (int i = frames_for(longest); i > 0; --i) {
        const Vec2 goal = target();
        if (kinetra::length(goal - pointer_) <= on_target)
            break;
        aim_at(goal);
        frame();
    }
    // A target that kept ahead of the pointer is reached with one more planned move rather
    // than a jump, which would give the script away.
    if (kinetra::length(target() - pointer_) > on_target)
        move_to(target());
    click();
}

void Tour::scroll(int notches) {
    for (int i = 0; i < std::abs(notches); ++i) {
        input_.scroll(notches > 0 ? 1.f : -1.f);
        wheel_up_ = notches > 0;
        wheel_glow_ = 1;
        for (int rest = 0; rest < frames_per_notch; ++rest)
            frame();
    }
}

void Tour::set_held(std::initializer_list<Key> keys) {
    const Input now = state();
    for (std::size_t key = 0; key < key_count; ++key) {
        const bool wanted = std::ranges::find(keys, static_cast<Key>(key)) != keys.end();
        if (wanted && !now.held[key])
            input_.press(static_cast<Key>(key));
        else if (!wanted && now.held[key])
            input_.release(static_cast<Key>(key));
    }
}

void Tour::hold(std::initializer_list<Key> keys, double seconds) {
    for (const Key key : keys)
        input_.press(key);
    wait(seconds);
    for (const Key key : keys)
        input_.release(key);
    // The frame of the release: the settings panel acts on it.
    frame();
}

void Tour::caption(std::string text) {
    caption_ = std::move(text);
}

void Tour::title(std::string text, double seconds) {
    title_ = std::move(text);
    title_remaining_ = seconds;
}

void Tour::term(std::string text, double seconds) {
    if (!drawable(text))
        throw std::invalid_argument("The bitmap font cannot draw the term line \"" + text + '"');
    term_ = std::move(text);
    term_remaining_ = seconds;
}

void Tour::slide(std::string heading) {
    if (!drawable(heading))
        throw std::invalid_argument("The bitmap font cannot draw the slide heading \"" + heading + '"');
    slide_heading_ = std::move(heading);
    slide_lines_.clear();
    slide_shown_ = true;
}

void Tour::slide_line(std::string text) {
    if (!slide_shown_)
        throw std::logic_error("The tour added a line without a slide");
    if (!drawable(text))
        throw std::invalid_argument("The bitmap font cannot draw the slide line \"" + text + '"');
    slide_lines_.push_back({std::move(text), 0});
}

void Tour::end_slide() {
    slide_shown_ = false;
}

void Tour::chapter(std::string title, std::string summary, Audience audience) {
    listen();
    narration_.begin_chapter(frames_, title, std::move(summary), audience);
    chapter_title_ = std::move(title);
    chapter_for_programmers_ = audience == Audience::programmers;
    card_remaining_ = card_seconds;
}

void Tour::say(std::string text) {
    listen();
    narration_.speak(frames_, std::move(text));
}

void Tour::listen() {
    while (frames_ < narration_.voice_free())
        frame();
}

kinetra::MenuLayout Tour::menu_layout(std::size_t cards) const {
    return in_menu() ? menu_.layout(viewport()) : kinetra::MenuLayout(viewport(), cards);
}

void Tour::click_menu_point(Vec2 target, std::optional<std::size_t> card) {
    // A card's overlay is wider than its card, stays while the pointer is on it and takes a
    // click before the cards and page arrows below it. A pointer that travels across a card
    // reaches its target under that card's overlay, so it comes from the window's edge above or
    // below the target instead, past every overlay.
    const Vec2 edge{target.x, target.y < viewport().y / 2 ? 1.f : viewport().y - 1};
    const auto covered = [&] {
        const auto overlay = menu_.overlay(viewport());
        return overlay && overlay->panel.contains(target) && menu_.overlay_card() != card;
    };
    // i4sim's blueprint screen shows no overlay to the tour: always from the edge there.
    if (!in_menu())
        move_to(edge);
    move_to(target);
    if (in_menu() && covered()) {
        move_to(edge);
        move_to(target);
        if (covered())
            throw std::runtime_error("The tour cannot reach a point of the menu from under a card's overlay");
    }
    pause(0.1, 0.22);
    click();
}

void Tour::click_menu_card(std::size_t slot, std::size_t cards) {
    click_menu_point(menu_layout(cards).card(slot).center(),
                     in_menu() ? std::optional(menu_.page() * kinetra::MenuLayout::page_size + slot)
                               : std::nullopt);
}

void Tour::click_menu_page(bool forward, std::size_t cards) {
    const auto layout = menu_layout(cards);
    click_menu_point((forward ? layout.next_page : layout.previous_page).center(), std::nullopt);
}

void Tour::click_listed_card(std::size_t card, std::size_t cards) {
    if (!in_menu())
        throw std::logic_error("The tour turns the pages of the launcher's menu only");
    constexpr auto page_size = kinetra::MenuLayout::page_size;
    while (menu_.page() != card / page_size) {
        click_menu_page(card / page_size > menu_.page(), cards);
        pause(0.3, 0.5);
    }
    click_menu_card(card % page_size, cards);
}

void Tour::click_menu_button(kinetra::FooterButton button, std::size_t cards) {
    if (!in_menu() && !session().status().starts_with("Loadscreen"))
        throw std::runtime_error("The tour clicked a menu button while a session runs outside i4sim's "
                                 "blueprint screen: " +
                                 session().title() + ", under the caption \"" + shown_caption_ + "\"");
    // i4sim's blueprint screen is a menu with LAUNCHER on every page.
    if (in_menu() && !menu_.shows(button))
        throw std::runtime_error("The menu page shows no such button");
    const auto layout = menu_layout(cards);
    click_menu_point(
        (button == kinetra::FooterButton::launcher ? layout.launcher_button : layout.exit_button).center(),
        std::nullopt);
}

void Tour::toggle_debug_menu() {
    // Shift goes down first and Ctrl joins it, as a hand presses the two.
    input_.press(Key::shift);
    wait(chord_lead_seconds);
    input_.press(Key::control);
    wait(click_seconds);
    input_.release(Key::shift).release(Key::control);
    frame();
}

void Tour::click_row(std::string_view label) {
    const auto rows = session().debug_rows();
    // On the label's text, a little into it, where a hand would aim.
    const float into = std::min(kinetra::text_width(label) / 2, 34.f);
    const auto row = kinetra_lab::debug_row(rows, label);
    click_at(
        kinetra_lab::debug_row_point(viewport(), rows, label, DebugMenu::label_left(rows[row].depth) + into));
}

void Tour::step_row(std::string_view label, bool up, int times) {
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

void Tour::open_settings(std::size_t sim_lines, std::size_t debug_lines, std::size_t actions) {
    tap({Key::control});
    panel_ = std::make_shared<PanelMirror>(sim_lines, debug_lines, viewport(), actions);
}

void Tour::click_setting(std::string_view label) {
    if (!panel_)
        throw std::logic_error("The tour clicked a settings row without an open panel");
    // On the row's label, right of its mark.
    const Vec2 point =
        panel_->screen(64, panel_->overlay.row_y(kinetra_lab::settings_row(label, panel_->actions)) + 3);
    click_at(point);
    panel_->click(point);
}

void Tour::click_settings_action(float x) {
    if (!panel_)
        throw std::logic_error("The tour clicked a settings button without an open panel");
    click_at(panel_->screen(x, panel_->overlay.actions_y() + 3));
    panel_.reset();
}
} // namespace capture
