#include "evo/presentation/statistics.h"

#include "drawing.h"
#include "evo/overlays.h"

#include <kinetra/runtime/overlay_style.h>
#include <kinetra/runtime/ui/draw.h>

#include <algorithm>
#include <cstdio>
#include <span>
#include <utility>

namespace evo {
namespace ui = kinetra::ui;
using kinetra::Color;
using kinetra::Runtime;
using kinetra::Vec2;
using ui::Rect;

namespace {
constexpr float cap = 7;
constexpr float heading_size = 1.5f, count_size = 1.55f, small_size = 0.93f, big_size = 2.8f;
constexpr float heading_line = 10.5f, band_top = 18, band_height = 31,
                below_line = band_top + band_height + 12;
constexpr float lower_top = below_line + 10, curve_top = lower_top + 12;
constexpr float wide_curve = 47, tall_curve = 38;
constexpr float wide_height = curve_top + wide_curve + 3;
constexpr float tall_lower = curve_top + tall_curve, tall_village = tall_lower + 45,
                tall_foot = tall_village + 19;
constexpr float tail = 3, foot_row = tall_foot - tall_village;
constexpr float part_gap = 1.5f, least_part = 4, label_gap = 6, inside_pad = 6, least_inside = 0.8f;
constexpr float column_gap = 14, least_curve = 96, most_curve = 420, least_wide = 420;
constexpr float least_ring = 52, wide_ring = 73, tall_ring = 55, least_tall_ring = 44;
constexpr float least_generation = 58, wide_generation = 84;
constexpr float least_step = 26;
constexpr std::size_t fewest_cells = 6;

constexpr Color unlit{0.23f, 0.28f, 0.38f};
constexpr Color ink_light{1, 1, 1}, ink_dark{0.07f, 0.08f, 0.12f};
constexpr Color energy_color{0.41f, 0.87f, 0.72f}, living_color{0.95f, 0.67f, 0.12f},
    curve_color{0.40f, 0.75f, 0.95f};

struct EndLook {
    std::string_view inside, outside, card;
    Color fill, ink, label;
};
constexpr std::array<EndLook, 4> looks{{
    {"Starved", "starved", "evo.hud.starved", {0.41f, 0.45f, 0.54f}, ink_light, {0.72f, 0.77f, 0.85f}},
    {"Old age", "old age", "evo.hud.aged", {0.28f, 0.42f, 0.62f}, ink_light, {0.55f, 0.72f, 0.95f}},
    {"Caught", "caught", "evo.hud.caught", {0.78f, 0.25f, 0.24f}, ink_light, {1, 0.45f, 0.40f}},
    {"Alive", "alive", "evo.hud.alive", living_color, ink_dark, living_color},
}};
const EndLook &look_of(LifeEnd end) {
    return looks[static_cast<std::size_t>(end)];
}

struct BuiltLook {
    std::string_view name, card;
    Color color;
};
constexpr std::array<BuiltLook, 11> built_looks{{
    {"Camps", "evo.hud.camps", {0.95f, 0.67f, 0.12f}},
    {"Fires", "evo.hud.fires", {1.00f, 0.55f, 0.16f}},
    {"Huts", "evo.hud.huts", {0.80f, 0.58f, 0.36f}},
    {"Fields", "evo.hud.fields", {0.55f, 0.78f, 0.30f}},
    {"Carts", "evo.hud.carts", {0.86f, 0.72f, 0.50f}},
    {"Kilns", "evo.hud.kilns", {0.84f, 0.42f, 0.30f}},
    {"Metal", "evo.hud.metal", {0.70f, 0.77f, 0.86f}},
    {"Engines", "evo.hud.engines", {0.55f, 0.70f, 0.90f}},
    {"Mines", "evo.hud.mines", {0.72f, 0.74f, 0.78f}},
    {"Wedges", "evo.hud.tools", {1.00f, 0.92f, 0.57f}},
    {"Rift", "evo.hud.rift", {0.78f, 0.54f, 0.99f}},
}};
const BuiltLook &look_of(Built built) {
    return built_looks[static_cast<std::size_t>(built)];
}

struct BuiltCount {
    Built built{};
    std::string value;
    bool lit{};
};

std::vector<BuiltCount> built_counts(const World &world, const Census &count) {
    std::vector<BuiltCount> result;
    const auto add = [&](Built built, std::uint64_t number) {
        result.push_back({built, number > 0 ? count_text(number) : "", number > 0});
    };
    const auto &tally = world.tally();
    if (world.settings().settling) {
        add(Built::camps, count.camps);
        add(Built::fires, count.fires);
        add(Built::huts, count.huts);
        add(Built::fields, count.fields);
        add(Built::carts, count.carts);
        add(Built::kilns, count.kilns);
        add(Built::metal, count.metal);
        add(Built::engines, count.engines);
        if (tally.mines > 0)
            add(Built::mines, count.mines);
    }
    if (world.settings().tools)
        add(Built::wedges, tally.wedges_crafted);
    if (world.rift_gate() && (!world.has_regions() || world.reached(Region::rift))) {
        const bool hit = world.rift_damage() > 0;
        result.push_back(
            {Built::rift,
             hit ? std::to_string(world.rift_damage()) + "/" + std::to_string(rift_hits_to_open) : "", hit});
    } else if (world.beyond_rift()) {
        result.push_back({Built::rift, "Open", true});
    }
    return result;
}

struct LivingHistory {
    std::vector<std::size_t> living, hunters;
    std::size_t most{};
    std::string title, peak;
};

LivingHistory living_history(const Application &application, const Census &count) {
    const auto &world = application.world();
    const auto &samples = application.history();
    LivingHistory history;
    for (const auto &sample : samples) {
        history.living.push_back(std::size_t{sample.population} - sample.night_hunters);
        history.hunters.push_back(std::size_t{sample.hunters} - sample.night_hunters);
    }
    history.living.push_back(count.population);
    history.hunters.push_back(count.hunters);
    if (std::ranges::all_of(history.hunters, [](std::size_t hunters) { return hunters == 0; }))
        history.hunters.clear();
    history.most = *std::ranges::max_element(history.living);
    const auto covered = static_cast<double>(samples.size());
    constexpr double whole_run = 3;
    const bool known = samples.size() > 1;
    history.title = !known                                   ? "Alive now"
                    : world.seconds() - covered <= whole_run ? "How many lived"
                                                             : "Last " + duration_text(covered);
    history.peak = known ? count_text(history.most) + " at most" : count_text(history.living.back());
    return history;
}

class Page {
  public:
    Page(const ui::Theme &theme, Vec2 corner, float scale, StatisticsPicture &picture)
        : theme_(theme), corner_(corner), scale_(scale), picture_(picture) {}

    float width(std::string_view words, float size) const {
        return ui::text_width(theme_, ui::TextRole::body, words) * size;
    }
    Rect rect(float left, float top, float wide, float high) const {
        return {corner_ + Vec2{left, top} * scale_, Vec2{wide, high} * scale_};
    }
    Vec2 at(float left, float top) const { return corner_ + Vec2{left, top} * scale_; }
    float scale() const { return scale_; }

    Rect write(std::string words, float left, float baseline, float size, Color color) {
        const auto place = rect(left, baseline - cap * size, width(words, size), cap * size);
        picture_.texts.push_back({std::move(words), place, size * scale_, color});
        return place;
    }
    float fitted(std::string_view words, float size, float room) const {
        const float wide = width(words, size);
        return wide > room ? size * std::max(0.f, room) / wide : size;
    }
    Rect write_centered(std::string words, float center, float baseline, float size, Color color,
                        float room) {
        size = fitted(words, size, room);
        const float left = center - width(words, size) / 2;
        return write(std::move(words), left, baseline, size, color);
    }
    void explain(Rect place, std::string_view card) { picture_.cards.push_back({place, card}); }

  private:
    const ui::Theme &theme_;
    Vec2 corner_;
    float scale_;
    StatisticsPicture &picture_;
};

std::vector<float> part_widths(std::span<const LifePart> parts, std::uint64_t total, float width) {
    std::vector<float> widths;
    const float room = width - part_gap * static_cast<float>(parts.size() - 1);
    float over = 0;
    for (const auto &part : parts) {
        const float share =
            room * static_cast<float>(static_cast<double>(part.count) / static_cast<double>(total));
        widths.push_back(std::max(least_part, share));
        over += widths.back() - share;
    }
    *std::ranges::max_element(widths) -= over;
    return widths;
}

struct OutsideLabel {
    std::size_t part{};
    std::string words;
    float left{}, width{};
};

void spread(std::vector<OutsideLabel> &labels, float room) {
    float end = 0;
    for (auto &label : labels) {
        label.left = std::max(label.left, end);
        end = label.left + label.width + label_gap;
    }
    float start = room;
    for (std::size_t index = labels.size(); index-- > 0;) {
        auto &label = labels[index];
        label.left = std::min(label.left, start - label.width);
        start = label.left - label_gap;
    }
}

void lay_bar(Page &page, StatisticsPicture &picture, const Lives &lives, float width) {
    picture.band = page.rect(0, band_top, width, band_height);
    for (const auto &[end, count] :
         {std::pair{LifeEnd::starved, lives.starved}, std::pair{LifeEnd::aged, lives.aged},
          std::pair{LifeEnd::caught, lives.caught}, std::pair{LifeEnd::alive, lives.alive}})
        if (count > 0)
            picture.parts.push_back({end, count, {}, {}, false});

    std::vector<OutsideLabel> below;
    if (!picture.parts.empty()) {
        const auto widths = part_widths(picture.parts, lives.total(), width);
        float left = 0;
        for (std::size_t index = 0; index < picture.parts.size(); ++index) {
            auto &part = picture.parts[index];
            const auto &look = look_of(part.end);
            const float wide = widths[index];
            part.bar = page.rect(left, band_top, wide, band_height);
            const auto number = count_text(part.count);
            const float number_width = page.width(number, count_size);
            const float inside = number_width + 5 + page.width(look.inside, 1) + 2 * inside_pad;
            if (const float fit = std::min(1.f, wide / inside);
                fit == 1 || (fit >= least_inside && fit * page.scale() >= statistics_smallest_scale)) {
                const float baseline = band_top + (band_height + cap * count_size * fit) / 2;
                part.inside = true;
                part.label =
                    page.write(number, left + inside_pad * fit, baseline, count_size * fit, look.ink);
                const auto name =
                    page.write(std::string(look.inside), left + (inside_pad + number_width + 5) * fit,
                               baseline, fit, look.ink);
                part.label.size.x = name.right() - part.label.left();
            } else if (part.end != LifeEnd::alive) {
                auto words = number + " " + std::string(look.outside);
                const float label = page.width(words, 1);
                below.push_back({index, std::move(words), std::max(0.f, left + wide - label), label});
            }
            left += wide + part_gap;
        }
    }
    float needed = label_gap * static_cast<float>(std::max<std::size_t>(below.size(), 1) - 1), words = 0;
    for (const auto &label : below)
        words += label.width;
    const float size = words + needed > width ? (width - needed) / words : 1;
    for (auto &label : below) {
        label.left += label.width * (1 - size);
        label.width *= size;
    }
    spread(below, width);
    for (auto &label : below) {
        auto &part = picture.parts[label.part];
        part.label =
            page.write(std::move(label.words), label.left, below_line, size, look_of(part.end).label);
    }
}

struct FreeLine {
    float left{}, right{};
};

FreeLine lay_heading(Page &page, StatisticsPicture &picture, const Lives &lives, float width, bool bar,
                     const ui::Theme &theme) {
    float room = width;
    const bool alive_inside =
        !picture.parts.empty() && picture.parts.back().inside && picture.parts.back().end == LifeEnd::alive;
    if (!alive_inside && lives.total() > 0) {
        const auto &look = look_of(LifeEnd::alive);
        const auto label = count_text(lives.alive) + " " + std::string(look.outside);
        const float wide = page.width(label, 1);
        const auto place = page.write(label, width - wide, bar ? band_top - 5 : heading_line, 1,
                                      lives.alive > 0 ? look.label : theme.colors.dim);
        if (!picture.parts.empty() && lives.alive > 0)
            picture.parts.back().label = place;
        else
            page.explain(place, look.card);
        room -= wide + 2 * label_gap;
    }
    const auto total = lives.total();
    auto heading = total == 0 ? std::string("No lives yet")
                              : std::to_string(total) + (total == 1 ? " life so far" : " lives so far");
    const float heading_fit = page.fitted(heading, heading_size, room);
    const auto placed = page.write(std::move(heading), 0, heading_line, heading_fit, theme.colors.bright);
    page.explain(placed, "evo.hud.lives");
    if (bar)
        page.explain(picture.band, "evo.hud.lives");
    for (const auto &part : picture.parts) {
        page.explain(part.bar, look_of(part.end).card);
        if (!part.inside)
            page.explain(part.label, look_of(part.end).card);
    }
    return {placed.size.x / page.scale() + 14, room};
}

std::string births_text(const World &world) {
    const auto births = world.tally().births;
    if (births == 0)
        return "No births yet";
    return count_text(births) + (births == 1 ? " birth" : " births") + " in " +
           duration_text(world.seconds());
}

void lay_curve(Page &page, StatisticsPicture &picture, const LivingHistory &history, float left, float width,
               float height, const ui::Theme &theme) {
    const auto &peak = history.peak;
    const float peak_width = page.width(peak, small_size);
    const float title_width = page.width(history.title, small_size);
    if (title_width + label_gap + peak_width <= width)
        page.write(history.title, left, lower_top + cap, small_size, theme.colors.dim);
    if (constexpr std::string_view red = "Hunters";
        !history.hunters.empty() &&
        title_width + page.width(red, small_size) + peak_width + 3 * label_gap <= width)
        page.write(std::string(red), left + title_width + 2 * label_gap, lower_top + cap, small_size,
                   theme.colors.danger);
    const float peak_size = page.fitted(peak, small_size, width);
    page.write(peak, left + width - page.width(peak, peak_size), lower_top + cap, peak_size, curve_color);

    LivingCurve curve;
    curve.bounds = page.rect(left, curve_top, width, height);
    const auto most = static_cast<float>(std::max<std::size_t>(history.most, 1));
    const auto count = history.living.size();
    const auto points = std::min(count, std::max<std::size_t>(2, static_cast<std::size_t>(width / 2)));
    const auto line = [&](const std::vector<std::size_t> &values) {
        std::vector<Vec2> result;
        for (std::size_t point = 0; point < points; ++point) {
            const bool now = point + 1 == points;
            const auto at = [&](std::size_t start) {
                return values.begin() + static_cast<std::ptrdiff_t>(start * (count - 1) / (points - 1));
            };
            const auto value = now ? values.back() : *std::max_element(at(point), at(point + 1));
            const float along = points > 1 ? static_cast<float>(point) / static_cast<float>(points - 1) : 1.f;
            const float up = std::min(1.f, static_cast<float>(value) / most);
            result.push_back(page.at(left + width * along, curve_top + height * (1 - up)));
        }
        return result;
    };
    curve.living = line(history.living);
    if (!history.hunters.empty())
        curve.hunters = line(history.hunters);
    picture.curve = std::move(curve);
    page.explain(page.rect(left, lower_top, width, curve_top + height - lower_top), "evo.hud.history");
}

struct Gauge {
    std::string_view name, card;
    std::optional<float> share;
    Color color;
};

std::optional<float> mean_energy_share(const World &world) {
    float whole = 0;
    std::size_t living = 0;
    for (const auto &creature : world.creatures())
        if (!world.night_hunter(creature)) {
            whole += energy_share(creature, world.settings());
            ++living;
        }
    return living > 0 ? std::optional(whole / static_cast<float>(living)) : std::nullopt;
}

std::vector<Gauge> gauges_of(const World &world, const Census &count) {
    std::vector<Gauge> gauges;
    gauges.push_back({"Energy", "evo.hud.energy", mean_energy_share(world), energy_color});
    if (world.settings().settling) {
        const auto diligence = count.population > count.hunters
                                   ? std::optional(std::clamp(count.diligence, 0.f, 1.f))
                                   : std::nullopt;
        gauges.push_back({"Diligence", "evo.hud.diligence", diligence, living_color});
    }
    return gauges;
}

std::string percent_text(std::optional<float> share) {
    if (!share)
        return "-";
    char text[8];
    std::snprintf(text, sizeof text, "%.0f%%", static_cast<double>(100 * *share));
    return text;
}

void lay_ring(Page &page, StatisticsPicture &picture, const Gauge &gauge, float left, float cell, float top,
              float bottom, float value_size, const ui::Theme &theme) {
    const float label_line = bottom, room = label_line - cap * small_size - 5 - top;
    const float stroke = value_size > 1 ? 5.f : 4.f;
    const float radius = std::min(room, cell - 2) / 2 - stroke / 2;
    const Vec2 center{left + cell / 2, top + room / 2};
    picture.rings.push_back({page.at(center.x, center.y), radius * page.scale(), stroke * page.scale(),
                             gauge.share.value_or(0.f), gauge.color});
    page.write_centered(percent_text(gauge.share), center.x, center.y + cap * value_size / 2, value_size,
                        gauge.share ? theme.colors.bright : theme.colors.dim, 2 * radius - stroke - 3);
    page.write_centered(std::string(gauge.name), center.x, label_line, small_size, theme.colors.dim, cell);
    page.explain(page.rect(left, top, cell, bottom - top), gauge.card);
}

void lay_icons(Page &page, StatisticsPicture &picture, const std::vector<BuiltCount> &counts, float left,
               float step, float top, float half, float number_line, std::optional<float> label_line,
               const ui::Theme &theme) {
    half = std::min(half, step / 2 - 1);
    for (std::size_t index = 0; index < counts.size(); ++index) {
        const auto &count = counts[index];
        const auto &look = look_of(count.built);
        const float cell = left + step * static_cast<float>(index), center = cell + step / 2;
        const float bottom = label_line.value_or(number_line);
        picture.icons.push_back({count.built, count.value, page.rect(center - half, top, 2 * half, 2 * half),
                                 page.rect(cell, top, step, bottom - top), count.lit});
        page.explain(picture.icons.back().cell, look.card);
        if (!count.lit)
            continue;
        page.write_centered(count.value, center, number_line, 1.25f, theme.colors.bright, step - 3);
        if (label_line)
            page.write_centered(std::string(look.name), center, *label_line, small_size, theme.colors.dim,
                                step - 3);
    }
}

struct Sections {
    bool heading{true}, bar{true}, lower{true}, village{true}, foot{true};
};

struct Shape {
    float height{};
    Sections sections;
    float scale{};
};

bool fits(float height, float room) {
    return height * statistics_smallest_scale <= room;
}

Shape low_shape(float scale, float room) {
    constexpr float line = heading_line + tail, bar = below_line + tail, foot = bar + foot_row;
    Shape shape{0, {false, false, false, false, false}, scale};
    if (!fits(line, room))
        return shape;
    shape.sections.heading = true;
    shape.sections.bar = fits(bar, room);
    shape.sections.foot = fits(foot, room);
    shape.height = shape.sections.foot ? foot : shape.sections.bar ? bar : line;
    shape.scale = std::min(scale, room / shape.height);
    return shape;
}

Shape wide_shape(float scale, float room) {
    if (!fits(wide_height, room))
        return low_shape(scale, room);
    return {wide_height, {true, true, true, true, false}, std::min(scale, room / wide_height)};
}

Shape tall_shape(float scale, float room, bool village) {
    const auto height = [&](const Sections &sections) {
        const float missing = village ? 0 : tall_village - tall_lower;
        return tail + (sections.foot      ? tall_foot - missing
                       : sections.village ? tall_village - missing
                                          : tall_lower);
    };
    Shape shape{0, {true, true, true, village, true}, scale};
    if (!fits(height(shape.sections), room))
        shape.sections.foot = false;
    if (!fits(height(shape.sections), room))
        shape.sections.village = false;
    shape.height = height(shape.sections);
    if (!fits(shape.height, room))
        return low_shape(scale, room);
    shape.scale = std::min(scale, room / shape.height);
    return shape;
}

struct WideColumns {
    float gap{}, curve{}, ring{}, generation{}, step{};
    bool labels{};
};

float widest_name(const Page &page, const std::vector<BuiltCount> &counts) {
    float widest = 0;
    for (const auto &count : counts)
        widest = std::max(widest, page.width(look_of(count.built).name, small_size));
    return widest;
}

WideColumns wide_columns(float width, std::size_t rings, std::size_t icons, float widest) {
    const auto ring_count = static_cast<float>(rings), icon_count = static_cast<float>(icons);
    const float gaps = ring_count + 1 + (icons > 0 ? 1.f : 0.f);
    const float wide_step = std::max(least_step, widest + 8);
    const float least = ring_count * least_ring + least_generation + icon_count * least_step;
    const float most = ring_count * wide_ring + wide_generation + icon_count * wide_step;
    const float free = width - gaps * column_gap - least_curve - least;
    const float share = most > least ? std::clamp(free / (most - least), 0.f, 1.f) : 1.f;
    const auto between = [share](float low, float high) { return kinetra::lerp(low, high, share); };
    WideColumns columns;
    columns.ring = between(least_ring, wide_ring);
    columns.generation = between(least_generation, wide_generation);
    columns.step = between(least_step, wide_step);
    columns.labels = columns.step >= widest + 4;
    const float rest = width - gaps * column_gap - ring_count * columns.ring - columns.generation -
                       icon_count * columns.step;
    columns.curve = std::min(rest, most_curve);
    columns.gap = column_gap + (rest - columns.curve) / gaps;
    return columns;
}

float least_width(std::size_t rings, std::size_t icons) {
    const auto ring_count = static_cast<float>(rings), icon_count = static_cast<float>(icons);
    return std::max(least_wide, least_curve + ring_count * least_ring + least_generation +
                                    icon_count * least_step +
                                    (ring_count + 1 + (icons > 0 ? 1.f : 0.f)) * column_gap);
}
}

kinetra::Color life_color(LifeEnd end) {
    return looks[static_cast<std::size_t>(end)].fill;
}

kinetra::Color life_mark_color(LifeEnd end) {
    return looks[static_cast<std::size_t>(end)].label;
}

Lives lives_of(const World &world) {
    const auto &tally = world.tally();
    return {tally.starved, tally.aged, tally.caught, census(world, Counted::residents).population};
}

std::string count_text(std::uint64_t count) {
    if (count >= 1'000'000)
        return std::to_string(count / 1'000'000) + "." + std::to_string(count / 100'000 % 10) + "M";
    return count >= 100'000 ? std::to_string(count / 1000) + "K" : std::to_string(count);
}

std::string duration_text(double seconds) {
    constexpr std::uint64_t minute = 60, hour = 60 * minute;
    const auto whole = static_cast<std::uint64_t>(std::max(0.0, seconds));
    const auto [size, name] = whole >= 2 * hour ? std::pair{hour, " hour"}
                              : whole >= minute ? std::pair{minute, " minute"}
                                                : std::pair{std::uint64_t{1}, " second"};
    const auto count = whole / size;
    return std::to_string(count) + name + (count == 1 ? "" : "s");
}

StatisticsPicture statistics_picture(const Application &application, const ui::Theme &theme, Rect room,
                                     float scale, float wanted_height) {
    const auto &world = application.world();
    const auto count = census(world, Counted::residents);
    const auto lives = lives_of(world);
    const auto built = built_counts(world, count);
    const auto gauges = gauges_of(world, count);
    const auto history = living_history(application, count);
    scale = std::max(statistics_smallest_scale, scale);
    const float most_scale = scale * statistics_largest_growth;
    const float least = least_width(gauges.size(), built.size());

    StatisticsPicture picture;
    picture.wide = room.size.x >= least * statistics_smallest_scale;
    const auto grown = [&](float height) {
        return height > 0 ? std::clamp(wanted_height / height, scale, most_scale) : scale;
    };
    Shape shape;
    if (picture.wide) {
        shape = wide_shape(std::min(grown(wide_height), room.size.x / least), room.size.y);
    } else {
        const auto natural = tall_shape(scale, room.size.y, !built.empty());
        shape = tall_shape(std::min(grown(natural.height), std::max(scale, room.size.x / least_wide)),
                           room.size.y, !built.empty());
    }
    picture.scale = shape.scale;
    const float drawn = shape.height * shape.scale;
    const float taken = std::clamp(wanted_height, drawn, std::max(drawn, room.size.y));
    picture.bounds = {{room.left(), room.bottom() - taken}, {room.size.x, taken}};
    Page page(theme, {room.left(), room.bottom() - (taken + drawn) / 2}, shape.scale, picture);
    const float width = room.size.x / shape.scale;
    const auto &sections = shape.sections;
    if (!sections.heading)
        return picture;
    if (sections.bar)
        lay_bar(page, picture, lives, width);
    auto free = lay_heading(page, picture, lives, width, sections.bar, theme);

    const auto births = births_text(world);
    const auto nobody = count.population == 0;
    const auto generation =
        nobody ? std::string("Nobody lives") : "Generation " + std::to_string(count.max_generation);
    const auto beside_heading = [&](const std::string &words, std::string_view card) {
        const float wide = page.width(words, 1);
        if (free.left + wide > free.right)
            return;
        page.explain(page.write(words, free.left, heading_line, 1, theme.colors.dim), card);
        free.left += wide + 14;
    };
    if (sections.lower ? picture.wide : !sections.foot)
        beside_heading(births, "evo.hud.time");
    if (!sections.lower && !sections.foot)
        beside_heading(generation, "evo.hud.generation");
    if (picture.wide && sections.lower) {
        const auto columns = wide_columns(width, gauges.size(), built.size(), widest_name(page, built));
        const float bottom = curve_top + wide_curve;
        lay_curve(page, picture, history, 0, columns.curve, wide_curve, theme);
        float left = columns.curve + columns.gap;
        for (const auto &gauge : gauges) {
            lay_ring(page, picture, gauge, left, columns.ring, lower_top, bottom, 1.2f, theme);
            left += columns.ring + columns.gap;
        }
        const float center = left + columns.generation / 2;
        page.write_centered(nobody ? "-" : std::to_string(count.max_generation), center, lower_top + 34,
                            big_size, nobody ? theme.colors.dim : theme.colors.bright, columns.generation);
        page.write_centered("Generation", center, bottom, small_size, theme.colors.dim, columns.generation);
        page.explain(page.rect(left, lower_top, columns.generation, bottom - lower_top),
                     "evo.hud.generation");
        left += columns.generation + columns.gap;
        lay_icons(page, picture, built, left, columns.step, lower_top + 3, 11, bottom - 14,
                  columns.labels ? std::optional(bottom) : std::nullopt, theme);
        return picture;
    }

    if (sections.lower) {
        const auto rings = static_cast<float>(gauges.size());
        const float ring = std::clamp((width - 110) / rings - 4, least_tall_ring, tall_ring);
        const float curve = width - rings * ring - 8;
        lay_curve(page, picture, history, 0, curve, tall_curve, theme);
        float left = curve + 8;
        for (const auto &gauge : gauges) {
            lay_ring(page, picture, gauge, left, ring, lower_top, tall_lower, 1, theme);
            left += ring;
        }
    }
    float line = sections.lower ? tall_lower : below_line;
    if (sections.village) {
        const float step = width / static_cast<float>(std::max(built.size(), fewest_cells));
        lay_icons(page, picture, built, 0, step, tall_lower + 11, 10.5f, tall_village, std::nullopt, theme);
        line = tall_village;
    }
    if (sections.foot) {
        line += foot_row;
        const float needed = page.width(generation, 1) + page.width(births, 1) + 14;
        const float size = std::min(1.f, width / needed);
        page.explain(page.write(generation, 0, line, size, theme.colors.text), "evo.hud.generation");
        page.explain(page.write(births, width - page.width(births, size), line, size, theme.colors.dim),
                     "evo.hud.time");
    }
    return picture;
}

namespace {
class Pen {
  public:
    Pen(Runtime &runtime, Rect icon, Color color)
        : runtime_(runtime), center_(icon.center()), unit_(icon.size.x / 26), color_(color) {}

    void shape(std::initializer_list<Vec2> points) const {
        std::vector<Vec2> world;
        for (const auto point : points)
            world.push_back(placed(point));
        runtime_.renderer().polygon(world, color_);
    }
    void stroke(Vec2 from, Vec2 to, float width) const {
        runtime_.renderer().line(placed(from), placed(to), length(width), color_);
    }
    void disc(Vec2 at, float radius) const { runtime_.renderer().circle(placed(at), length(radius), color_); }
    void hole(Vec2 at, float radius, Color behind) const {
        runtime_.renderer().circle(placed(at), length(radius), behind);
    }
    void ring(float radius, float width, float share) const {
        draw_ring(runtime_, placed({}), length(radius), share, width * unit_, color_, color_);
    }

  private:
    Vec2 placed(Vec2 point) const { return runtime_.camera.screen_to_world(center_ + point * unit_); }
    float length(float pixels) const { return pixels * unit_ / runtime_.camera.pixels_per_unit; }
    Runtime &runtime_;
    Vec2 center_;
    float unit_;
    Color color_;
};

void draw_built(Runtime &runtime, const BuiltIcon &icon, Color behind) {
    const Pen pen(runtime, icon.icon, icon.lit ? look_of(icon.built).color : unlit);
    switch (icon.built) {
    case Built::camps:
        pen.disc({}, 4);
        for (const Vec2 stone : {Vec2{0, -11}, Vec2{7.8f, -7.8f}, Vec2{11, 0}, Vec2{7.8f, 7.8f}, Vec2{0, 11},
                                 Vec2{-7.8f, 7.8f}, Vec2{-11, 0}, Vec2{-7.8f, -7.8f}})
            pen.disc(stone, 2.7f);
        break;
    case Built::fires:
        pen.disc({0, 5}, 7.5f);
        pen.shape({{-7.2f, 3}, {-4, -5}, {0, -13}, {4, -5}, {7.2f, 3}});
        break;
    case Built::huts:
        pen.shape({{-13, 0}, {0, -12}, {13, 0}});
        pen.shape({{-9, 0}, {-3, 0}, {-3, 11}, {-9, 11}});
        pen.shape({{3, 0}, {9, 0}, {9, 11}, {3, 11}});
        pen.shape({{-3, 0}, {3, 0}, {3, 3}, {-3, 3}});
        break;
    case Built::fields:
        pen.stroke({-12, 11}, {12, 11}, 3);
        for (const float stalk : {-8.f, 0.f, 8.f}) {
            const float top = stalk == 0 ? -6.f : -2.f;
            pen.stroke({stalk, 11}, {stalk, top}, 2.5f);
            pen.stroke({stalk, top + 1}, {stalk - 4, top - 5}, 2.5f);
            pen.stroke({stalk, top + 1}, {stalk + 4, top - 5}, 2.5f);
        }
        break;
    case Built::carts:
        pen.shape({{-13, -7}, {11, -7}, {8, 3}, {-9, 3}});
        pen.disc({-5, 8}, 4);
        pen.disc({5, 8}, 4);
        break;
    case Built::kilns:
        pen.disc({0, -1}, 10);
        pen.shape({{-10, -1}, {10, -1}, {10, 11}, {-10, 11}});
        pen.hole({0, 5}, 4, behind);
        kinetra::overlay::draw_rectangle(runtime, icon.icon.center() + Vec2{-4, 5} * (icon.icon.size.x / 26),
                                         Vec2{8, 6.5f} * (icon.icon.size.x / 26), behind);
        break;
    case Built::metal:
        pen.shape({{-8, 0}, {8, 0}, {12, 9}, {-12, 9}});
        pen.shape({{-4, -10}, {4, -10}, {7, -3}, {-7, -3}});
        break;
    case Built::engines:
        pen.ring(7, 5, 1);
        pen.stroke({0, -13}, {0, -8}, 4);
        pen.stroke({0, 8}, {0, 13}, 4);
        pen.stroke({-13, 0}, {-8, 0}, 4);
        pen.stroke({8, 0}, {13, 0}, 4);
        break;
    case Built::mines:
        pen.stroke({-7, 11}, {5, -6}, 3);
        pen.stroke({-5, -11}, {4, -8}, 3.5f);
        pen.stroke({4, -8}, {11, 3}, 3.5f);
        break;
    case Built::wedges:
        pen.shape({{-12, 8}, {12, -6}, {12, 8}});
        break;
    case Built::rift:
        pen.shape({{-11, -11}, {-3, -11}, {-6, -3}, {-1, 3}, {-4, 11}, {-11, 11}});
        pen.shape({{2, -11}, {11, -11}, {11, 11}, {1, 11}, {4, 3}, {-1, -3}});
        break;
    }
}

void draw_curve(Runtime &runtime, const LivingCurve &curve, const ui::Theme &theme) {
    const auto &camera = runtime.camera;
    const float foot = curve.bounds.bottom();
    const auto fill = [&](const std::vector<Vec2> &line, Color color) {
        for (std::size_t point = 1; point < line.size(); ++point) {
            const auto from = line[point - 1], to = line[point];
            const std::array<Vec2, 4> piece{camera.screen_to_world({from.x, foot}),
                                            camera.screen_to_world(from), camera.screen_to_world(to),
                                            camera.screen_to_world({to.x, foot})};
            runtime.renderer().polygon(piece, color);
        }
    };
    kinetra::overlay::draw_rectangle(runtime, {curve.bounds.left(), foot}, {curve.bounds.size.x, 1},
                                     theme.colors.border);
    fill(curve.living, {0.14f, 0.27f, 0.38f});
    fill(curve.hunters, theme.colors.danger);
    for (std::size_t point = 1; point < curve.living.size(); ++point)
        screen_line(runtime, curve.living[point - 1], curve.living[point], 2, curve_color);
    if (!curve.living.empty())
        runtime.renderer().circle(camera.screen_to_world(curve.living.back()), 4 / camera.pixels_per_unit,
                                  living_color);
}
}

void draw_statistics_picture(Runtime &runtime, const ui::Theme &theme, const StatisticsPicture &picture) {
    auto behind = theme.colors.surface;
    behind.a = 1;
    if (picture.parts.empty())
        kinetra::overlay::draw_rectangle(runtime, picture.band.corner, picture.band.size, unlit);
    for (const auto &part : picture.parts)
        kinetra::overlay::draw_rectangle(runtime, part.bar.corner, part.bar.size, look_of(part.end).fill);
    if (picture.curve)
        draw_curve(runtime, *picture.curve, theme);
    for (const auto &ring : picture.rings)
        draw_ring(runtime, runtime.camera.screen_to_world(ring.center),
                  ring.radius / runtime.camera.pixels_per_unit, ring.share, ring.width, ring.color, unlit,
                  true);
    for (const auto &icon : picture.icons)
        draw_built(runtime, icon, behind);
    for (const auto &text : picture.texts)
        ui::draw_text(runtime, theme, ui::TextRole::body, text.words, text.rect.corner,
                      text.size / theme.style(ui::TextRole::body).size, text.color);
}

}
