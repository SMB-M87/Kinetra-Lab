#include "evo/presentation/documentary_view.h"

#include "drawing.h"
#include "evo/picking.h"
#include "evo/presentation/births_deaths.h"
#include "evo/presentation/births_deaths_look.h"
#include "evo/presentation/lab_view.h"
#include "evo/presentation/newcomer_view.h"
#include "evo/presentation/presentation.h"
#include "evo/presentation/zoom_bar.h"
#include "world_drawing.h"

#include <kinetra/runtime/debug_menu.h>
#include <kinetra/runtime/ui/draw.h>
#include <kinetra/runtime/ui/widgets.h>
#include <kinetra/simulation/physics.h>
#include <kinetra/view/actions.h>
#include <kinetra/view/ui/placement.h>
#include <kinetra/view/ui/touch_target.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <limits>
#include <string_view>
#include <utility>

namespace evo {
namespace ui = kinetra::ui;
using kinetra::Aabb;
using kinetra::Vec2;
using ui::Rect;
using ui::TextRole;

namespace {
constexpr std::string_view caption_card = "evo.cinema.caption", cinema_card = "evo.hud.cinema";
constexpr TextRole caption_role = TextRole::heading;
constexpr float edge = 6, line_step = 1.55f, name_clearance = 3, least_reach = 22;
constexpr float swap_gain = 0.5f, parent_step = 24, parent_margin = 4;
constexpr std::array<float, 6> gaps{70, 45, 20, 8, 110, 160};
constexpr float share_above = 0.6f, crossing = 4000, rounding_clearance = 1.f / 256;

using Lines = std::vector<std::string>;

struct Reader {
    const ui::Theme &theme;
    float scale{};
    float widest(const Lines &lines) const {
        float width = 0;
        for (const auto &line : lines)
            width = std::max(width, ui::text_width(theme, caption_role, line) * scale);
        return width;
    }
    Lines fitted(Scene scene, float room) const {
        auto lines = caption_lines(scene);
        const auto longest = [&]() -> std::string & {
            auto &parent =
                scene.other_name.size() >= scene.second_name.size() ? scene.other_name : scene.second_name;
            return scene.subject_name.size() >= parent.size() ? scene.subject_name : parent;
        };
        while (widest(lines) > room && longest().size() >= 3) {
            auto &name = longest();
            name.erase(name.size() - (name.back() == '.' ? 2 : 1));
            name += '.';
            lines = caption_lines(scene);
        }
        return lines;
    }
};

float shared_area(const Rect &one, const Rect &other) {
    const float width = std::min(one.right(), other.right()) - std::max(one.left(), other.left());
    const float height = std::min(one.bottom(), other.bottom()) - std::max(one.top(), other.top());
    return std::max(0.f, width) * std::max(0.f, height);
}

float shared_area(const Rect &box, std::span<const Rect> others) {
    float area = 0;
    for (const auto &other : others)
        area += shared_area(box, other);
    return area;
}

Rect around(Vec2 center, float reach) {
    return {center - Vec2{reach, reach}, Vec2{reach, reach} * 2};
}

bool crosses(const CaptionLine &line, std::span<const Rect> places) {
    return std::ranges::any_of(places, [&](const Rect &place) {
        return kinetra::swept_box_overlaps(line.from, line.to, {},
                                           kinetra::box_body({place.corner, place.corner + place.size}));
    });
}

struct Pixels {
    const kinetra::SceneCamera &eye;
    std::optional<Vec2> at(Vec2 ground, float height = 0) const {
        return eye.screen(kinetra::at_height(ground, height));
    }
    float of(Vec2 ground, float length) const {
        return length * eye.pixels_per_unit(kinetra::at_height(ground, 0));
    }
};

std::optional<Rect> body_place(const FallenBody &body, const Pixels &pixels) {
    std::optional<Aabb> area;
    const auto take = [&](Vec2 point, float reach) {
        if (const auto at = pixels.at(point)) {
            const auto part = Aabb{*at, *at}.expanded({reach, reach});
            area = area ? area->merged(part) : part;
        }
    };
    const float reach = body.half_width + births_deaths_look::leg_length * body.radius;
    for (const auto end : body.core())
        take(end, pixels.of(end, reach));
    if (body.mark)
        for (const auto end : {body.mark->center - body.mark->right - body.mark->up,
                               body.mark->center + body.mark->right + body.mark->up})
            take(end, pixels.of(end, body.mark->width));
    return area ? std::optional(rect_of(*area)) : std::nullopt;
}

bool body_of(const Story &story, std::uint32_t id) {
    return (story.kind == StoryKind::caught || story.kind == StoryKind::died_in_night) ? story.other == id
                                                                                       : story.subject == id;
}

void add_births_and_deaths(CaptionRoom &room, const Application &application, const kinetra::SceneCamera &eye,
                           const ShownScene &shown) {
    const auto &story = shown.scene->story;
    const Pixels pixels{eye};
    const auto floor = visible_floor(eye);
    for (const auto &body : fallen_bodies(application, eye, floor))
        if (const auto place = body_place(body, pixels))
            (body_of(story, body.carcass.id) ? room.taken : room.better_seen).push_back(*place);
    const auto *subject = shown.subject;
    const auto own = story.kind == StoryKind::birth && subject
                         ? std::optional(application.drawn(*subject).position)
                         : std::nullopt;
    for (const auto &child : young_children(application, floor)) {
        const auto at = pixels.at(child.at);
        if (!at)
            continue;
        auto &places = own && child.at == *own ? room.taken : room.better_seen;
        if (child.ring)
            places.push_back(around(*at, pixels.of(child.at, births_deaths_look::ring_radius)));
        for (const auto &line : child.parents) {
            const auto parent = pixels.at(line.from);
            if (!parent)
                continue;
            places.push_back(
                around(*parent, pixels.of(line.from, application.world().settings().creature_radius)));
            const auto steps = 1 + static_cast<int>(kinetra::distance(*at, *parent) / parent_step);
            for (int step = 0; step <= steps; ++step)
                places.push_back(
                    around(kinetra::lerp(*at, *parent, static_cast<float>(step) / static_cast<float>(steps)),
                           parent_margin));
        }
    }
}

void add_names(CaptionRoom &room, const Application &application, const kinetra::SceneCamera &eye,
               const HandControls *controls) {
    const auto add = [&](const Aabb &box) {
        room.taken.push_back(rect_of(box.expanded({name_clearance, name_clearance})));
    };
    each_newcomer_name(application, eye,
                       [&](std::string_view, const Aabb &box, bool, std::uint32_t) { add(box); });
    if (const auto plate = creature_plate(application, eye, brain_place(application, eye), controls))
        add(plate->box);
    const auto loose = loose_names(application, eye);
    const auto &world = application.world();
    const auto *selected = application.selected();
    if (application.one_line()) {
        for (const auto &creature : world.creatures())
            if (const auto name = application.name_of(creature.id);
                !name.empty() && loose.share(creature.id) > 0)
                if (const auto box =
                        line_name_box(eye, world.settings(), application.drawn(creature).position, creature,
                                      name, selected && selected->id == creature.id))
                    add(*box);
        if (const auto age = first_child_age(application))
            if (const auto box = first_child_text(eye, application, *age))
                add(*box);
    }
}

CaptionRoom room_for(const Application &application, const ShownScene &shown, const kinetra::SceneCamera &eye,
                     Vec2 subject, const HandControls *controls, const ui::Theme &theme,
                     std::span<const Rect> also_taken) {
    const auto viewport = eye.camera().viewport;
    const Pixels pixels{eye};
    CaptionRoom room;
    room.window = ui::inset({{}, viewport}, edge);
    room.subject = subject;
    const auto &settings = application.world().settings();
    const auto *living = shown.subject;
    const auto *selected = application.selected();
    const float rings = living && selected && selected->id == living->id && application.one_line()
                            ? line_ring_radii
                            : parts::hunter_ring;
    const float radius = settings.creature_radius * (living ? shown_size(*living, settings) : 1.f);
    room.reach = std::max(least_reach, pixels.of(shown.place, radius * rings) + edge);
    room.taken = panel_places(application, eye, controls, theme);
    room.taken.insert(room.taken.end(), also_taken.begin(), also_taken.end());
    room.taken.push_back(
        {{0, 0},
         {viewport.x, std::max(clock_bottom(application, viewport), chrome_bottom(application, viewport))}});
    if (const auto lines = newcomer_panel(application, eye, controls, theme))
        room.taken.push_back(lines->bounds);
    if (const auto levels = zoom_bar(application, eye, controls, theme))
        room.taken.push_back(levels->bounds);
    room.panels = room.taken;
    add_names(room, application, eye, controls);
    add_births_and_deaths(room, application, eye, shown);
    for (const auto &creature : application.world().creatures()) {
        const auto place = application.drawn(creature).position;
        if (const auto at = pixels.at(place))
            room.better_seen.push_back(around(*at, pixels.of(place, settings.creature_radius)));
    }
    return room;
}

std::vector<Vec2> corners_beside_panels(const CaptionRoom &room, Vec2 size) {
    std::vector<float> across{room.window.left()}, down{room.window.top()};
    for (const auto &panel : room.panels) {
        across.insert(across.end(),
                      {panel.right() + rounding_clearance, panel.left() - size.x - rounding_clearance});
        down.insert(down.end(),
                    {panel.bottom() + rounding_clearance, panel.top() - size.y - rounding_clearance});
    }
    std::vector<Vec2> corners;
    for (const float x : across)
        for (const float y : down)
            corners.push_back({x, y});
    std::ranges::stable_sort(corners, {},
                             [&](Vec2 corner) { return kinetra::distance(corner + size / 2, room.subject); });
    return corners;
}
}

Rect caption_place(const CaptionRoom &room, Vec2 size, float scale, std::optional<Vec2> beside) {
    auto taken = room.taken;
    taken.push_back(around(room.subject, room.reach));
    std::optional<Rect> kept;
    if (beside) {
        kept = ui::kept_inside({room.subject + *beside, size}, room.window);
        if (shared_area(*kept, taken) <= 0)
            return *kept;
    }
    std::optional<Rect> best;
    float hidden = 0, crowded = 0;
    const auto covers_panel = [&](const Rect &box) { return shared_area(box, room.panels) > 0; };
    const auto consider_box = [&](const Rect &box) {
        const float hides = shared_area(box, taken);
        const float crowds = shared_area(box, room.better_seen) +
                             (crosses(caption_line(room, box), room.taken) ? crossing : 0);
        if (best && (hides > hidden || (hides == hidden && crowds >= crowded)))
            return;
        best = box;
        hidden = hides;
        crowded = crowds;
    };
    const auto consider = [&](Vec2 center) {
        consider_box(ui::kept_inside({center - size / 2, size}, room.window));
    };
    for (const float gap : gaps) {
        const float sideways = room.reach + gap * scale + size.x / 2,
                    upright = room.reach + share_above * gap * scale + size.y / 2;
        for (const Vec2 side : {Vec2{1, -1}, Vec2{-1, -1}, Vec2{1, 1}, Vec2{-1, 1}})
            consider(room.subject + Vec2{side.x * sideways, side.y * upright});
        for (const float up : {-1.f, 1.f})
            consider(room.subject + Vec2{0, up * upright});
        for (const float along : {1.f, -1.f})
            consider(room.subject + Vec2{along * sideways, 0});
        if (best && hidden <= 0 && crowded <= 0)
            break;
    }
    if (best && covers_panel(*best)) {
        const auto beside_subject = std::exchange(best, std::nullopt);
        for (const auto corner : corners_beside_panels(room, size))
            if (const auto box = ui::kept_inside({corner, size}, room.window); !covers_panel(box))
                consider_box(box);
        if (!best) {
            best = beside_subject;
            hidden = shared_area(*best, taken);
        }
    }
    if (kept && best && covers_panel(*kept) && !covers_panel(*best))
        return *best;
    if (kept && hidden > swap_gain * shared_area(*kept, taken))
        return *kept;
    return best.value_or(Rect{room.window.corner, size});
}

CaptionLine caption_line(const CaptionRoom &room, const Rect &box) {
    const auto center = box.center();
    Vec2 to{center.x, center.y < room.subject.y ? box.bottom() : box.top()};
    if (box.left() >= room.subject.x + room.reach)
        to = {box.left(), center.y};
    else if (box.right() <= room.subject.x - room.reach)
        to = {box.right(), center.y};
    const auto away = to - room.subject;
    if (kinetra::length(away) <= room.reach)
        return {to, to};
    return {room.subject + kinetra::normalized(away) * room.reach, to};
}

void DocumentaryView::follow(const Application &application, const ShownScene &shown,
                             const kinetra::SceneCamera &eye, const HandControls *controls,
                             const ui::Theme &theme, bool covered, std::span<const Rect> also_taken) {
    caption_.reset();
    const auto *scene = shown.scene;
    if (!scene) {
        told_.reset();
        return;
    }
    const bool arrived = scene->cuts || scene->seconds >= Application::glide_seconds;
    if (covered || !arrived || !scene->worth_reading())
        return;
    const auto *living = shown.subject;
    const float height = living ? creature_rise(*living, application.world().settings()).top() / 2 : 0;
    const auto subject = Pixels{eye}.at(shown.place, height);
    if (!subject)
        return;
    const auto viewport = eye.camera().viewport;
    const float scale = kinetra::DebugMenu::scale(viewport), pad = theme.metrics.padding * scale;
    const Reader reader{theme, scale};
    Caption caption;
    caption.scale = scale;
    caption.lines = reader.fitted(*scene, viewport.x - 2 * (edge + pad));
    const float text = ui::text_height(theme, caption_role) * scale;
    const Vec2 size{reader.widest(caption.lines) + 2 * pad,
                    text * (1 + line_step * static_cast<float>(caption.lines.size() - 1)) + 2 * pad};
    const auto room = room_for(application, shown, eye, *subject, controls, theme, also_taken);
    const bool same = told_ == scene->story;
    caption.box = caption_place(room, size, scale, same ? std::optional(beside_) : std::nullopt);
    caption.line = caption_line(room, caption.box);
    beside_ = caption.box.corner - *subject;
    told_ = scene->story;
    caption_ = std::move(caption);
}

void draw_caption(kinetra::Runtime &runtime, const Caption &caption) {
    const auto &theme = ui::overlay_theme(runtime);
    const auto box = ui::snapped(caption.box);
    if (caption.line.from != caption.line.to)
        screen_line(runtime, caption.line.from, caption.line.to, 1.5f, theme.colors.bright);
    auto frame = ui::panel_frame(theme);
    ui::draw_frame(runtime, box, frame, caption.scale);
    const float pad = theme.metrics.padding * caption.scale,
                text = ui::text_height(theme, caption_role) * caption.scale;
    float top = box.top() + pad;
    for (const auto &line : caption.lines) {
        ui::draw_text(runtime, theme, caption_role, line, {box.left() + pad, top}, caption.scale,
                      theme.colors.bright);
        top += line_step * text;
    }
}

void explain_caption(ui::Frame &frame, const Caption &caption) {
    frame.explain(caption.box, caption_card);
}

bool press_cinema(const Application &application, const kinetra::Input &input, Vec2 viewport,
                  const HandControls *controls, const ui::Theme &theme) {
    const auto actions = kinetra::ui_actions(input);
    return actions.point.started && bar_button_at(application, actions.point.position,
                                                  ui::touch_minimum(actions.device, input.density), viewport,
                                                  controls, theme) == BarButton::cinema;
}

void draw_cinema_button(kinetra::Runtime &runtime, const Application &application) {
    if (const auto button = top_bar(application, runtime.camera.viewport).cinema)
        ui::draw_text_button(runtime, ui::overlay_theme(runtime), *button, "CINEMA", 1,
                             application.documentary());
}

void explain_cinema_button(ui::Frame &frame, const Application &application, Vec2 viewport) {
    if (const auto button = top_bar(application, viewport).cinema)
        frame.explain(*button, cinema_card);
}

}
