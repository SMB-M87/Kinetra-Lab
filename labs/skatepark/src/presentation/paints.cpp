#include "skatepark/presentation/paints.h"

#include "skatepark/look.h"
#include "skatepark/pieces.h"
#include "skatepark/presentation/murals.h"

#include <kinetra/simulation/quaternion.h>

#include <algorithm>
#include <utility>
#include <variant>

namespace skatepark {
namespace {

using kinetra::Vec3;

constexpr float level = 0.9f, any_way_up = 0.05f, upright = 0.9f;
constexpr float deep = 2, thin = 0.05f, least_side = 0.1f;

class Painter {
  public:
    explicit Painter(const Part &part) : pose_(pose(part)) {}

    void paint(Art art, Vec3 center, Vec3 across, Vec3 up, float depth, float straight) {
        if (kinetra::length(across) < least_side || kinetra::length(up) < least_side)
            return;
        found_.push_back(
            {kinetra::rotated(kinetra::normalized(kinetra::cross(across, up)), pose_.rotation), straight,
             mural(art, kinetra::to_world(pose_, center), kinetra::rotated(across, pose_.rotation),
                   kinetra::rotated(up, pose_.rotation), depth)});
    }
    void slope(Art art, kinetra::Aabb box, float deck, float height) {
        const Vec3 foot{box.max.x, 0, 0}, lip{box.min.x + deck, 0, height}, up = lip - foot;
        const float margin = std::min(2 * look::mural_margin / kinetra::length(up), 0.5f);
        const float width = box.max.y - box.min.y;
        paint(art, (foot + lip) / 2, {0, std::max(width - 2 * look::mural_margin, width / 2), 0},
              up * (1 - margin), deep, any_way_up);
    }
    void box(kinetra::Aabb box, float bottom, float top) {
        const auto middle = box.center();
        const auto half = box.half_extents();
        const bool lengthwise = half.x >= half.y;
        const Vec3 along = lengthwise ? Vec3{2 * half.x, 0, 0} : Vec3{0, 2 * half.y, 0};
        const Vec3 aside = lengthwise ? Vec3{0, 2 * half.y, 0} : Vec3{-2 * half.x, 0, 0};
        paint(Art::wax, kinetra::at_height(middle, top), along, aside, thin, level);
        const Vec3 side = kinetra::at_height(middle, (bottom + top) / 2), up{0, 0, top - bottom};
        paint(Art::blocks, side - aside / 2, along, up, thin, upright);
        paint(Art::blocks, side + aside / 2, -along, up, thin, upright);
    }
    std::vector<Paint> taken() { return std::move(found_); }

  private:
    kinetra::Pose pose_;
    std::vector<Paint> found_;
};

Art slope_art(const Part &part) {
    const float width = part.sizes[Size::width], height = part.sizes[Size::height];
    if (width > 3 * height)
        return Art::ribbon;
    return part.kind == PartKind::quarter ? Art::sunburst : Art::chevrons;
}

}

std::vector<Paint> part_paints(const Part &part, std::size_t which) {
    Painter painter(part);
    const auto box = extent(part);
    const float height = part.sizes[Size::height];
    switch (part.kind) {
    case PartKind::ground:
        if (const auto half = box.half_extents();
            part.surface == Surface::asphalt && 2 * std::min(half.x, half.y) >= look::disc_room)
            painter.paint(Art::disc, {}, {2 * look::disc_radius, 0, 0}, {0, 2 * look::disc_radius, 0}, thin,
                          level);
        break;
    case PartKind::bowl:
        if (which == 0) {
            const float share = look::bowl_mural_share;
            painter.paint(Art::bowl, {0, part.sizes[Size::basin_offset], height - part.sizes[Size::radius]},
                          {part.sizes[Size::basin_length] * share, 0, 0},
                          {0, part.sizes[Size::basin_width] * share, 0}, thin, level);
        }
        break;
    case PartKind::quarter:
        if (which == 0)
            painter.slope(slope_art(part), box, part.sizes[Size::deck], height);
        break;
    case PartKind::bank:
        painter.slope(slope_art(part), box, part.sizes[Size::deck], height);
        break;
    case PartKind::kicker:
        painter.slope(Art::chevrons, box, part.sizes[Size::crest], height);
        break;
    case PartKind::ledge:
    case PartKind::pad:
        painter.box(box, 0, height);
        break;
    case PartKind::funbox:
        if (const auto whole = pieces(part); which > 0 && which < whole.size())
            painter.box(whole[which].box, whole[which].bottom, whole[which].top);
        break;
    default:
        break;
    }
    return painter.taken();
}

std::optional<kinetra::Mural> coping_paint(const Part &part, const kinetra::Solid &solid) {
    const auto *tube = std::get_if<kinetra::Tube>(&solid.shape());
    const bool edged = part.kind == PartKind::quarter || part.kind == PartKind::bowl;
    if (!edged || !tube || tube->size().bend > 0)
        return std::nullopt;
    const Vec3 along = kinetra::rotated({tube->size().length, 0, 0}, solid.pose().rotation);
    const Vec3 aside = kinetra::normalized(kinetra::cross({0, 0, 1}, along)) * (4 * coping_radius);
    return mural(Art::worn_paint, solid.pose().position + along / 2, along, aside, deep);
}

}
