#include "capture/tour/narration.h"

#include <kinetra/runtime/bitmap_text.h>

#include <algorithm>
#include <cmath>
#include <iomanip>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace capture {
namespace {
/// Characters a second the tour counts on: the voices tried speak fifteen to nineteen. A voice
/// that is faster leaves a short silence after a line; one that is slower would still speak
/// when the next line starts, which the voice tool refuses (tour_voice.py).
constexpr double characters_per_second = 15;
/// The breath between two lines, and the shortest time kept for any line.
constexpr double breath_seconds = 0.35, shortest_line_seconds = 1;

bool printable_ascii(std::string_view text) {
    return std::ranges::all_of(text, [](char c) { return c >= ' ' && c <= '~'; });
}

/// `text` as a JSON string. Callers hold printable ASCII, so only two characters need an escape.
std::string json_string(std::string_view text) {
    std::string out{'"'};
    for (const char c : text) {
        if (c == '"' || c == '\\')
            out += '\\';
        out += c;
    }
    return out + '"';
}

/// `frame` in seconds with three decimals, which holds a frame of any common rate.
std::string seconds(long frame, int frames_per_second) {
    std::ostringstream out;
    out << std::fixed << std::setprecision(3) << static_cast<double>(frame) / frames_per_second;
    return out.str();
}
} // namespace

double speech_seconds(std::string_view text) {
    return std::max(shortest_line_seconds,
                    static_cast<double>(text.size()) / characters_per_second + breath_seconds);
}

bool drawable(std::string_view text) {
    return std::ranges::all_of(text,
                               [](char c) { return c == ' ' || kinetra::glyph(c) != kinetra::Glyph{}; });
}

Narration::Narration(int frames_per_second) : frames_per_second_(frames_per_second) {
    if (frames_per_second <= 0)
        throw std::invalid_argument("A narration needs a positive frame rate");
}

void Narration::begin_chapter(long frame, std::string title, std::string summary, Audience audience) {
    if (title.empty() || !drawable(title))
        throw std::invalid_argument("The bitmap font cannot draw the chapter title \"" + title + '"');
    if (!printable_ascii(summary))
        throw std::invalid_argument("The summary of chapter \"" + title + "\" is not printable ASCII");
    if (!chapters_.empty() && frame < chapters_.back().frame)
        throw std::logic_error("Chapter \"" + title + "\" starts before the chapter ahead of it");
    chapters_.push_back({frame, std::move(title), audience, std::move(summary)});
}

long Narration::speak(long frame, std::string text) {
    if (text.empty() || !printable_ascii(text))
        throw std::invalid_argument("A spoken line is empty or not printable ASCII: \"" + text + '"');
    if (frame < voice_free_)
        throw std::logic_error("The voice still speaks when this line starts: \"" + text + '"');
    const auto frames = static_cast<long>(std::ceil(speech_seconds(text) * frames_per_second_));
    lines_.push_back({frame, frames, std::move(text)});
    voice_free_ = frame + frames;
    return frames;
}

Transcript Narration::partial(long frames) const {
    return {frames_per_second_, frames, chapters_, lines_};
}

Transcript Narration::finish(long frames) const {
    if (static_cast<int>(chapters_.size()) < fewest_chapters)
        throw std::runtime_error("A chapter list needs at least " + std::to_string(fewest_chapters) +
                                 " chapters; the tour has " + std::to_string(chapters_.size()));
    if (chapters_.front().frame != 0)
        throw std::runtime_error("The first chapter, \"" + chapters_.front().title +
                                 "\", does not start at the video's first frame");
    const auto shortest = static_cast<long>(std::ceil(shortest_chapter_seconds * frames_per_second_));
    for (std::size_t i = 0; i < chapters_.size(); ++i) {
        const long end = i + 1 < chapters_.size() ? chapters_[i + 1].frame : frames;
        if (end - chapters_[i].frame < shortest)
            throw std::runtime_error("Chapter \"" + chapters_[i].title + "\" is shorter than " +
                                     std::to_string(static_cast<int>(shortest_chapter_seconds)) +
                                     " seconds, so the chapter list would not show");
    }
    if (voice_free_ > frames)
        throw std::runtime_error("The voice still speaks when the video ends: \"" + lines_.back().text + '"');
    return partial(frames);
}

std::string to_json(const Transcript &transcript) {
    const int rate = transcript.frames_per_second;
    std::ostringstream out;
    out << "{\n  \"frames_per_second\": " << rate << ",\n  \"frames\": " << transcript.frames
        << ",\n  \"chapters\": [";
    for (std::size_t i = 0; i < transcript.chapters.size(); ++i) {
        const auto &chapter = transcript.chapters[i];
        out << (i ? ",\n" : "\n") << "    {\"frame\": " << chapter.frame
            << ", \"seconds\": " << seconds(chapter.frame, rate)
            << ", \"title\": " << json_string(chapter.title) << ", \"audience\": "
            << (chapter.audience == Audience::programmers ? "\"programmers\"" : "\"everyone\"")
            << ", \"summary\": " << json_string(chapter.summary) << '}';
    }
    out << "\n  ],\n  \"lines\": [";
    for (std::size_t i = 0; i < transcript.lines.size(); ++i) {
        const auto &line = transcript.lines[i];
        out << (i ? ",\n" : "\n") << "    {\"frame\": " << line.frame
            << ", \"seconds\": " << seconds(line.frame, rate)
            << ", \"slot_seconds\": " << seconds(line.frames, rate)
            << ", \"text\": " << json_string(line.text) << '}';
    }
    out << "\n  ]\n}\n";
    return out.str();
}
} // namespace capture
