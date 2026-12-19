#pragma once
#include <string>
#include <string_view>
#include <vector>

namespace capture {
enum class Audience { everyone, programmers };

struct Chapter {
    long frame{};
    std::string title;
    Audience audience{};
    std::string summary;
};

struct SpokenLine {
    long frame{}, frames{};
    std::string text;
};

struct Transcript {
    int frames_per_second{};
    long frames{};
    std::vector<Chapter> chapters;
    std::vector<SpokenLine> lines;
};

inline constexpr int fewest_chapters = 3;
inline constexpr double shortest_chapter_seconds = 10;

double speech_seconds(std::string_view text);

bool drawable(std::string_view text);

class Narration {
  public:
    explicit Narration(int frames_per_second);

    long voice_free() const { return voice_free_; }
    void begin_chapter(long frame, std::string title, std::string summary, Audience audience);
    long speak(long frame, std::string text);
    Transcript finish(long frames) const;
    Transcript partial(long frames) const;

  private:
    int frames_per_second_;
    long voice_free_{};
    std::vector<Chapter> chapters_;
    std::vector<SpokenLine> lines_;
};

std::string to_json(const Transcript &transcript);
}
