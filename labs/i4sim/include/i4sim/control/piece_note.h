#pragma once
#include "i4sim/control/floor_draft.h"

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace i4sim {
struct PieceNote {
    std::string title, detail, shorter;
    bool warns{true};
    bool operator==(const PieceNote &) const = default;
};

struct NoteFacts {
    PieceKind kind{};
    std::vector<OrderForecast> orders;
    bool takes_over{}, broken{};
    std::vector<std::string> stations{};
};

std::string short_name(std::string_view name);
PieceNote note_about(const NoteFacts &facts);
std::optional<PieceNote> piece_note(const FloorDraft &draft);
}
