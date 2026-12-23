#include "i4sim/presentation/start_cards.h"

#include "i4sim/presentation/detail/floor_editor_style.h"
#include "i4sim/presentation/detail/world_view.h"
#include "i4sim/presentation/theme.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <exception>
#include <utility>

namespace i4sim {
namespace {
using editor_style::stop_share;
using kinetra::Color;
using kinetra::RgbaImage;

constexpr int picture_width = 384, picture_height = 216, picture_margin = 7;
constexpr int plus_reach = 24, plus_half_width = 3;
constexpr int sheet_half_width = 19, sheet_half_height = 25, sheet_fold = 13, sheet_line = 3;
constexpr int hatch_step = 5, smallest_hatched_wall = 10;
constexpr Color picture_background{8.f / 255, 8.f / 255, 8.f / 255};

struct Box {
    int left{}, top{}, right{}, bottom{};
};

class Canvas {
  public:
    Canvas() : pixels_(std::size_t(picture_width) * picture_height * channels) {
        fill({0, 0, picture_width, picture_height}, picture_background);
    }

    template <class Inside> void paint(Box box, Color color, const Inside &inside) {
        const std::array bytes{byte(color.r), byte(color.g), byte(color.b), std::uint8_t{255}};
        const Box seen = visible(box);
        for (int y = seen.top; y < seen.bottom; ++y)
            for (int x = seen.left; x < seen.right; ++x)
                if (inside(x, y))
                    std::ranges::copy(bytes, at(x, y));
    }
    void fill(Box box, Color color) {
        const Box seen = visible(box);
        if (seen.left >= seen.right)
            return;
        paint({seen.left, seen.top, seen.right, std::min(seen.top + 1, seen.bottom)}, color,
              [](int, int) { return true; });
        for (int y = seen.top + 1; y < seen.bottom; ++y)
            std::copy(at(seen.left, seen.top), at(seen.right, seen.top), at(seen.left, y));
    }
    void outline(Box box, int width, Color color) {
        fill({box.left, box.top, box.right, box.top + width}, color);
        fill({box.left, box.bottom - width, box.right, box.bottom}, color);
        fill({box.left, box.top, box.left + width, box.bottom}, color);
        fill({box.right - width, box.top, box.right, box.bottom}, color);
    }
    void circle(Box box, Color color) {
        const int across = box.right - box.left, down = box.bottom - box.top;
        paint(box, color, [&](int x, int y) {
            const int from_x = 2 * (x - box.left) + 1 - across, from_y = 2 * (y - box.top) + 1 - down;
            return from_x * from_x + from_y * from_y <= across * across;
        });
    }
    void wall(Box box) {
        fill(box, plan_color::blocked_cell);
        if (box.right - box.left < smallest_hatched_wall) {
            fill(box, disruption_color::closed);
            return;
        }
        paint(box, disruption_color::closed, [](int x, int y) { return (x + y) % hatch_step == 0; });
        outline(box, 1, disruption_color::closed);
    }
    std::shared_ptr<const RgbaImage> image() const {
        return std::make_shared<const RgbaImage>(picture_width, picture_height, pixels_);
    }

  private:
    static constexpr int channels = 4;
    static std::uint8_t byte(float channel) { return std::uint8_t(channel * 255); }
    static Box visible(Box box) {
        return {std::max(0, box.left), std::max(0, box.top), std::min(picture_width, box.right),
                std::min(picture_height, box.bottom)};
    }
    std::vector<std::uint8_t>::iterator at(int x, int y) {
        return pixels_.begin() + (std::ptrdiff_t(y) * picture_width + x) * channels;
    }

    std::vector<std::uint8_t> pixels_;
};

std::shared_ptr<const RgbaImage> new_floor_picture() {
    Canvas canvas;
    const int x = picture_width / 2, y = picture_height / 2;
    const auto accent = theme().colors.accent;
    canvas.fill({x - plus_reach, y - plus_half_width, x + plus_reach, y + plus_half_width}, accent);
    canvas.fill({x - plus_half_width, y - plus_reach, x + plus_half_width, y + plus_reach}, accent);
    return canvas.image();
}

std::shared_ptr<const RgbaImage> open_file_picture() {
    Canvas canvas;
    const int x = picture_width / 2, y = picture_height / 2;
    const Box sheet{x - sheet_half_width, y - sheet_half_height, x + sheet_half_width, y + sheet_half_height};
    const Box fold{sheet.right - sheet_fold, sheet.top, sheet.right, sheet.top + sheet_fold};
    const auto accent = theme().colors.accent;
    canvas.outline(sheet, sheet_line, accent);
    canvas.fill(fold, picture_background);
    canvas.paint(fold, accent, [&fold](int px, int py) {
        const int from_left = px - fold.left, down = py - fold.top;
        return down >= from_left &&
               (from_left < sheet_line || down >= sheet_fold - sheet_line || down - from_left < sheet_line);
    });
    for (int row = 0; row < 3; ++row) {
        const int top = fold.bottom + 5 + row * 3 * sheet_line;
        canvas.fill({sheet.left + 3 * sheet_line, top, sheet.right - 3 * sheet_line, top + sheet_line},
                    accent);
    }
    return canvas.image();
}
}

std::shared_ptr<const RgbaImage> floor_picture(const Blueprint &floor) {
    Canvas canvas;
    const float scale = std::min(float(picture_width - 2 * picture_margin) / floor.dimension.x,
                                 float(picture_height - 2 * picture_margin) / floor.dimension.y);
    const Vec2 corner = (Vec2{float(picture_width), float(picture_height)} - floor.dimension * scale) / 2;
    const auto box = [&](Vec2 low, Vec2 size) {
        const Vec2 from = corner + low * scale, to = from + size * scale;
        return Box{int(from.x), int(from.y), std::max(int(from.x) + 1, int(to.x)),
                   std::max(int(from.y) + 1, int(to.y))};
    };
    const Box whole = box({}, floor.dimension);
    canvas.fill(whole, plan_color::floor);
    for (const auto &zone : floor.zones)
        canvas.wall(box(zone.position, zone.dimension));
    const Vec2 cell = floor.cell_size, mover{floor.mover_max_extent, floor.mover_max_extent};
    for (const auto &station : floor.producers)
        canvas.fill(box(station.processing_position + mover * ((1 - stop_share) / 2), mover * stop_share),
                    stop_color(station_color(station.model)));
    for (const auto &station : floor.producers) {
        const Box place = box(station.position - cell / 2, cell);
        canvas.fill(place, plan_color::blocked_cell);
        if (station.rectangular)
            canvas.fill(place, station_color(station.model));
        else
            canvas.circle(place, station_color(station.model));
    }
    for (const auto &each : floor.movers)
        canvas.fill(box(each.position, mover_spec(each.model).dimension), mover_color::normal);
    canvas.outline({whole.left - 2, whole.top - 2, whole.right + 2, whole.bottom + 2}, 2, plan_color::border);
    return canvas.image();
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
    auto list = files.list();
    if (!list.trouble.empty())
        cards.push_back({.kind = StartCardKind::broken, .name = "YOUR FLOORS", .text = list.trouble});
    for (auto &file : list.floors) {
        const bool opens = file.floor.has_value();
        cards.push_back({.kind = opens ? StartCardKind::own : StartCardKind::broken,
                         .name = file.name,
                         .text = floor_card_text(file, files.now()),
                         .picture = opens ? floor_picture(*file.floor) : nullptr,
                         .floor = std::move(file)});
    }
    return cards;
}

StartCard shipped_card(const CatalogCard &card) {
    StartCard result{.kind = card.showcase ? StartCardKind::scene : StartCardKind::blueprint,
                     .name = card.name,
                     .text = card.text,
                     .path = card.path};
    try {
        result.picture = floor_picture(load_blueprint(card.path));
    } catch (const std::exception &) {
        result.picture = nullptr;
    }
    return result;
}
}
