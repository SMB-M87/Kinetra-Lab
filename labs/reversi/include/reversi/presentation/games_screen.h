#pragma once

#include "reversi/ladder.h"
#include "reversi/opponents.h"
#include "reversi/presentation/game_files.h"
#include "reversi/replay.h"
#include "reversi/review.h"

#include <kinetra/runtime/ui/frame.h>
#include <kinetra/runtime/ui/widgets.h>
#include <kinetra/view/ui/layout.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace reversi {
inline constexpr std::string_view games_label = "YOUR GAMES";
inline constexpr std::string_view games_card = "reversi.hud.games";

struct GamesLayout {
    kinetra::ui::Rect leave{}, filter{};
    kinetra::ui::Rect list{}, limit{};
    kinetra::ui::Rect board{};
    kinetra::ui::Rect about{}, chart{};
    std::array<kinetra::ui::Rect, 4> steps{};
    kinetra::ui::Rect ladder{};
    bool beside{};
};
GamesLayout games_layout(kinetra::Vec2 viewport);

std::string game_lines(const SavedGame &game);
std::string step_line(const Replay &replay, const MatchSettings &settings);
std::string judgement_line(const Replay &replay, const Review &review);
std::string costliest_line(const Match &match, const Review &review);
std::string totals_line(const Ladder &ladder, std::optional<Opponent> opponent);

struct DiscChart {
    std::span<const Position> positions;
    Side human{Side::black};
    Opponent opponent{Opponent::random};
    std::size_t step{};
    const Review *review{};
};
kinetra::ui::Rect chart_plot(const kinetra::ui::Frame &frame, kinetra::ui::Rect area);
void draw_disc_chart(kinetra::ui::Frame &frame, kinetra::ui::Rect area, const DiscChart &chart);

class GamesScreen {
  public:
    static constexpr std::size_t list_lines = 3;

    explicit GamesScreen(std::vector<SavedGame> games, bool waiting = false,
                         std::string_view first_shown = {});

    struct Press {
        bool leave{};
        bool pressed{};
    };
    Press frame(kinetra::ui::Frame &frame, const GamesLayout &layout, const Ladder &ladder, bool live,
                bool pointed = true);

    void look_back();

    std::optional<Opponent> filter() const { return filter_; }
    const std::vector<std::size_t> &listed() const { return listed_; }
    const SavedGame *shown() const;
    const std::optional<Replay> &replay() const { return replay_; }
    const Review *review() const;

  private:
    void show_only(std::optional<Opponent> opponent);
    std::optional<Opponent> next_filter() const;
    void show_selected();
    bool step_buttons(kinetra::ui::Frame &frame, const GamesLayout &layout, bool live, bool pointed);
    bool seek_on_chart(kinetra::ui::Frame &frame, kinetra::ui::Rect area, bool live);
    bool costliest_button(kinetra::ui::Frame &frame, kinetra::ui::Rect area, bool live, bool pointed);
    void mark_better(kinetra::ui::Frame &frame, kinetra::ui::Rect area) const;
    void draw_rows(kinetra::ui::Frame &frame, kinetra::ui::Rect area,
                   const kinetra::ui::ListState &list) const;
    void draw_words(kinetra::ui::Frame &frame, const GamesLayout &layout, const Ladder &ladder) const;

    std::vector<SavedGame> games_;
    std::vector<std::optional<Review>> reviews_;
    std::optional<std::size_t> reviewed_;
    bool waiting_{};
    std::optional<Opponent> filter_;
    std::vector<std::size_t> listed_;
    std::vector<std::string> rows_;
    kinetra::ui::ListState list_;
    std::optional<std::uint64_t> chart_finger_;
    std::optional<Replay> replay_;
};
}
