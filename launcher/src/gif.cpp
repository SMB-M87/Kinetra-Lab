#include "launcher/gif.h"

#include "launcher/my_data.h"

#include <kinetra/film/gif.h>
#include <kinetra/runtime/debug_menu.h>
#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/ui/draw.h>
#include <kinetra/runtime/ui/widgets.h>
#include <kinetra/view/input.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <exception>
#include <filesystem>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace launcher {
namespace {

std::string seconds_text(std::size_t frames, double frames_per_second) {
    const auto seconds = std::max(1L, std::lround(static_cast<double>(frames) / frames_per_second));
    return seconds == 1 ? "second" : std::to_string(seconds) + " seconds";
}

std::string shown_path(const std::filesystem::path &path, const std::filesystem::path &home) {
    auto shown = path.lexically_normal();
    if (!home.empty()) {
        const auto inside = shown.lexically_relative(home.lexically_normal());
        if (!inside.empty() && *inside.begin() != "..")
            shown = std::filesystem::path("~") / inside;
    }
    return kinetra_lab::utf8_text(shown.make_preferred().u8string());
}

GifNote not_saved(std::string text) {
    return {GifNote::Kind::refused, "GIF not saved", std::move(text)};
}

}

std::filesystem::path home_folder() {
#if defined(_WIN32) || defined(__EMSCRIPTEN__)
    return {};
#else
    const char *home = std::getenv("HOME");
    return home ? kinetra_lab::utf8_path(home) : std::filesystem::path{};
#endif
}

kinetra::FrameHistorySettings gif_history() {
    kinetra::FrameHistorySettings settings;
#ifdef __EMSCRIPTEN__
    settings.bytes = web_gif_history_bytes;
    settings.frames_per_second = web_gif_frames_per_second;
#endif
    return settings;
}

struct GifSaver::Writing {
    Writing(kinetra::KeptFrames kept, std::string file, std::string length, int delay)
        : frames(std::move(kept)), name(std::move(file)), seconds(std::move(length)),
          writer(out, frames.front()->width(), frames.front()->height(), delay) {}

    kinetra::KeptFrames frames;
    std::string name, seconds;
    std::ostringstream out;
    kinetra::GifWriter writer;
};

GifSaver::GifSaver(GifPlace place, double frames_per_second, std::size_t most_bytes)
    : place_(std::move(place)), frames_per_second_(frames_per_second), most_bytes_(most_bytes) {
    if (!place_.store)
        throw std::invalid_argument("A GIF needs the run's store");
    if (!(frames_per_second_ > 0))
        throw std::invalid_argument("A GIF needs a frame rate");
}

GifSaver::~GifSaver() = default;

bool GifSaver::keeps() const {
    return place_.page || dynamic_cast<const kinetra_lab::FolderStore *>(place_.store.get());
}

GifNote GifSaver::start(kinetra::KeptFrames frames, std::chrono::system_clock::time_point now) {
    if (busy())
        return {GifNote::Kind::saving, "Still saving", "The GIF before this one is not finished yet."};
    if (!keeps())
        return not_saved("This run keeps nothing: it was started with --data memory, or no data folder was "
                         "found.");
    if (frames.empty())
        return not_saved("There is nothing to save yet. Try again in a moment.");
    constexpr double hundredths = 100;
    auto seconds = seconds_text(frames.size(), frames_per_second_);
    const auto delay = static_cast<int>(std::max(1L, std::lround(hundredths / frames_per_second_)));
    writing_ = std::make_unique<Writing>(
        std::move(frames), kinetra_lab::time_stamp(now) + "-" + place_.lab + ".gif", seconds, delay);
    return {GifNote::Kind::saving, "Saving the last " + std::move(seconds), "The game goes on."};
}

std::optional<GifNote> GifSaver::write_frame() {
    if (!writing_)
        return std::nullopt;
    auto &writing = *writing_;
    const auto next = writing.writer.frames();
    const auto frame = std::exchange(writing.frames.at(next), nullptr);
    writing.writer.frame(frame->rgba());
    const bool last = next + 1 == writing.frames.size();
    if (last)
        writing.writer.finish();
    if (static_cast<std::size_t>(writing.out.tellp()) > most_bytes_) {
        writing_.reset();
        return not_saved("It grew larger than " +
                         std::to_string(most_bytes_ / kinetra_lab::budgets::megabyte) + " MB.");
    }
    if (!last)
        return std::nullopt;
    const auto bytes = std::move(writing.out).str();
    auto note = hand_over(bytes);
    writing_.reset();
    return note;
}

GifNote GifSaver::hand_over(const std::string &bytes) const {
    const auto budget = kinetra_lab::budgets::gifs();
    kinetra_lab::HandoutPlace place{.page = place_.page.get()};
    if (!place.page) {
        const auto &folder = dynamic_cast<const kinetra_lab::FolderStore &>(*place_.store);
        place.folder = folder.root() / budget.prefix;
        place.folder_name = "the data folder";
    }
    const auto handed = kinetra_lab::hand_out({writing_->name, bytes, "image/gif"}, place);
    if (handed.refused)
        return not_saved(handed.note);
    const auto size = kept_size(bytes.size());
    if (place.page)
        return {GifNote::Kind::saved, "Last " + writing_->seconds + " downloaded",
                writing_->name + ", " + size + ". Look in your downloads."};
    try {
        kinetra_lab::trim(*place_.store, budget,
                          budget.prefix + kinetra_lab::utf8_text(handed.path.filename().u8string()));
    } catch (const std::exception &) {
        return {GifNote::Kind::saved, "Last " + writing_->seconds + " saved as a GIF",
                shown_path(handed.path, place_.home) + ", " + size + ". Older GIFs could not be cleared."};
    }
    return {GifNote::Kind::saved, "Last " + writing_->seconds + " saved as a GIF",
            shown_path(handed.path, place_.home) + ", " + size};
}

GifNoteLayout gif_note_layout(const kinetra::ui::Theme &theme, kinetra::Vec2 viewport, const GifNote &note) {
    namespace ui = kinetra::ui;
    constexpr float margin = 8, top = 30, widest = 430, padding = 14, mark_size = 10, text_left = 36,
                    line_pitch = 15;
    GifNoteLayout layout;
    const float scale = layout.scale = kinetra::DebugMenu::scale(viewport);
    const float width = std::max(std::min(widest * scale, viewport.x - 2 * margin), text_left * scale);
    const float room = std::max(width / scale - text_left - padding, 1.f);
    layout.lines = ui::wrap_text(theme, ui::TextRole::small, note.text, room);
    layout.line_height = line_pitch * scale;
    const float text_top = top + padding * scale;
    const float below = text_top + static_cast<float>(layout.lines.size()) * layout.line_height +
                        ui::text_height(theme, ui::TextRole::small) * scale;
    layout.panel = {{margin, top}, {width, below + padding * scale - top}};
    layout.mark = {{margin + padding * scale, layout.panel.center().y - mark_size * scale / 2},
                   kinetra::Vec2{mark_size, mark_size} * scale};
    layout.title = {margin + text_left * scale, text_top};
    return layout;
}

void draw_gif_note(kinetra::Runtime &runtime, const GifNote &note) {
    namespace ui = kinetra::ui;
    const auto &theme = ui::overlay_theme(runtime);
    const auto &colors = theme.colors;
    const auto layout = gif_note_layout(theme, runtime.camera.viewport, note);
    ui::draw_frame(runtime, layout.panel, ui::panel_frame(theme), layout.scale);
    const auto mark = note.kind == GifNote::Kind::saved     ? colors.on
                      : note.kind == GifNote::Kind::refused ? colors.warning
                                                            : colors.dim;
    ui::draw_frame(runtime, layout.mark, {.fill = mark}, layout.scale);
    ui::draw_text(runtime, theme, ui::TextRole::small, note.title, layout.title, layout.scale, colors.bright);
    auto at = layout.title;
    for (const auto &line : layout.lines) {
        at.y += layout.line_height;
        ui::draw_text(runtime, theme, ui::TextRole::small, line, at, layout.scale, colors.dim);
    }
}

WithGif::WithGif(std::unique_ptr<kinetra::Session> lab, GifPlace place,
                 std::shared_ptr<kinetra_lab::GifPress> press)
    : lab_(std::move(lab)), press_(std::move(press)), saver_(std::move(place)) {
    if (!lab_ || !press_)
        throw std::invalid_argument("WithGif needs a lab session and the GIF button's press");
}

WithGif::~WithGif() {
    try {
        while (saver_.busy())
            static_cast<void>(saver_.write_frame());
        if (runtime_)
            runtime_->history().keep(std::nullopt);
    } catch (const std::exception &) {
        return;
    }
}

void WithGif::show(GifNote note) {
    note_ = std::move(note);
    note_left_ = note_seconds;
}

void WithGif::advance(double elapsed, const kinetra::Input &input, kinetra::Camera2D &camera) {
    lab_->advance(elapsed, input, camera);
    const bool pressed = press_->take();
    asked_ = asked_ || pressed || input.hit(kinetra::Key::f9);
    if (note_ && !saver_.busy()) {
        note_left_ -= elapsed;
        if (note_left_ <= 0)
            note_.reset();
    }
}

void WithGif::render(kinetra::Runtime &runtime) {
    runtime_ = &runtime;
    auto &history = runtime.history();
    if (saver_.keeps())
        history.keep(gif_history());
    if (std::exchange(asked_, false))
        show(saver_.start(history.frames(), std::chrono::system_clock::now()));
    else if (auto done = saver_.write_frame())
        show(std::move(*done));
    if (note_)
        runtime.draw_over([&runtime, note = *note_] { draw_gif_note(runtime, note); });
    lab_->render(runtime);
}

}
