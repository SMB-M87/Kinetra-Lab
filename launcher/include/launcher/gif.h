#pragma once

#include "kinetra_lab/gif_button.h"
#include "kinetra_lab/storage.h"

#include <kinetra/runtime/frame_history.h>
#include <kinetra/runtime/session.h>
#include <kinetra/view/ui/layout.h>
#include <kinetra/view/ui/theme.h>

#include <chrono>
#include <cstddef>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace launcher {

inline constexpr std::size_t web_gif_history_bytes = 80 * kinetra_lab::budgets::megabyte;
inline constexpr double web_gif_frames_per_second = 10;

[[nodiscard]] kinetra::FrameHistorySettings gif_history();

struct GifNote {
    enum class Kind { saving, saved, refused };
    Kind kind{Kind::saving};
    std::string title{};
    std::string text{};
};

struct GifPlace {
    std::shared_ptr<kinetra_lab::Store> store{};
    std::shared_ptr<kinetra_lab::PageFiles> page{};
    std::string lab{};
    std::filesystem::path home{};
};

[[nodiscard]] std::filesystem::path home_folder();

class GifSaver {
  public:
    explicit GifSaver(GifPlace place, double frames_per_second = gif_history().frames_per_second,
                      std::size_t most_bytes = kinetra_lab::budgets::gif_bytes);
    GifSaver(const GifSaver &) = delete;
    GifSaver &operator=(const GifSaver &) = delete;
    ~GifSaver();

    [[nodiscard]] bool keeps() const;
    [[nodiscard]] bool busy() const { return writing_ != nullptr; }
    [[nodiscard]] GifNote start(kinetra::KeptFrames frames, std::chrono::system_clock::time_point now);
    [[nodiscard]] std::optional<GifNote> write_frame();

  private:
    struct Writing;

    [[nodiscard]] GifNote hand_over(const std::string &bytes) const;

    GifPlace place_;
    double frames_per_second_;
    std::size_t most_bytes_;
    std::unique_ptr<Writing> writing_;
};

struct GifNoteLayout {
    kinetra::ui::Rect panel;
    kinetra::ui::Rect mark;
    kinetra::Vec2 title;
    std::vector<std::string> lines;
    float line_height{};
    float scale{1};
};

[[nodiscard]] GifNoteLayout gif_note_layout(const kinetra::ui::Theme &theme, kinetra::Vec2 viewport,
                                            const GifNote &note);
void draw_gif_note(kinetra::Runtime &runtime, const GifNote &note);

class WithGif final : public kinetra::Session {
  public:
    static constexpr double note_seconds = 5;

    WithGif(std::unique_ptr<kinetra::Session> lab, GifPlace place,
            std::shared_ptr<kinetra_lab::GifPress> press);
    WithGif(const WithGif &) = delete;
    WithGif &operator=(const WithGif &) = delete;
    ~WithGif() override;

    void advance(double elapsed, const kinetra::Input &input, kinetra::Camera2D &camera) override;
    void render(kinetra::Runtime &runtime) override;
    std::string title() override { return lab_->title(); }
    kinetra::SessionRequest request() const override { return lab_->request(); }
    bool close_on_escape() const override { return lab_->close_on_escape(); }

    [[nodiscard]] const std::optional<GifNote> &note() const { return note_; }
    [[nodiscard]] kinetra::Session &lab() const { return *lab_; }

  private:
    void show(GifNote note);

    std::unique_ptr<kinetra::Session> lab_;
    std::shared_ptr<kinetra_lab::GifPress> press_;
    GifSaver saver_;
    kinetra::Runtime *runtime_{};
    std::optional<GifNote> note_;
    double note_left_{};
    bool asked_{};
};

}
