#pragma once

#include "evo/application.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/view/ui/layout.h>
#include <kinetra/view/ui/theme.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace evo {

struct Lives {
    std::uint64_t starved{}, aged{}, caught{}, alive{};
    std::uint64_t total() const { return starved + aged + caught + alive; }
};
Lives lives_of(const World &world);
std::string count_text(std::uint64_t count);
std::string duration_text(double seconds);

enum class LifeEnd : std::uint8_t { starved, aged, caught, alive };
kinetra::Color life_color(LifeEnd end);
kinetra::Color life_mark_color(LifeEnd end);
struct LifePart {
    LifeEnd end{};
    std::uint64_t count{};
    kinetra::ui::Rect bar, label;
    bool inside{};
};

enum class Built : std::uint8_t {
    camps,
    fires,
    huts,
    fields,
    carts,
    kilns,
    metal,
    engines,
    mines,
    wedges,
    rift,
};
struct BuiltIcon {
    Built built{};
    std::string value;
    kinetra::ui::Rect icon, cell;
    bool lit{};
};

struct ShareRing {
    kinetra::Vec2 center;
    float radius{}, width{}, share{};
    kinetra::Color color;
};

struct LivingCurve {
    kinetra::ui::Rect bounds;
    std::vector<kinetra::Vec2> living, hunters;
};

struct PictureText {
    std::string words;
    kinetra::ui::Rect rect;
    float size{};
    kinetra::Color color;
};

struct PictureCard {
    kinetra::ui::Rect rect;
    std::string_view card;
};

struct StatisticsPicture {
    kinetra::ui::Rect bounds;
    float scale{};
    bool wide{};
    kinetra::ui::Rect band;
    std::vector<LifePart> parts;
    std::optional<LivingCurve> curve;
    std::vector<ShareRing> rings;
    std::vector<BuiltIcon> icons;
    std::vector<PictureText> texts;
    std::vector<PictureCard> cards;
};

inline constexpr float statistics_smallest_scale = 1, statistics_largest_growth = 1.5f;

StatisticsPicture statistics_picture(const Application &application, const kinetra::ui::Theme &theme,
                                     kinetra::ui::Rect room, float scale, float wanted_height);
void draw_statistics_picture(kinetra::Runtime &runtime, const kinetra::ui::Theme &theme,
                             const StatisticsPicture &picture);

}
