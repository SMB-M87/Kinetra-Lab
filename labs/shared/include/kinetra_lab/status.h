#pragma once

#include <kinetra/runtime/ui/status_strip.h>
#include <kinetra/view/ui/theme.h>

#include <algorithm>
#include <cctype>
#include <iomanip>
#include <sstream>
#include <string>
#include <string_view>

namespace kinetra_lab {

inline std::string sentence_case(std::string_view text) {
    std::string result(text);
    if (std::any_of(result.begin(), result.end(), [](unsigned char c) { return std::islower(c) != 0; }))
        return result;
    bool first = true;
    for (auto &c : result) {
        const auto letter = static_cast<unsigned char>(c);
        if (!std::isalpha(letter))
            continue;
        c = static_cast<char>(first ? std::toupper(letter) : std::tolower(letter));
        first = false;
    }
    return result;
}

inline kinetra::ui::StatusItem ups_item(double reached, double set) {
    std::ostringstream rates;
    rates << std::fixed << std::setprecision(0) << reached << " / " << set;
    kinetra::ui::StatusItem item{"UPS", rates.str()};
    item.meter = set > 0 ? reached / set : 0;
    return item;
}

inline kinetra::ui::StatusItem running_item(const kinetra::ui::Theme &theme, bool running) {
    return {"", running ? "Running" : "Paused", running ? theme.colors.on : theme.colors.dim};
}

}
