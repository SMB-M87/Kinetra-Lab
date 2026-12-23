#include "skatepark/presentation/trick_line.h"

#include "skatepark/feel.h"

namespace skatepark {
namespace {

std::string with_a_capital(std::string text) {
    if (!text.empty() && text.front() >= 'a' && text.front() <= 'z')
        text.front() = static_cast<char>(text.front() - 'a' + 'A');
    return text;
}

}

void TrickLine::ticked(const Rider &rider, const RideEvents &events) {
    seconds_ += feel::tick_seconds;
    if (!events.trick_landed)
        return;
    const auto &last = rider.state().tricks.last;
    const bool both = events.grind_landed && *events.grind_landed != last;
    text_ = with_a_capital((both ? name(*events.grind_landed) + " + " : "") + name(last));
    seconds_ = 0;
}

}
