#include "evo/presentation/documentary_view.h"

#include "drawing.h"
#include "evo/configuration.h"
#include "evo/picking.h"
#include "evo/presentation/births_deaths.h"
#include "evo/presentation/births_deaths_look.h"
#include "evo/presentation/lab_view.h"
#include "evo/presentation/newcomer_view.h"
#include "evo/presentation/presentation.h"
#include "evo/regions.h"
#include "evo/settling.h"
#include "world_drawing.h"

#include <kinetra/runtime/debug_menu.h>
#include <kinetra/runtime/ui/draw.h>
#include <kinetra/runtime/ui/widgets.h>
#include <kinetra/view/actions.h>
#include <kinetra/view/ui/touch_target.h>

#include <algorithm>
#include <array>
#include <cctype>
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
constexpr float share_above = 0.6f, crossing = 4000;
constexpr int line_steps = 16;

using Lines = std::vector<std::string>;

std::string told_name(const std::string &name) {
    const bool capitals = std::ranges::none_of(
        name, [](char letter) { return std::islower(static_cast<unsigned char>(letter)) != 0; });
    return capitals ? written_name(name) : name;
}

std::string capital(std::string words) {
    if (!words.empty())
        words.front() = static_cast<char>(std::toupper(static_cast<unsigned char>(words.front())));
    return words;
}

std::string_view craft_word(Craft craft) {
    switch (craft) {
    case Craft::fire:
        return "fire";
    case Craft::building:
        return "building";
    case Craft::farming:
        return "farming";
    case Craft::wheel:
        return "the wheel";
    case Craft::smelting:
        return "smelting";
    case Craft::engine:
        return "the engine";
    case Craft::mining:
        break;
    }
    return "mining";
}

Lines with_first(std::string words, const Story &story, std::string_view first) {
    if (story.first)
        return {std::move(words) + ",", std::string(first) + "."};
    return {std::move(words) + "."};
}

Lines for_first_time(std::string words, const Story &story) {
    if (story.first)
        return {std::move(words), "for the first time here."};
    return {std::move(words) + "."};
}

std::string parent_words(const Story &story) {
    return "a parent of " + std::to_string(story.children);
}

Lines with_life(std::string words, const Story &story, std::string_view first) {
    if (!story.first && story.children >= many_children)
        return {std::move(words) + ",", parent_words(story) + "."};
    return with_first(std::move(words), story, first);
}

Lines birth_lines(const Scene &scene) {
    const auto &story = scene.story;
    const auto child = told_name(scene.subject_name), parent = told_name(scene.other_name);
    if (!child.empty() && !parent.empty())
        return {child + " is born,", parent + (story.first ? "'s first child." : "'s child.")};
    if (!parent.empty())
        return with_first(parent + " has a child", story, "the first here");
    if (child.empty() && story.first)
        return {"The first child here", "is born."};
    const std::string who = !child.empty() ? child : story.role == Role::hunter ? "A hunter" : "A child";
    return with_first(who + " is born", story, "the first child here");
}

Lines catch_lines(const Scene &scene) {
    const auto &story = scene.story;
    const auto prey = scene.other_name.empty() ? std::string("a grazer") : told_name(scene.other_name);
    if (story.guessed)
        return {capital(prey) + (story.first ? " is the first caught here," : " is caught"),
                "by one of the hunters."};
    if (!story.subject && !story.first && story.children >= many_children)
        return {capital(prey) + ", " + parent_words(story) + ",", "is caught by a hunter."};
    if (!story.subject)
        return with_first(capital(prey) + " is caught by a hunter", story, "the first caught here");
    const auto hunter = scene.subject_name.empty() ? std::string("A hunter") : told_name(scene.subject_name);
    return with_life(hunter + " catches " + prey, story, "the first caught here");
}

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
            return scene.subject_name.size() >= scene.other_name.size() ? scene.subject_name
                                                                        : scene.other_name;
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

Rect kept_inside(Rect box, const Rect &window) {
    const auto held = [](float at, float size, float low, float high) {
        return std::max(low, std::min(at, high - size));
    };
    box.corner = {held(box.left(), box.size.x, window.left(), window.right()),
                  held(box.top(), box.size.y, window.top(), window.bottom())};
    return box;
}

bool crosses(const CaptionLine &line, std::span<const Rect> places) {
    for (int step = 0; step <= line_steps; ++step) {
        const auto at =
            kinetra::lerp(line.from, line.to, static_cast<float>(step) / static_cast<float>(line_steps));
        if (std::ranges::any_of(places, [&](const Rect &place) { return place.contains(at); }))
            return true;
    }
    return false;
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
                           const Story &story) {
    const Pixels pixels{eye};
    const auto floor = visible_floor(eye);
    for (const auto &body : fallen_bodies(application, eye, floor))
        if (const auto place = body_place(body, pixels))
            (body_of(story, body.carcass.id) ? room.taken : room.better_seen).push_back(*place);
    const auto *subject = application.scene_subject();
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
        const auto parent = child.parent ? pixels.at(*child.parent) : std::nullopt;
        if (!parent)
            continue;
        places.push_back(
            around(*parent, pixels.of(*child.parent, application.world().settings().creature_radius)));
        const auto steps = 1 + static_cast<int>(kinetra::distance(*at, *parent) / parent_step);
        for (int step = 0; step <= steps; ++step)
            places.push_back(
                around(kinetra::lerp(*at, *parent, static_cast<float>(step) / static_cast<float>(steps)),
                       parent_margin));
    }
}

void add_names(CaptionRoom &room, const Application &application, const kinetra::SceneCamera &eye) {
    const auto add = [&](const Aabb &box) {
        room.taken.push_back(rect_of(box.expanded({name_clearance, name_clearance})));
    };
    each_newcomer_name(application, eye,
                       [&](std::string_view, const Aabb &box, bool, std::uint32_t) { add(box); });
    const auto &world = application.world();
    const auto *selected = application.selected();
    if (application.one_line()) {
        for (const auto &creature : world.creatures())
            if (const auto name = application.name_of(creature.id); !name.empty())
                if (const auto box =
                        line_name_box(eye, world.settings(), application.drawn(creature).position, creature,
                                      name, selected && selected->id == creature.id))
                    add(*box);
        if (const auto age = first_child_age(application))
            if (const auto box = first_child_text(eye, application, *age))
                add(*box);
    }
}

CaptionRoom room_for(const Application &application, const Scene &scene, const kinetra::SceneCamera &eye,
                     Vec2 subject, const HandControls *controls, const ui::Theme &theme,
                     std::span<const Rect> also_taken) {
    const auto viewport = eye.camera().viewport;
    const Pixels pixels{eye};
    CaptionRoom room;
    room.window = ui::inset({{}, viewport}, edge);
    room.subject = subject;
    const auto &settings = application.world().settings();
    const auto *living = application.scene_subject();
    const auto *selected = application.selected();
    const float rings = living && selected && selected->id == living->id && application.one_line()
                            ? line_ring_radii
                            : parts::hunter_ring;
    const float radius = settings.creature_radius * (living ? shown_size(*living, settings) : 1.f);
    room.reach = std::max(least_reach, pixels.of(application.scene_place(), radius * rings) + edge);
    room.taken = panel_places(application, eye, controls, theme);
    room.taken.insert(room.taken.end(), also_taken.begin(), also_taken.end());
    room.taken.push_back(
        {{0, 0},
         {viewport.x, std::max(clock_bottom(application, viewport), chrome_bottom(application, viewport))}});
    if (const auto lines = newcomer_panel(application, eye, controls, theme))
        room.taken.push_back(lines->bounds);
    add_names(room, application, eye);
    add_births_and_deaths(room, application, eye, scene.story);
    for (const auto &creature : application.world().creatures()) {
        const auto place = application.drawn(creature).position;
        if (const auto at = pixels.at(place))
            room.better_seen.push_back(around(*at, pixels.of(place, settings.creature_radius)));
    }
    return room;
}
}

std::vector<std::string> caption_lines(const Scene &scene) {
    const auto &story = scene.story;
    const auto who = [&](std::string_view without) {
        return scene.subject_name.empty() ? std::string(without) : told_name(scene.subject_name);
    };
    const std::string grazer = who(story.role == Role::hunter ? "A hunter" : "A grazer"),
                      settler = story.subject ? grazer : "A tribe";
    constexpr std::string_view first = "the first here";
    switch (story.kind) {
    case StoryKind::camp_founded:
        return with_first(settler + " founds a camp", story, first);
    case StoryKind::craft_found: {
        const std::string craft(craft_word(story.craft.value_or(Craft::fire)));
        if (story.first && !story.subject)
            return {"A tribe is the first here", "to discover " + craft + "."};
        return with_first(settler + " discovers " + craft, story, first);
    }
    case StoryKind::fire_lit:
        return story.first ? Lines{"The first fire here", "is lit."} : Lines{"A fire is lit."};
    case StoryKind::fire_out:
        return for_first_time("A fire goes out", story);
    case StoryKind::built: {
        const auto built = built_words(story.craft.value_or(Craft::building));
        return with_first(capital(std::string(built.article)) + " " + std::string(built.thing) + " is " +
                              std::string(built.verb),
                          story, first);
    }
    case StoryKind::camp_left:
        return {story.first ? "The first camp lost here:" : "A camp is gone:", "its last grazer has died."};
    case StoryKind::night_lit:
        return {"Night falls", "on a burning fire."};
    case StoryKind::night_dark:
        return {scene.subject_name.empty() ? "Night falls on a tribe"
                                           : "Night falls on " + told_name(scene.subject_name) + "'s tribe",
                "without a fire."};
    case StoryKind::died_in_night:
        if (!scene.other_name.empty())
            return {told_name(scene.other_name) + " is caught at night,", "the last of a tribe."};
        return for_first_time("A tribe dies out at night", story);
    case StoryKind::crossed:
        return {grazer + (story.first ? " brings the first" : " brings"), "stone across the river."};
    case StoryKind::reached: {
        const auto place = "the " + std::string(region_name(story.region.value_or(Region::meadow)));
        if (story.first)
            return {grazer + " is the first", "to see " + place + "."};
        return {grazer + " sees " + place + "."};
    }
    case StoryKind::caught:
        return catch_lines(scene);
    case StoryKind::starved:
        return with_life(grazer + " starves", story, first);
    case StoryKind::old_age:
        return with_life(grazer + " dies of old age", story, first);
    case StoryKind::newcomer:
        return {who("A newcomer") + " walks in" + (story.first ? "," : ""),
                story.first ? "the first from elsewhere." : "from elsewhere."};
    case StoryKind::birth:
        return birth_lines(scene);
    case StoryKind::count:
        break;
    }
    return {};
}

Rect caption_place(const CaptionRoom &room, Vec2 size, float scale, std::optional<Vec2> beside) {
    auto taken = room.taken;
    taken.push_back(around(room.subject, room.reach));
    std::optional<Rect> kept;
    if (beside) {
        kept = kept_inside({room.subject + *beside, size}, room.window);
        if (shared_area(*kept, taken) <= 0)
            return *kept;
    }
    std::optional<Rect> best;
    float hidden = 0, crowded = 0;
    const auto consider = [&](Vec2 center) {
        const auto box = kept_inside({center - size / 2, size}, room.window);
        const float hides = shared_area(box, taken);
        const float crowds = shared_area(box, room.better_seen) +
                             (crosses(caption_line(room, box), room.taken) ? crossing : 0);
        if (best && (hides > hidden || (hides == hidden && crowds >= crowded)))
            return;
        best = box;
        hidden = hides;
        crowded = crowds;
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

void DocumentaryView::follow(const Application &application, const kinetra::SceneCamera &eye,
                             const HandControls *controls, const ui::Theme &theme, bool covered,
                             std::span<const Rect> also_taken) {
    caption_.reset();
    const auto *scene = application.documentary() ? application.scene() : nullptr;
    if (!scene) {
        told_.reset();
        return;
    }
    const bool arrived = scene->cuts || scene->seconds >= Application::glide_seconds;
    if (covered || !arrived || !scene->worth_reading())
        return;
    const auto *living = application.scene_subject();
    const float height = living ? creature_rise(*living, application.world().settings()).top() / 2 : 0;
    const auto subject = Pixels{eye}.at(application.scene_place(), height);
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
    const auto room = room_for(application, *scene, eye, *subject, controls, theme, also_taken);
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

bool press_cinema(const Application &application, const kinetra::Input &input, Vec2 viewport) {
    const auto button = top_bar(application, viewport).cinema;
    const auto actions = kinetra::ui_actions(input);
    if (!button || !actions.point.started)
        return false;
    const std::array row{*button, stats_button(application)};
    return ui::touch_hit(row, actions.point.position, ui::touch_minimum(actions.device, input.density)) == 0u;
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
