#pragma once

#include "evo/application.h"
#include "evo/presentation/hand_controls.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/ui/frame.h>
#include <kinetra/view/ui/layout.h>
#include <kinetra/view/ui/theme.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

namespace evo {

struct StatisticsSheet;

float rule_share(LiveRule rule, float value);
bool rules_changed(const Application &application);

struct RuleSlider {
    kinetra::ui::Rect grip, track;
    kinetra::Vec2 at(float share) const;
};

struct RulePanel {
    bool sheet{};
    kinetra::ui::Rect bounds, reset, close;
    kinetra::Vec2 title{};
    std::array<RuleSlider, live_rules.size()> sliders{};
    const RuleSlider &slider(LiveRule rule) const { return sliders.at(static_cast<std::size_t>(rule)); }
};
inline constexpr float rule_panel_width = 320, rule_panel_height = 236, rule_knob = 9;
std::optional<kinetra::ui::Rect> rules_button(const Application &application, kinetra::Vec2 viewport);
std::optional<RulePanel> rule_panel(const Application &application, kinetra::Vec2 viewport,
                                    const HandControls *controls, const kinetra::ui::Theme &theme,
                                    const std::optional<StatisticsSheet> &sheet);
std::optional<RulePanel> rule_panel(const Application &application, kinetra::Vec2 viewport,
                                    const HandControls *controls, const kinetra::ui::Theme &theme);
kinetra::ui::Rect rule_mark(const RulePanel &panel, const Application &application, LiveRule rule);
void toggle_rules(Application &application, kinetra::Vec2 viewport, const HandControls *controls,
                  const kinetra::ui::Theme &theme);
void keep_one_sheet(Application &application, kinetra::Vec2 viewport, const HandControls *controls);

class RuleGrips {
  public:
    void follow(kinetra::Input &input, Application &application, const std::optional<RulePanel> &panel);
    void take(kinetra::Input &input, Application &application, const RulePanel &panel, bool fingers,
              const std::function<bool(kinetra::Vec2)> &covered);
    void press_keys(const kinetra::Input &input, Application &application);
    void forget_keys() { chosen_.reset(); }
    std::optional<LiveRule> chosen() const { return chosen_; }

  private:
    struct Grip {
        std::optional<std::uint64_t> touch;
        LiveRule rule{};
        float beside{};
        bool moves{true};
    };
    std::vector<Grip> grips_;
    std::optional<LiveRule> chosen_;
    float wheel_{};

    bool grab(Application &application, const RulePanel &panel, std::optional<std::uint64_t> touch,
              kinetra::Vec2 at);
};

void draw_rules_button(kinetra::Runtime &runtime, const Application &application,
                       const HandControls *controls);
void draw_rule_panel(kinetra::Runtime &runtime, const Application &application, const HandControls *controls,
                     std::optional<LiveRule> chosen);
void explain_rules_button(kinetra::ui::Frame &frame, const Application &application, kinetra::Vec2 viewport);
void explain_rule_panel(kinetra::ui::Frame &frame, const Application &application, kinetra::Vec2 viewport,
                        const HandControls *controls);

}
