#pragma once

#include <vector>

namespace skatepark {

enum class DetailLevel { full, mid, low, count };

enum class DetailNotice { none, lowered, put_back };

struct DetailFrame {
    bool counts{}, shading{}, reads{};
};

class PictureDetail {
  public:
    void frame(double elapsed, const DetailFrame &seen);
    void choose(DetailLevel level);

    DetailLevel level() const { return level_; }
    DetailNotice notice() const { return notice_; }

  private:
    void warm_up();
    void judge(double median);
    void change(DetailLevel level, DetailNotice notice);

    DetailLevel level_{DetailLevel::full}, came_from_{DetailLevel::full};
    DetailNotice notice_{DetailNotice::none};
    double notice_left_{}, previous_{}, before_{};
    double warm_seconds_{}, window_seconds_{};
    int warm_frames_{}, slow_windows_{};
    std::vector<double> window_;
    bool shading_{}, before_shading_{}, descends_{}, rests_{};
};

}
