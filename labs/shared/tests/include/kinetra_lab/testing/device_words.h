#pragma once

#include <kinetra/runtime/settings_view.h>
#include <kinetra/view/ui/explain.h>

#include <regex>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace kinetra_lab::testing {

inline std::vector<std::string> device_words(std::string_view text) {
    static const std::regex any_case(R"(\b(wasd|arrow keys?|gamepads?|(joy)?sticks?)\b)", std::regex::icase);
    static const std::regex capitals(R"(\bARROWS?\b)");
    std::vector<std::string> found;
    const std::string line(text);
    for (const auto *pattern : {&any_case, &capitals})
        for (auto match = std::sregex_iterator(line.begin(), line.end(), *pattern);
             match != std::sregex_iterator(); ++match)
            found.push_back(match->str());
    return found;
}

inline std::vector<std::string> texts_of(const kinetra::ui::ExplainCard &card) {
    return {card.id, card.title, card.what, card.why, card.try_this, card.source};
}

inline std::vector<std::string> texts_of(const std::vector<kinetra::SettingsRow> &rows) {
    std::vector<std::string> texts;
    for (const auto &row : rows)
        std::visit(
            [&texts](const auto &each) {
                if constexpr (requires { each.label; })
                    texts.push_back(each.label);
                if constexpr (requires { each.lines; })
                    texts.insert(texts.end(), each.lines.begin(), each.lines.end());
                if constexpr (requires { each.info; })
                    texts.push_back(each.info);
            },
            row);
    return texts;
}

}
