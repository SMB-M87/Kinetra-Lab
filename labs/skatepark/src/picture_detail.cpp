#include "skatepark/picture_detail.h"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <utility>

namespace skatepark {
namespace {

constexpr double slow_frame = 0.030, too_slow_for_mid = 0.045, too_slow_while_shading = 0.047;
constexpr double gap = 1, before_a_gap = 0.5;
constexpr double warm_up_seconds = 0.5, window_seconds = 2;
constexpr int warm_up_frames = 5, slow_windows_to_step = 2;
constexpr std::size_t window_frames = 12;
constexpr double helped = 0.85;
constexpr double notice_seconds = 6;

double median_of(std::vector<double> &times) {
    const auto middle = std::next(times.begin(), static_cast<std::ptrdiff_t>((times.size() - 1) / 2));
    std::ranges::nth_element(times, middle);
    return *middle;
}

}

void PictureDetail::frame(double elapsed, const DetailFrame &seen) {
    const double before = std::exchange(previous_, elapsed);
    const bool was_away = elapsed > gap && before < before_a_gap;
    if (seen.reads && !was_away && notice_ != DetailNotice::none) {
        notice_left_ -= elapsed;
        if (notice_left_ <= 0)
            notice_ = DetailNotice::none;
    }
    const bool other_work = std::exchange(shading_, seen.shading) != seen.shading;
    if (rests_)
        return;
    if (!seen.counts || other_work || !(elapsed > 0) || was_away) {
        warm_up();
        return;
    }
    if (warm_frames_ < warm_up_frames || warm_seconds_ < warm_up_seconds) {
        ++warm_frames_;
        warm_seconds_ += elapsed;
        return;
    }
    window_.push_back(elapsed);
    window_seconds_ += elapsed;
    if (window_.size() < window_frames || window_seconds_ < window_seconds)
        return;
    const double median = median_of(window_);
    window_.clear();
    window_seconds_ = 0;
    judge(median);
}

void PictureDetail::choose(DetailLevel level) {
    level_ = level;
    notice_ = DetailNotice::none;
    rests_ = true;
}

void PictureDetail::warm_up() {
    warm_frames_ = slow_windows_ = 0;
    warm_seconds_ = window_seconds_ = 0;
    window_.clear();
}

void PictureDetail::judge(double median) {
    if (level_ == DetailLevel::low) {
        if (shading_ && !before_shading_)
            return;
        rests_ = true;
        if (shading_ == before_shading_ && median > helped * before_)
            change(came_from_, DetailNotice::put_back);
        return;
    }
    if (median <= (shading_ ? too_slow_while_shading : slow_frame)) {
        slow_windows_ = 0;
        descends_ = descends_ && median > slow_frame;
        return;
    }
    if (++slow_windows_ < slow_windows_to_step)
        return;
    if (!std::exchange(descends_, true)) {
        came_from_ = level_;
        before_ = median;
        before_shading_ = shading_;
    }
    const bool mid_is_enough = !shading_ && level_ == DetailLevel::full && median <= too_slow_for_mid;
    change(mid_is_enough ? DetailLevel::mid : DetailLevel::low, DetailNotice::lowered);
}

void PictureDetail::change(DetailLevel level, DetailNotice notice) {
    level_ = level;
    notice_ = notice;
    notice_left_ = notice_seconds;
    warm_up();
}

}
