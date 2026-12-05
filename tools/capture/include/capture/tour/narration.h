#pragma once
// What the tour tells besides its picture: the chapters of the video and the lines a voice
// speaks, each with the frame it starts at. The video's description and its voice track are
// made from this list, so their times are those of the picture.
#include <string>
#include <string_view>
#include <vector>

namespace capture {
/// Who a chapter is for. A chapter for programmers names the algorithm, the choice and the
/// code; the video's chapter list marks it, so other viewers can skip it.
enum class Audience { everyone, programmers };

/// One chapter of the video.
struct Chapter {
    /// The frame the chapter starts at.
    long frame{};
    /// Its line in the video's chapter list, such as "Demo: a world that walks".
    std::string title;
    Audience audience{};
    /// What the description says about it: what is shown and why, in a sentence or two.
    std::string summary;
};

/// One line the voice speaks.
struct SpokenLine {
    /// The frame the voice starts at, and the frames kept free for the line.
    long frame{}, frames{};
    std::string text;
};

/// The transcript of a played tour: its chapters and spoken lines.
struct Transcript {
    int frames_per_second{};
    /// Frames of the whole video.
    long frames{};
    std::vector<Chapter> chapters;
    std::vector<SpokenLine> lines;
};

/// A video platform shows a chapter list only when it starts at the video's first frame, has
/// at least this many chapters, and none is shorter than this many seconds.
inline constexpr int fewest_chapters = 3;
inline constexpr double shortest_chapter_seconds = 10;

/// Seconds kept free for a voice to speak `text`: its characters at fifteen a second, the pace
/// of the slowest voice tried, plus a breath, so a voice ends before the next line starts. The
/// estimate counts characters, so `text` spells numbers out. At least one second.
double speech_seconds(std::string_view text);

/// Whether the engine's bitmap font draws every character of `text`; a space counts.
bool drawable(std::string_view text);

/// Collects the chapters and spoken lines while a tour plays.
///
/// The tour reports each with the frame it is at; the narration keeps them in order and
/// knows when the voice is free again. Frames count from 0 and never go back.
class Narration {
  public:
    /// `frames_per_second` of the video. Throws std::invalid_argument when it is not positive.
    explicit Narration(int frames_per_second);

    /// The first frame at which the voice has finished every line so far.
    long voice_free() const { return voice_free_; }
    /// Starts a chapter at `frame`. Throws std::invalid_argument for a title the bitmap font
    /// cannot draw or text that is not printable ASCII, and std::logic_error when `frame` lies
    /// before the previous chapter's.
    void begin_chapter(long frame, std::string title, std::string summary, Audience audience);
    /// The voice speaks `text` from `frame`. Returns the frames kept free for the line.
    /// Throws std::invalid_argument for text that is empty or not printable ASCII, and
    /// std::logic_error when the voice is still speaking at `frame`.
    long speak(long frame, std::string text);
    /// The transcript of a tour of `frames` frames. Throws std::runtime_error when its chapters
    /// would not show as a chapter list: fewer than fewest_chapters, a first one that does not
    /// start at frame 0, or one shorter than shortest_chapter_seconds; and when a line ends
    /// after the video.
    Transcript finish(long frames) const;
    /// What was collected so far, unchecked: for a tour cut short on purpose.
    Transcript partial(long frames) const;

  private:
    int frames_per_second_;
    long voice_free_{};
    std::vector<Chapter> chapters_;
    std::vector<SpokenLine> lines_;
};

/// `transcript` as JSON for the tools that write the description and the voice track: an object
/// with `frames_per_second`, `frames`, `chapters` (each `frame`, `seconds`, `title`,
/// `audience` "everyone" or "programmers", `summary`) and `lines` (each `frame`, `seconds`,
/// `slot_seconds`, `text`), in the order of the video.
std::string to_json(const Transcript &transcript);
} // namespace capture
