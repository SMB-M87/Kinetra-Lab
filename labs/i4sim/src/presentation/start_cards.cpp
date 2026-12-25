#include "i4sim/presentation/start_cards.h"

#include "i4sim/presentation/detail/floor_editor_style.h"
#include "i4sim/presentation/detail/world_view.h"
#include "i4sim/presentation/theme.h"

#include <kinetra/view/pixel_canvas.h>
#include <kinetra/view/ui/layout.h>

#include <algorithm>
#include <exception>
#include <utility>

namespace i4sim {
namespace {
using editor_style::stop_share;
using kinetra::Color;
using kinetra::PixelCanvas;
using kinetra::RgbaImage;
using kinetra::ui::Rect;

constexpr int picture_width = 384, picture_height = 216;
constexpr Vec2 picture_size{picture_width, picture_height};
constexpr float picture_margin = 7, plus_reach = 24, plus_half_width = 3;
constexpr float border_width = 2, smallest_hatched_wall = 10;
constexpr Vec2 sheet_size{38, 50};
constexpr int sheet_fold = 13, sheet_line = 3, sheet_rows = 3;
constexpr int hatch_step = 5;
constexpr Color picture_background{8.f / 255, 8.f / 255, 8.f / 255};

PixelCanvas blank_picture() {
    return {picture_width, picture_height, picture_background};
}

std::shared_ptr<const RgbaImage> image(const PixelCanvas &canvas) {
    return std::make_shared<const RgbaImage>(canvas.width(), canvas.height(), canvas.pixels());
}

void draw_wall(PixelCanvas &canvas, Rect wall) {
    if (wall.size.x < smallest_hatched_wall) {
        canvas.rectangle(wall, disruption_color::closed);
        return;
    }
    canvas.rectangle(wall, plan_color::blocked_cell);
    for (int y = int(wall.top()); y < int(wall.bottom()); ++y)
        for (int x = int(wall.left()); x < int(wall.right()); ++x)
            if ((x + y) % hatch_step == 0)
                canvas.rectangle({{float(x), float(y)}, {1, 1}}, disruption_color::closed);
    canvas.outline(wall, 1, disruption_color::closed);
}

std::shared_ptr<const RgbaImage> new_floor_picture() {
    auto canvas = blank_picture();
    const Vec2 middle = picture_size / 2;
    const Vec2 across{plus_reach, plus_half_width}, down{plus_half_width, plus_reach};
    const auto accent = theme().colors.accent;
    canvas.rectangle({middle - across, across * 2}, accent);
    canvas.rectangle({middle - down, down * 2}, accent);
    return image(canvas);
}

std::shared_ptr<const RgbaImage> open_file_picture() {
    auto canvas = blank_picture();
    const Rect sheet{(picture_size - sheet_size) / 2, sheet_size};
    const Rect fold{{sheet.right() - sheet_fold, sheet.top()}, {sheet_fold, sheet_fold}};
    const auto accent = theme().colors.accent;
    canvas.outline(sheet, sheet_line, accent);
    canvas.rectangle(fold, picture_background);
    for (int down = 0; down < sheet_fold; ++down)
        for (int across = 0; across <= down; ++across)
            if (across < sheet_line || down >= sheet_fold - sheet_line || down - across < sheet_line)
                canvas.rectangle({fold.corner + Vec2{float(across), float(down)}, {1, 1}}, accent);
    for (int row = 0; row < sheet_rows; ++row)
        canvas.rectangle({{sheet.left() + 3 * sheet_line, fold.bottom() + 5 + float(row * 3 * sheet_line)},
                          {sheet.size.x - 6 * sheet_line, sheet_line}},
                         accent);
    return image(canvas);
}

std::shared_ptr<const RgbaImage> picture_or_none(const Blueprint &floor) {
    try {
        return floor_picture(floor);
    } catch (const std::exception &) {
        return nullptr;
    }
}
}

std::shared_ptr<const RgbaImage> floor_picture(const Blueprint &floor) {
    auto canvas = blank_picture();
    const float scale = std::min((picture_size.x - 2 * picture_margin) / floor.dimension.x,
                                 (picture_size.y - 2 * picture_margin) / floor.dimension.y);
    const Vec2 corner = (picture_size - floor.dimension * scale) / 2;
    const auto at_least_a_pixel = [](Vec2 size) {
        return Vec2{std::max(1.f, size.x), std::max(1.f, size.y)};
    };
    const Rect around = kinetra::ui::snapped({corner, floor.dimension * scale});
    const Rect whole{around.corner, at_least_a_pixel(around.size)};
    const Vec2 last = whole.corner + whole.size - Vec2{1, 1};
    const auto box = [&](Vec2 low, Vec2 size) {
        const Rect area = kinetra::ui::snapped({corner + low * scale, size * scale});
        const bool starts_in_width = low.x < floor.dimension.x, starts_in_height = low.y < floor.dimension.y;
        return Rect{{starts_in_width ? std::min(area.corner.x, last.x) : area.corner.x,
                     starts_in_height ? std::min(area.corner.y, last.y) : area.corner.y},
                    at_least_a_pixel(area.size)};
    };
    canvas.rectangle(whole, plan_color::floor);
    for (const auto &zone : floor.zones)
        draw_wall(canvas, box(zone.position, zone.dimension));
    const Vec2 cell = floor.cell_size, mover{floor.mover_max_extent, floor.mover_max_extent};
    for (const auto &station : floor.producers)
        canvas.rectangle(
            box(station.processing_position + mover * ((1 - stop_share) / 2), mover * stop_share),
            stop_color(station_color(station.model)));
    for (const auto &station : floor.producers) {
        const Rect place = box(station.position - cell / 2, cell);
        canvas.rectangle(place, plan_color::blocked_cell);
        if (station.rectangular)
            canvas.rectangle(place, station_color(station.model));
        else
            canvas.circle(place.center(), place.size.x / 2, station_color(station.model));
    }
    for (const auto &each : floor.movers)
        canvas.rectangle(box(each.position, mover_spec(each.model).dimension), mover_color::normal);
    canvas.outline(kinetra::ui::inset(whole, {-border_width, -border_width}), border_width,
                   plan_color::border);
    return image(canvas);
}

std::string floor_card_text(const FloorFile &file, FloorTime now) {
    switch (file.state) {
    case FloorState::fresh:
    case FloorState::saved:
        return changed_text(file.changed, now);
    case FloorState::unsaved:
        return "Not saved, gone when you leave i4sim: " + file.trouble + ".";
    case FloorState::newer:
    case FloorState::unreadable:
        break;
    }
    return "Cannot be opened. It is kept as " + file.entry + ". " + file.trouble + ".";
}

std::vector<StartCard> own_cards(FloorFiles &files) {
    auto list = files.list();
    std::vector<StartCard> cards;
    const bool full = files.full();
    const auto most = "You have " + std::to_string(most_kept_floors) + " floors, the most there can be: ";
    cards.push_back(
        {.kind = StartCardKind::new_floor,
         .name = "NEW FLOOR",
         .text = full ? most + "a new one is not saved." : "Start from a small floor that already runs.",
         .picture = new_floor_picture()});
    cards.push_back({.kind = StartCardKind::open_file,
                     .name = "OPEN A FILE",
                     .text = full ? most + "delete one first." : "A floor that somebody saved as a file.",
                     .picture = open_file_picture()});
    if (!list.trouble.empty())
        cards.push_back({.kind = StartCardKind::broken, .name = "YOUR FLOORS", .text = list.trouble});
    for (auto &file : list.floors) {
        const bool opens = file.floor.has_value();
        cards.push_back({.kind = opens ? StartCardKind::own : StartCardKind::broken,
                         .name = file.name,
                         .text = floor_card_text(file, files.now()),
                         .picture = opens ? picture_or_none(*file.floor) : nullptr,
                         .floor = std::move(file)});
    }
    return cards;
}

StartCard shipped_card(const CatalogCard &card) {
    return {.kind = card.showcase ? StartCardKind::scene : StartCardKind::blueprint,
            .name = card.name,
            .text = card.text,
            .path = card.path};
}

std::shared_ptr<const RgbaImage> shipped_picture(const StartCard &card) {
    try {
        return floor_picture(load_blueprint(card.path));
    } catch (const std::exception &) {
        return nullptr;
    }
}
}
