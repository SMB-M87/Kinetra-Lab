#pragma once

#include "evo/application.h"
#include "evo/presentation/hand_controls.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/ui/frame.h>
#include <kinetra/view/ui/layout.h>
#include <kinetra/view/ui/theme.h>

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace evo {

struct StatisticsSheet;

struct TopBar {
    bool two_rows{};
    float bottom{};
    std::array<kinetra::ui::Rect, 2> views{};
    std::vector<kinetra::Aabb> chips;
    kinetra::Aabb title{};
    std::optional<kinetra::ui::Rect> cinema;
};
TopBar top_bar(const Application &application, kinetra::Vec2 viewport);
float chrome_bottom(const Application &application, kinetra::Vec2 viewport);

enum class BarButton : std::uint8_t { statistics, cinema, rules, play, lab };
std::optional<BarButton> bar_button_at(const Application &application, kinetra::Vec2 at, float minimum,
                                       kinetra::Vec2 viewport, const HandControls *controls,
                                       const kinetra::ui::Theme &theme);

std::vector<SeeLayer> see_row_layers(const Application &application);

struct GroundLegend {
    kinetra::ui::Rect bounds;
    std::vector<kinetra::Vec2> marks;
};

struct SeeRow {
    bool strip{};
    kinetra::ui::Rect bounds;
    kinetra::Vec2 label{};
    std::vector<kinetra::ui::Rect> buttons;
    float longest_scroll{};
    std::optional<GroundLegend> ground;
};
std::optional<SeeRow> see_row(const Application &application, kinetra::Vec2 viewport,
                              const HandControls *controls, const kinetra::ui::Theme &theme);
std::optional<SeeRow> see_row(const Application &application, kinetra::Vec2 viewport,
                              const HandControls *controls, const std::optional<StatisticsSheet> &sheet);
void scroll_see_row(Application &application, float pixels, kinetra::Vec2 viewport,
                    const HandControls *controls, const kinetra::ui::Theme &theme);

struct LabPanel {
    bool sheet{}, tabbed{}, kept{};
    kinetra::ui::Rect bounds, close;
    kinetra::Vec2 title{};
    std::array<kinetra::ui::Rect, lab_tab_count> tabs{};
    std::optional<kinetra::ui::Rect> follow, rename, keep, name_field, goal;
    std::optional<std::array<kinetra::ui::Rect, 4>> bars;
    std::vector<kinetra::ui::Rect> relations;
    std::optional<kinetra::ui::Rect> brain;
};
inline constexpr float lab_panel_width = 340, lab_panel_height = 640, lab_sheet_height = 244;
std::optional<kinetra::ui::Rect> lab_sheet_room(const Application &application, kinetra::Vec2 viewport);
std::optional<LabPanel> lab_panel(const Application &application, kinetra::Vec2 viewport,
                                  const HandControls *controls, const kinetra::ui::Theme &theme);
std::optional<LabPanel> lab_panel(const Application &application, kinetra::Vec2 viewport,
                                  const HandControls *controls, const kinetra::ui::Theme &theme,
                                  const std::optional<StatisticsSheet> &sheet);
std::string creature_title(const Application &application, const Creature &creature);
std::string lab_panel_title(const Application &application, const Creature &creature, float width);
struct RelationName {
    std::string words;
    std::optional<std::uint32_t> id{};
    bool lit{};
    float scale{1};
    kinetra::ui::Rect bounds{};
};
struct RelationRow {
    std::string_view label, card;
    kinetra::Color color;
    kinetra::ui::Rect bounds;
    std::vector<RelationName> names;
};
std::vector<RelationRow> relation_rows(const Application &application, const LabPanel &panel);
float thumb_floor(const Application &application, kinetra::Vec2 viewport, const HandControls *controls,
                  const kinetra::ui::Theme &theme);

struct LabPress {
    bool taken{};
    std::optional<View> view{};
    std::optional<SeeLayer> see{};
    std::optional<LabTab> tab{};
    std::optional<std::uint32_t> visit{};
    bool close{}, follow{}, rename{}, keep{}, rules{}, reset_rules{};
};
LabPress press_lab(const Application &application, kinetra::Vec2 at, float minimum, kinetra::Vec2 viewport,
                   const HandControls *controls, const kinetra::ui::Theme &theme);
bool on_lab_chrome(const Application &application, kinetra::Vec2 at, kinetra::Vec2 viewport,
                   const HandControls *controls, const kinetra::ui::Theme &theme);

void draw_view_switch(kinetra::Runtime &runtime, const Application &application);
void draw_see_row(kinetra::Runtime &runtime, const Application &application, const HandControls *controls);
void draw_lab_panel(kinetra::Runtime &runtime, const Application &application, const HandControls *controls,
                    std::optional<std::string_view> name_draft);

void explain_view_switch(kinetra::ui::Frame &frame, const Application &application, kinetra::Vec2 viewport);
void explain_see_row(kinetra::ui::Frame &frame, const Application &application, kinetra::Vec2 viewport,
                     const HandControls *controls);
void explain_lab_panel(kinetra::ui::Frame &frame, const Application &application, kinetra::Vec2 viewport,
                       const HandControls *controls, bool naming);

}
