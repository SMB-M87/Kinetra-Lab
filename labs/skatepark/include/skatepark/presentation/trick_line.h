#pragma once

#include "skatepark/rider.h"

#include <string>

namespace skatepark {

inline constexpr float trick_is_new_seconds = 2;

class TrickLine {
  public:
    void ticked(const Rider &rider, const RideEvents &events);

    const std::string &text() const { return text_; }
    bool is_new() const { return !text_.empty() && seconds_ < trick_is_new_seconds; }

  private:
    std::string text_;
    float seconds_{};
};

}
