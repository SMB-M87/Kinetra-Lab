#include "skatepark/presentation/parks_screen.h"

#include "skatepark/presentation/build_mode.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/ui/draw.h>
#include <kinetra/runtime/ui/status_strip.h>
#include <kinetra/runtime/ui/widgets.h>
#include <kinetra/simulation/math.h>
#include <kinetra/view/ui/touch_target.h>

#include <algorithm>
#include <array>
#include <limits>
#include <span>
#include <stdexcept>
#include <utility>

namespace skatepark {
namespace {

namespace ui = kinetra::ui;
using kinetra::Key;
using kinetra::UiAction;
using kinetra::Vec2;

constexpr float edge = 8, gap = 4, widest_panel = 520, header_button = 74;
constexpr float mouse_height = 24, touch_height = 44;
constexpr std::string_view name_card = "skatepark.parks.name";
constexpr std::size_t most_rows = 9, told_lines = 3;
constexpr double reading_time = 6;
constexpr std::size_t names_in_a_turn = 36, reason_beside_a_name = 90, name_beside_a_reason = 28;
constexpr std::string_view cannot_be_drawn =
    "This park has more shapes than a phone can draw, so it cannot be opened.";
constexpr std::array controller{Key::pad_a,    Key::pad_b,    Key::pad_up,
                                Key::pad_down, Key::pad_left, Key::pad_right};

struct Choice {
    ParksButton button;
    std::string label;
    std::string_view card;
    bool usable{true};
};

std::string in_quotes(std::string_view name) {
    return '"' + std::string(name) + '"';
}

std::string about(std::string_view name, std::string_view reason) {
    return in_quotes(kinetra_lab::shortened(name, name_beside_a_reason)) + std::string(reason);
}

std::string too_many_shapes(std::string_view name) {
    return about(name, " has more shapes than a phone can draw, so it cannot be opened.");
}

std::string shown_name(std::string_view name) {
    return kinetra_lab::shortened(without_controls(name), kinetra_lab::longest_shown_name);
}

std::string with_names(const std::string &reason, const std::string &names) {
    return names.empty() ? reason : kinetra_lab::shortened(reason, reason_beside_a_name) + " (" + names + ')';
}

std::optional<ParkModel> drawable(const Park &park) {
    try {
        ParkModel model(park);
        if (model.triangles() <= most_park_triangles)
            return model;
    } catch (const std::invalid_argument &) {
        return std::nullopt;
    }
    return std::nullopt;
}

std::string fitting(const ui::Theme &theme, const std::string &text, float width) {
    return ui::elided(text, width, [&theme](std::string_view part) {
        return ui::text_width(theme, ui::TextRole::body, part);
    });
}

void add_line(ParksPicture &picture, ui::Rect across, std::span<const Choice> choices) {
    const auto count = static_cast<float>(choices.size());
    const float width = (across.size.x - gap * (count - 1)) / count;
    const std::size_t line = picture.cells.empty() ? 0 : picture.cells.back().line + 1;
    float left = across.left();
    for (const auto &choice : choices) {
        picture.cells.push_back({.rect = {{left, across.top()}, {width, across.size.y}},
                                 .press = {choice.button},
                                 .label = choice.label,
                                 .card = choice.card,
                                 .usable = choice.usable,
                                 .line = line});
        left += width + gap;
    }
}

void add_text(ParksPicture &picture, const ui::Theme &theme, ui::Rect inside, std::string_view text,
              std::size_t most, bool refused) {
    auto lines = ui::wrap_text(theme, ui::TextRole::body, text, inside.size.x);
    if (lines.size() > most) {
        lines.resize(most);
        lines.back() += "...";
        lines.back() = fitting(theme, lines.back(), inside.size.x);
    }
    float top = inside.top();
    for (auto &line : lines) {
        picture.words.push_back({.at = {inside.left(), top}, .text = std::move(line), .refused = refused});
        top += theme.metrics.row_height;
    }
}

}

ParksScreen::ParksScreen(std::shared_ptr<kinetra_lab::Store> store,
                         std::shared_ptr<kinetra_lab::PageFiles> page, Park standard, const Spot &start,
                         bool silent)
    : shelf_(store), files_(std::move(page)), copy_(std::move(store), silent),
      standard_{std::string(standard_name), std::move(standard), start}, kept_(standard_.park) {
}

void ParksScreen::begin(const Park &now, const kinetra::Input &input, kinetra::Device device) {
    shelf_.look();
    if (!entry_.empty() && !shelf_.at(entry_) && shelf_.message().empty()) {
        entry_.clear();
        kept_.reset();
    }
    visible_ = true;
    unsaved_ = unsaved(now);
    then_ = Then::nothing;
    selected_ = shelf_.at(entry_) ? entry_ : std::string();
    first_ = 0;
    picture_ = {};
    actions_ = {.device = device};
    notice(input);
    tell(shelf_.message(), !shelf_.message().empty());
}

void ParksScreen::show(const Park &now, const kinetra::Input &input, kinetra::Device device) {
    begin(now, input, device);
    to_list({ParksButton::park, row_of(selected_)});
    if (note_.text.empty() && !copy_.message().empty())
        tell(copy_.message() + '.', true);
}

void ParksScreen::ask_to_leave(const Park &now, const kinetra::Input &input, kinetra::Device device) {
    begin(now, input, device);
    then_ = Then::leave;
    ask(Question::leave);
}

std::string ParksScreen::entry_of(std::size_t row) const {
    return row == 0 || row > shelf_.parks().size() ? std::string() : shelf_.parks()[row - 1].entry;
}

std::size_t ParksScreen::row_of(std::string_view entry) const {
    const auto &parks = shelf_.parks();
    const auto found = std::ranges::find(parks, entry, &ShelfPark::entry);
    return found == parks.end() ? 0 : static_cast<std::size_t>(found - parks.begin()) + 1;
}

std::string ParksScreen::name_of(std::string_view entry) const {
    const auto *park = shelf_.at(entry);
    return park ? park->name : std::string(standard_name);
}

bool ParksScreen::selected_opens() const {
    const auto *park = shelf_.at(selected_);
    return !park || !park->read || park->opens();
}

std::string ParksScreen::told() const {
    if (!note_.text.empty())
        return note_.text;
    if (page_ == ParksPage::name)
        return field_.text.empty() && !renaming_ ? "Type a name, or KEEP " + in_quotes(offered_) + '.'
                                                 : "ENTER or KEEP keeps this name.";
    if (page_ == ParksPage::question) {
        switch (question_) {
        case Question::replace:
            return "You already have a park named " + in_quotes(field_.text) + ". Replace it with this one?";
        case Question::remove:
            return "Remove " + in_quotes(name_of(selected_)) + "? It cannot be brought back.";
        case Question::open:
            if (!apart_.empty())
                return "The park in the builder is this file with changes. SAVE FIRST keeps them as " +
                       in_quotes(apart_) + '.';
            [[fallthrough]];
        case Question::leave:
            return "The park in the builder has changes that are not saved. Save them first?";
        case Question::resume:
            return !waiting()                        ? std::string()
                   : copy_.waiting()->file.ridable() ? "Go on with the changes you did not save in " +
                                                           in_quotes(copy_.waiting()->file.kept.name) + '?'
                                                     : copy_.waiting()->file.message + '.';
        }
    }
    const auto *park = shelf_.at(selected_);
    if (!park)
        return "This park comes with Skatepark and always stays as it is. COPY it, or save your own beside "
               "it.";
    if (!park->read)
        return "Reading this park.";
    return park->opens() ? in_quotes(park->name) + " has " + std::to_string(park->parts) +
                               (park->parts == 1 ? " part." : " parts.")
                         : park->message + '.';
}

ParksPicture ParksScreen::layout(const ui::Theme &theme, Vec2 viewport) const {
    ParksPicture picture;
    const float top = kinetra::SettingsOverlay::toolbar_height + gap;
    const float width = std::min(viewport.x - 2 * edge, widest_panel);
    const float room = viewport.y - top - edge;
    const float padding = theme.metrics.padding;
    picture.panel = {{(viewport.x - width) / 2, top}, {width, room}};
    if (page_ == ParksPage::list)
        list_page(picture, theme, room);
    else if (page_ == ParksPage::name)
        name_page(picture, theme);
    else
        question_page(picture, theme);
    const auto title = page_ == ParksPage::list   ? "PARKS"
                       : page_ == ParksPage::name ? (renaming_ ? "RENAME THIS PARK" : "NAME THIS PARK")
                                                  : (question_ == Question::remove    ? "REMOVE THIS PARK"
                                                     : question_ == Question::replace ? "REPLACE THAT PARK"
                                                                                      : "NOT SAVED");
    picture.words.push_back(
        {.at = picture.panel.corner + Vec2{padding, padding}, .text = title, .heading = true});
    const float down = (room - picture.panel.size.y) / 2;
    const auto lower = [&](ui::Rect &rect) { rect.corner.y += down; };
    lower(picture.panel);
    lower(picture.list);
    lower(picture.told);
    if (picture.field)
        lower(*picture.field);
    for (auto &cell : picture.cells)
        lower(cell.rect);
    for (auto &words : picture.words)
        words.at.y += down;
    return picture;
}

void ParksScreen::list_page(ParksPicture &picture, const ui::Theme &theme, float room) const {
    const float height = actions_.device == kinetra::Device::touch ? touch_height : mouse_height;
    const float padding = theme.metrics.padding, line = theme.metrics.row_height;
    const float left = picture.panel.left() + padding, width = picture.panel.size.x - 2 * padding;
    const float told_height = static_cast<float>(told_lines) * line;
    const float tall = std::max(height, 2 * line);
    const float around = 2 * padding + line + tall + 2 * height + told_height + 5 * gap;
    const float free = std::max((room - around) / (height + gap), 1.f);
    picture.shown = std::min({static_cast<std::size_t>(free), rows(), most_rows});
    picture.first = std::min(first_, rows() - picture.shown);
    float top = picture.panel.top() + padding + line;

    const float buttons = 2 * header_button + gap;
    const std::array header{Choice{ParksButton::save, "SAVE", "skatepark.parks.save", unsaved_},
                            Choice{ParksButton::save_as, "SAVE AS", "skatepark.parks.save_as"}};
    add_line(picture, {{left + width - buttons, top}, {buttons, tall}}, header);
    const float words = width - buttons - gap;
    const float text = top + (tall - 2 * line) / 2;
    picture.words.push_back({.at = {left, text}, .text = "In the builder"});
    picture.words.push_back(
        {.at = {left, text + line}, .text = fitting(theme, name_ + (unsaved_ ? ", not saved" : ""), words)});
    top += tall + gap;

    picture.list = {{left, top}, {width, static_cast<float>(picture.shown) * (height + gap) - gap}};
    for (std::size_t row = picture.first; row < picture.first + picture.shown; ++row) {
        const auto *park = row == 0 ? nullptr : &shelf_.parks()[row - 1];
        const std::string aside = !park           ? "comes with Skatepark"
                                  : !park->read   ? "..."
                                  : park->opens() ? std::to_string(park->parts) + " parts"
                                                  : "cannot be opened";
        const float beside = ui::text_width(theme, ui::TextRole::body, aside) + 3 * padding;
        picture.cells.push_back({.rect = {{left, top}, {width, height}},
                                 .press = {ParksButton::park, row},
                                 .label = fitting(theme, name_of(entry_of(row)), width - beside),
                                 .aside = aside,
                                 .card = "skatepark.parks.list",
                                 .line = picture.cells.back().line + 1});
        top += height + gap;
    }

    const bool own = shelf_.at(selected_) != nullptr, opens = selected_opens();
    std::vector<Choice> chosen{{ParksButton::open, "OPEN", "skatepark.parks.open", opens}};
    if (can_type_)
        chosen.push_back({ParksButton::rename, "RENAME", "skatepark.parks.rename", own && opens});
    chosen.push_back({ParksButton::copy, "COPY", "skatepark.parks.copy", opens});
    chosen.push_back({ParksButton::hand_out, "SHARE", "skatepark.parks.hand_out",
                      own && opens && why_not(ParksButton::hand_out).empty()});
    chosen.push_back({ParksButton::remove, "REMOVE", "skatepark.parks.remove", own});
    add_line(picture, {{left, top}, {width, height}}, chosen);
    top += height + gap;
    picture.told = {{left, top + gap}, {width, told_height}};
    add_text(picture, theme, picture.told, told(), told_lines, note_.refused || !opens);
    top += told_height + gap;

    std::vector<Choice> last{
        {ParksButton::back, "BACK", "skatepark.parks.back"},
        {ParksButton::open_file, "OPEN FILE", "skatepark.parks.open_file", files_.can_ask()}};
    if (picture.shown < rows()) {
        last.push_back({ParksButton::up, "UP", "skatepark.parks.more", picture.first > 0});
        last.push_back(
            {ParksButton::down, "DOWN", "skatepark.parks.more", picture.first + picture.shown < rows()});
    }
    add_line(picture, {{left, top}, {width, height}}, last);
    picture.panel.size.y = top + height + padding - picture.panel.top();
}

void ParksScreen::name_page(ParksPicture &picture, const ui::Theme &theme) const {
    const float height = actions_.device == kinetra::Device::touch ? touch_height : mouse_height;
    const float padding = theme.metrics.padding, line = theme.metrics.row_height;
    const float left = picture.panel.left() + padding, width = picture.panel.size.x - 2 * padding;
    const float told_height = 2 * line;
    float top = picture.panel.top() + padding + line;
    picture.field = ui::Rect{{left, top}, {width, height}};
    top += height + gap;
    picture.told = {{left, top + gap}, {width, told_height}};
    add_text(picture, theme, picture.told, told(), 2, note_.refused);
    top += told_height + gap;
    const std::array last{Choice{ParksButton::cancel, "CANCEL", "skatepark.parks.cancel"},
                          Choice{ParksButton::keep, "KEEP", "skatepark.parks.keep"}};
    add_line(picture, {{left, top}, {width, height}}, last);
    picture.panel.size.y = top + height + padding - picture.panel.top();
}

void ParksScreen::question_page(ParksPicture &picture, const ui::Theme &theme) const {
    const bool for_fingers = question_ == Question::resume || actions_.device == kinetra::Device::touch;
    const float height = for_fingers ? touch_height : mouse_height;
    const float padding = theme.metrics.padding, line = theme.metrics.row_height;
    const float left = picture.panel.left() + padding, width = picture.panel.size.x - 2 * padding;
    const float told_height = static_cast<float>(told_lines) * line;
    float top = picture.panel.top() + padding + line;
    picture.told = {{left, top + gap}, {width, told_height}};
    add_text(picture, theme, picture.told, told(), told_lines, note_.refused);
    top += told_height + gap;
    std::vector<Choice> answers;
    const std::string_view card =
        question_ == Question::resume ? "skatepark.parks.unsaved" : "skatepark.parks.question";
    switch (question_) {
    case Question::replace:
        answers = {{ParksButton::no, "CHOOSE ANOTHER NAME", card}, {ParksButton::yes, "REPLACE", card}};
        break;
    case Question::remove:
        answers = {{ParksButton::no, "KEEP IT", card}, {ParksButton::yes, "REMOVE", card}};
        break;
    case Question::open:
        answers = {{ParksButton::yes, "SAVE FIRST", card},
                   {ParksButton::other, "OPEN WITHOUT SAVING", card},
                   {ParksButton::no, "BACK", card}};
        break;
    case Question::leave:
        answers = {{ParksButton::yes, "SAVE FIRST", card},
                   {ParksButton::other, "LEAVE WITHOUT SAVING", card},
                   {ParksButton::no, "STAY", card}};
        break;
    case Question::resume:
        if (waiting() && copy_.waiting()->file.ridable())
            answers.push_back({ParksButton::yes, "GO ON WITH IT", card});
        if (waiting())
            answers.push_back({ParksButton::other, "THROW IT AWAY", card});
        answers.push_back({ParksButton::no, waiting() ? "NOT NOW" : "CLOSE", card});
        break;
    }
    for (const auto &answer : answers) {
        add_line(picture, {{left, top}, {width, height}}, std::span(&answer, 1));
        top += height + gap;
    }
    picture.panel.size.y = top - gap + padding - picture.panel.top();
}

bool ParksScreen::frame(ui::Frame &frame, Vec2 viewport) {
    if (!frame.runtime())
        first_ = picture_.first;
    auto picture = layout(frame.theme(), viewport);
    if (!frame.runtime() && std::exchange(reveal_, false)) {
        const auto row = row_of(selected_);
        if (row < picture.first || row >= picture.first + picture.shown) {
            first_ = row < picture.first ? row : row + 1 - picture.shown;
            picture = layout(frame.theme(), viewport);
        }
    }
    frame.explain({{}, viewport}, "skatepark.parks.panel");
    if (picture.field)
        frame.explain(*picture.field, name_card);
    if (page_ == ParksPage::list)
        frame.explain(picture.told, "skatepark.parks.told");
    std::vector<ui::Rect> rects;
    for (const auto &cell : picture.cells) {
        rects.push_back(cell.rect);
        frame.explain(cell.rect, cell.card);
    }
    const auto actions = kinetra::ui_actions(frame.input());
    const auto at = ui::touch_hit(rects, actions.point.position,
                                  ui::touch_minimum(actions.device, frame.input().density));
    if (frame.runtime()) {
        draw(frame, picture, viewport, at);
        return false;
    }
    if (picture.field) {
        edited_ = field_;
        ui::Frame typing(frame.input(), frame.theme(), 1, field_frame_);
        ui::text_field(typing, *picture.field, offered_, edited_, name_card);
    }
    pressed_ = actions.point.started && at ? std::optional{picture.cells[*at].press} : std::nullopt;
    picture_ = std::move(picture);
    return pressed_.has_value();
}

void ParksScreen::draw(ui::Frame &frame, const ParksPicture &picture, Vec2 viewport,
                       std::optional<std::size_t> pointed) const {
    kinetra::Runtime &runtime = *frame.runtime();
    const auto &theme = frame.theme();
    const auto &colors = theme.colors;
    ui::draw_frame(runtime, {{}, viewport}, {.fill = {0, 0, 0, 0.45f}}, 1);
    ui::draw_frame(runtime, picture.panel, ui::panel_frame(theme), 1);
    const float text_height = ui::text_height(theme, ui::TextRole::body);
    for (const auto &words : picture.words)
        if (words.heading)
            ui::draw_text(runtime, theme, ui::TextRole::heading, words.text, words.at, 1);
        else
            ui::draw_text(runtime, theme, ui::TextRole::body, words.text, words.at, 1,
                          words.refused ? colors.danger : colors.text);
    if (picture.field) {
        auto shown = field_;
        auto state = field_frame_;
        const kinetra::Input still;
        ui::Frame typing(still, theme, 1, state, &runtime);
        ui::text_field(typing, *picture.field, offered_, shown, name_card);
    }
    const bool by_keys = actions_.device == kinetra::Device::keyboard;
    for (std::size_t each = 0; each < picture.cells.size(); ++each) {
        const auto &cell = picture.cells[each];
        const bool row = cell.press.button == ParksButton::park;
        const bool chosen = row && cell.press.which == row_of(selected_);
        const bool focused = by_keys && focus_ == cell.press;
        const bool under = !by_keys && pointed == each && cell.usable;
        auto style = ui::control_frame(theme, chosen || focused || under);
        if (focused)
            style.border_width *= 2;
        const auto color = !cell.usable ? colors.dim : chosen || under ? colors.bright : colors.text;
        if (!row) {
            ui::draw_text_button(runtime, theme, cell.rect, cell.label, 1, style, color);
            continue;
        }
        ui::draw_frame(runtime, cell.rect, style, 1);
        const float top = cell.rect.center().y - text_height / 2, padding = theme.metrics.padding;
        const float aside = ui::text_width(theme, ui::TextRole::body, cell.aside);
        ui::draw_text(runtime, theme, ui::TextRole::body, cell.label, {cell.rect.left() + padding, top}, 1,
                      color);
        ui::draw_text(runtime, theme, ui::TextRole::body, cell.aside,
                      {cell.rect.right() - padding - aside, top}, 1, colors.dim);
    }
}

ParksStep ParksScreen::advance(const kinetra::Input &input, const ParkNow &now) {
    ParksStep done;
    actions_ = kinetra::read_actions(input, kinetra::Bindings<>{}, actions_);
    shelf_.read_next();
    if (page_ == ParksPage::list)
        scroll();
    notice(input);
    if (page_ == ParksPage::name)
        take_typed();
    if (pressed_) {
        press(*std::exchange(pressed_, std::nullopt), now, done);
        return done;
    }
    if (brought() && page_ == ParksPage::list) {
        if (files_.brought())
            bring(files_.take(), done);
        if (!files_.brought() && visible_ && page_ == ParksPage::list)
            tell_refused_files();
        return done;
    }
    const auto way = [&](UiAction one, UiAction other) {
        return static_cast<int>(actions_[one].started) - static_cast<int>(actions_[other].started);
    };
    const bool typing = page_ == ParksPage::name;
    if (!typing)
        move(way(UiAction::right, UiAction::left), way(UiAction::down, UiAction::up));
    if (actions_[UiAction::back].started || (page_ == ParksPage::list && input.hit(Key::p)))
        go_back();
    else if (focus_ &&
             (typing ? input.hit(Key::enter) || input.hit(Key::pad_a) : actions_[UiAction::confirm].started))
        press(ParksPress{*focus_}, now, done);
    return done;
}

void ParksScreen::scroll() {
    if (actions_.zoom != 0)
        first_ = actions_.zoom > 0 ? first_ - std::min<std::size_t>(first_, 1) : first_ + 1;
    const auto rows_seen = static_cast<float>(picture_.shown);
    if (!actions_.panning || rows_seen <= 0) {
        dragged_ = 0;
    } else {
        const float row = (picture_.list.size.y + gap) / rows_seen;
        dragged_ += actions_.pan.y;
        for (; dragged_ >= row; dragged_ -= row)
            first_ -= std::min<std::size_t>(first_, 1);
        for (; dragged_ <= -row; dragged_ += row)
            ++first_;
    }
    first_ = std::min(first_, rows() - std::min(picture_.shown, rows()));
    picture_.first = first_;
}

void ParksScreen::move(int across, int along) {
    const auto &cells = picture_.cells;
    if ((across == 0 && along == 0) || cells.empty())
        return;
    const auto on = focus_ ? std::ranges::find(cells, *focus_, &ParksCell::press) : cells.end();
    if (on == cells.end()) {
        focus_ = cells.front().press;
        return;
    }
    if (across != 0) {
        if (across < 0 ? on != cells.begin() && std::prev(on)->line == on->line
                       : std::next(on) != cells.end() && std::next(on)->line == on->line)
            focus_ = (on + across)->press;
        return;
    }
    if (on->press.button == ParksButton::park) {
        if (along < 0 && on->press.which == picture_.first && picture_.first > 0) {
            picture_.first = first_ = picture_.first - 1;
            focus_ = ParksPress{ParksButton::park, first_};
            return;
        }
        if (along > 0 && on->press.which + 1 == picture_.first + picture_.shown &&
            on->press.which + 1 < rows()) {
            picture_.first = first_ = picture_.first + 1;
            focus_ = ParksPress{ParksButton::park, on->press.which + 1};
            return;
        }
    }
    if ((along < 0 && on->line == 0) || (along > 0 && on->line == cells.back().line))
        return;
    const std::size_t line = along < 0 ? on->line - 1 : on->line + 1;
    const float from = on->rect.center().x;
    float nearest = std::numeric_limits<float>::max();
    for (const auto &cell : cells) {
        const float away = kinetra::distance(Vec2{cell.rect.center().x, 0}, Vec2{from, 0});
        if (cell.line == line && away < nearest) {
            nearest = away;
            focus_ = cell.press;
        }
    }
}

void ParksScreen::go_to(ParksPage page, ParksPress focus) {
    page_ = page;
    focus_ = focus;
}

void ParksScreen::to_list(ParksPress focus) {
    then_ = Then::nothing;
    reveal_ = true;
    go_to(ParksPage::list, focus);
}

void ParksScreen::press(const ParksPress &on, const ParkNow &now, ParksStep &done) {
    const auto cell = std::ranges::find(picture_.cells, on, &ParksCell::press);
    if (cell == picture_.cells.end())
        return;
    if (!cell->usable) {
        focus_ = on;
        tell(why_not(on.button));
        return;
    }
    focus_ = on;
    if (page_ != ParksPage::name)
        note_ = {};
    switch (on.button) {
    case ParksButton::park:
        selected_ = entry_of(on.which);
        focus_ = ParksPress{selected_opens() ? ParksButton::open : ParksButton::remove};
        break;
    case ParksButton::up:
        picture_.first = first_ = picture_.first - std::min(picture_.first, picture_.shown);
        break;
    case ParksButton::down:
        picture_.first = first_ = std::min(picture_.first + picture_.shown, rows() - picture_.shown);
        break;
    case ParksButton::save:
        save(now, done);
        break;
    case ParksButton::save_as:
        save_new(now, done);
        break;
    case ParksButton::open:
        ask_to_open(selected_, {}, done);
        break;
    case ParksButton::rename:
        ask_name(name_of(selected_), true);
        break;
    case ParksButton::copy:
        copied(selected_.empty() ? shelf_.copy(standard_) : shelf_.copy(selected_));
        break;
    case ParksButton::hand_out:
        hand_out();
        break;
    case ParksButton::open_file:
        files_.ask();
        break;
    case ParksButton::remove:
        ask(Question::remove);
        break;
    case ParksButton::back:
    case ParksButton::cancel:
        go_back();
        break;
    case ParksButton::keep:
        name_given(now, done);
        break;
    case ParksButton::yes:
    case ParksButton::other:
    case ParksButton::no:
        answer(on.button, now, done);
        break;
    }
}

void ParksScreen::go_back() {
    note_ = {};
    const bool offered = page_ == ParksPage::question && question_ == Question::resume;
    if (offered && waiting() && brought()) {
        files_.let_go();
        refused_.clear();
        tell("The file was not opened. Choose what happens to this park first, then open the file again.",
             true);
    } else if (page_ == ParksPage::name && then_ != Then::nothing) {
        ask(then_ == Then::leave ? Question::leave : Question::open);
    } else if (page_ == ParksPage::question && question_ == Question::replace) {
        go_to(ParksPage::name, {ParksButton::keep});
    } else if (page_ == ParksPage::list || then_ == Then::leave || offered) {
        visible_ = false;
    } else {
        to_list({ParksButton::park, row_of(selected_)});
    }
}

void ParksScreen::ask(Question question) {
    question_ = question;
    note_ = {};
    const bool unsaved = question == Question::open || question == Question::leave;
    go_to(ParksPage::question, {unsaved ? ParksButton::yes : ParksButton::no});
}

void ParksScreen::ask_name(std::string name, bool renaming) {
    field_ = {.text = std::move(name),
              .caret = kinetra_lab::scene_name_longest,
              .max_length = kinetra_lab::scene_name_longest,
              .focused = true};
    edited_ = field_;
    renaming_ = renaming;
    note_ = {};
    go_to(ParksPage::name, {ParksButton::keep});
}

void ParksScreen::notice(const kinetra::Input &input) {
    const auto hit = [&](Key key) { return input.hit(key); };
    if (actions_.device == kinetra::Device::touch || std::ranges::any_of(controller, hit))
        can_type_ = false;
    else if (actions_.device == kinetra::Device::mouse || kinetra::typed(input))
        can_type_ = true;
}

void ParksScreen::take_typed() {
    edited_.focused = true;
    if (edited_.text.size() > kinetra_lab::scene_name_longest) {
        edited_ = field_;
        tell("This name is as long as a name can be.", true);
    } else if (edited_.text != field_.text) {
        note_ = {};
    }
    field_ = edited_;
}

void ParksScreen::save(const ParkNow &now, ParksStep &done) {
    if (entry_.empty())
        save_new(now, done);
    else
        kept(shelf_.replace(entry_, {name_, now.park, now.start}), now, done);
}

void ParksScreen::save_new(const ParkNow &now, ParksStep &done) {
    offered_ = name_ == standard_name || shelf_.has(name_) ? shelf_.new_name() : name_;
    if (can_type_)
        ask_name({}, false);
    else
        kept(shelf_.keep({offered_, now.park, now.start}), now, done);
}

void ParksScreen::name_given(const ParkNow &now, ParksStep &done) {
    auto &typed = field_.text;
    typed = trimmed(typed);
    if (typed.empty() && !renaming_)
        typed = offered_;
    if (typed.empty()) {
        tell("A park needs a name.", true);
        return;
    }
    if (typed == standard_name) {
        tell("That is the name of the park that comes with Skatepark: choose another.", true);
        return;
    }
    const auto *same = shelf_.named(typed);
    const bool taken = shelf_.has(typed) && (renaming_ ? typed != name_of(selected_) : !same);
    if (taken) {
        tell("You already have a park named " + in_quotes(typed) + ": choose another name.", true);
    } else if (renaming_) {
        renamed(shelf_.rename(selected_, typed));
    } else if (same && same->entry != entry_) {
        replaced_ = same->entry;
        ask(Question::replace);
    } else {
        const KeptPark mine{typed, now.park, now.start};
        kept(same ? shelf_.replace(entry_, mine) : shelf_.keep(mine), now, done);
    }
}

void ParksScreen::kept(const Shelved &shelved, const ParkNow &now, ParksStep &done) {
    if (!shelved.done()) {
        tell(shelved.message + '.', true);
        if (page_ == ParksPage::question && question_ == Question::replace)
            go_to(ParksPage::name, {ParksButton::keep});
        return;
    }
    entry_ = selected_ = shelved.entry;
    name_ = shelved.name;
    kept_ = now.park;
    unsaved_ = false;
    note_ = {};
    go_on(done);
    if (visible_ && page_ == ParksPage::list && note_.text.empty())
        tell("Saved " + in_quotes(name_) + '.');
}

void ParksScreen::renamed(const Shelved &shelved) {
    if (!shelved.done()) {
        tell(shelved.message + '.', true);
        return;
    }
    if (shelved.entry == entry_)
        name_ = shelved.name;
    to_list({ParksButton::open});
    tell("Renamed to " + in_quotes(shelved.name) + '.');
}

void ParksScreen::copied(const Shelved &shelved) {
    if (!shelved.done()) {
        tell(shelved.message + '.', true);
        return;
    }
    selected_ = shelved.entry;
    to_list({ParksButton::open});
    tell("Copied to " + in_quotes(shelved.name) + '.');
}

void ParksScreen::removed(const Shelved &shelved) {
    to_list({ParksButton::park, row_of(selected_)});
    if (!shelved.done()) {
        tell(shelved.message + '.', true);
        return;
    }
    if (shelved.entry == entry_) {
        entry_.clear();
        kept_.reset();
        unsaved_ = true;
    }
    selected_.clear();
    focus_ = ParksPress{ParksButton::park, 0};
    tell("Removed " + in_quotes(shelved.name) + '.');
}

std::string ParksScreen::why_not(ParksButton button) const {
    if (button == ParksButton::save)
        return "Nothing has changed since this park was saved or opened.";
    if (button == ParksButton::open_file && !files_.can_ask())
        return "A list of files cannot be shown here. Drop a park file on this window instead.";
    if (button != ParksButton::hand_out)
        return {};
    if (selected_.empty())
        return "Everybody has this park already. Save one of your own to share it.";
    if (selected_ == entry_ && unsaved_)
        return "This park has changes that are not saved. SAVE it first, then share it.";
    return {};
}

void ParksScreen::hand_out() {
    const auto file = shelf_.open(selected_);
    if (!file.ridable()) {
        tell(file.message + '.', true);
        return;
    }
    auto handed = files_.hand_out(file.kept);
    tell(std::move(handed.note), handed.refused);
}

void ParksScreen::bring(const kinetra_lab::TakenIn &taken, ParksStep &done) {
    to_list({ParksButton::open_file});
    if (taken.state != kinetra_lab::TakenIn::State::chosen) {
        refuse_file(taken);
        return;
    }
    auto file = read_park_from_outside(taken.bytes);
    if (!file.ridable()) {
        refuse_file(taken.name, file.message + '.');
        return;
    }
    if (!drawable(file.kept.park)) {
        refuse_file(taken.name, std::string(cannot_be_drawn));
        return;
    }
    file.kept.name = trimmed(file.kept.name);
    if (file.kept.name == standard_name)
        file.kept.name = copied_name(standard_name);
    const auto shelved = shelf_.bring(std::move(file.kept));
    if (!shelved.done()) {
        refuse_file(taken.name, shelved.message + '.');
        return;
    }
    selected_ = shelved.entry;
    note_ = {};
    const bool changed = unsaved_ && shelved.entry == entry_;
    ask_to_open(shelved.entry, changed ? shelf_.free_name(shelved.name) : std::string{}, done);
}

void ParksScreen::refuse_file(const kinetra_lab::TakenIn &taken) {
    auto reason = taken.refusal;
    if (taken.state == kinetra_lab::TakenIn::State::too_large)
        reason = kinetra_lab::taken_too_large("This file", park_file_limit).refusal;
    else if (!taken.name.empty())
        reason = kinetra_lab::taken_unread("this file").refusal;
    refused_.push_back({shown_name(taken.name), std::move(reason), true});
}

void ParksScreen::refuse_file(std::string_view name, std::string reason) {
    refused_.push_back({shown_name(name), std::move(reason), files_.brought()});
}

void ParksScreen::refuse_opening(std::string_view name, std::string reason) {
    if (brought())
        refuse_file(name, std::move(reason));
    else
        tell(std::move(reason), true);
}

void ParksScreen::tell_refused_files() {
    const auto refused = std::exchange(refused_, {});
    if (refused.empty())
        return;
    if (refused.size() == 1) {
        const auto &[name, reason, named] = refused.front();
        tell(named ? with_names(reason, name) : reason, true);
        return;
    }
    std::vector<RefusedFile> groups;
    for (const auto &file : refused) {
        const auto same = std::ranges::find_if(groups, [&file](const RefusedFile &turn) {
            const bool both = !file.name.empty() && !turn.name.empty();
            return turn.reason == file.reason &&
                   (!both || turn.name.size() + 2 + file.name.size() <= names_in_a_turn);
        });
        if (same == groups.end())
            groups.push_back(file);
        else if (!file.name.empty())
            same->name += (same->name.empty() ? "" : ", ") + file.name;
    }
    std::vector<std::string> texts;
    for (const auto &[name, reason, named] : groups) {
        const auto turn = std::to_string(texts.size() + 1) + " of " + std::to_string(groups.size()) + ": ";
        texts.push_back((groups.size() > 1 ? turn : "") + with_names(reason, name));
    }
    tell(texts.front(), true);
    note_.others.assign(texts.begin() + 1, texts.end());
}

void ParksScreen::tell_the_next(double elapsed) {
    if (note_.others.empty())
        return;
    note_.shown += elapsed;
    if (note_.shown < reading_time)
        return;
    note_.shown = 0;
    note_.others.push_back(std::exchange(note_.text, note_.others.front()));
    note_.others.erase(note_.others.begin());
}

void ParksScreen::ask_to_open(std::string entry, std::string apart, ParksStep &done) {
    wanted_ = std::move(entry);
    apart_ = std::move(apart);
    then_ = Then::open;
    if (unsaved_)
        ask(Question::open);
    else
        go_on(done);
}

void ParksScreen::go_on(ParksStep &done) {
    const auto then = std::exchange(then_, Then::nothing);
    if (then == Then::leave) {
        done.leave = true;
        visible_ = false;
    } else if (then == Then::open) {
        open(wanted_, done);
    } else {
        to_list({ParksButton::back});
    }
}

void ParksScreen::open(std::string_view entry, ParksStep &done) {
    ParkFile file;
    if (entry.empty())
        file.kept = standard_;
    else
        file = shelf_.open(entry);
    selected_ = entry;
    to_list({ParksButton::open});
    if (!file.ridable()) {
        refuse_opening(name_of(entry), file.message + '.');
        return;
    }
    auto model = drawable(file.kept.park);
    if (!model) {
        refuse_opening(name_of(entry), std::string(cannot_be_drawn));
        return;
    }
    entry_ = entry;
    name_ = file.kept.name;
    kept_ = file.kept.park;
    unsaved_ = false;
    visible_ = false;
    done.opened = OpenedPark{std::move(file.kept.park), file.kept.start, std::move(*model)};
}

void ParksScreen::answer(ParksButton button, const ParkNow &now, ParksStep &done) {
    if (button == ParksButton::no) {
        go_back();
        return;
    }
    if (question_ == Question::resume) {
        answer_offer(button, done);
        return;
    }
    if (question_ == Question::replace) {
        kept(shelf_.replace(replaced_, {field_.text, now.park, now.start}), now, done);
    } else if (question_ == Question::remove) {
        removed(shelf_.remove(selected_));
    } else if (button == ParksButton::other) {
        if (then_ == Then::leave)
            copy_.leave();
        go_on(done);
    } else if (then_ == Then::open && !apart_.empty()) {
        kept(shelf_.keep({apart_, now.park, now.start}), now, done);
    } else {
        save(now, done);
    }
}

bool ParksScreen::offer(const Park &now, const kinetra::Input &input, kinetra::Device device) {
    if (!waiting())
        return false;
    begin(now, input, device);
    if (const auto &found = *copy_.waiting(); found.file.ridable()) {
        const auto saved = saved_before(found);
        if (saved && saved->ridable() && saved->kept.park == found.file.kept.park) {
            copy_.drop();
            visible_ = false;
            return false;
        }
    }
    ask(Question::resume);
    if (copy_.waiting()->file.ridable())
        focus_ = ParksPress{ParksButton::yes};
    return true;
}

UnsavedNow ParksScreen::unsaved_now(const ParkNow &now) const {
    return {now.park, now.start, name_, entry_, unsaved(now.park)};
}

void ParksScreen::follow(const ParkNow &now, double elapsed) {
    copy_.follow(unsaved_now(now), elapsed);
    tell_the_next(elapsed);
}

void ParksScreen::close(const ParkNow &now) {
    copy_.close(unsaved_now(now));
}

std::optional<ParkFile> ParksScreen::saved_before(const UnsavedFile &found) {
    if (!ParkShelf::keeps(found.entry))
        return std::nullopt;
    auto saved = shelf_.open(found.entry);
    if (!saved.unread && (!saved.ridable() || saved.kept.name != found.file.kept.name))
        return std::nullopt;
    return saved;
}

void ParksScreen::answer_offer(ParksButton button, ParksStep &done) {
    if (button == ParksButton::yes) {
        resume(done);
        return;
    }
    copy_.drop();
    if (copy_.message().empty()) {
        visible_ = false;
    } else {
        tell(copy_.message() + '.', true);
        focus_ = ParksPress{ParksButton::no};
    }
}

void ParksScreen::resume(ParksStep &done) {
    auto model = drawable(copy_.waiting()->file.kept.park);
    if (!model) {
        tell(too_many_shapes(copy_.waiting()->file.kept.name), true);
        return;
    }
    const auto saved = saved_before(*copy_.waiting());
    if (saved && saved->unread) {
        tell(about(copy_.waiting()->file.kept.name, " could not be read: try again."), true);
        return;
    }
    auto found = copy_.resume();
    entry_ = saved ? found.entry : std::string();
    name_ = found.file.kept.name;
    kept_.reset();
    if (saved)
        kept_ = saved->kept.park;
    else if (name_ == standard_name)
        kept_ = standard_.park;
    unsaved_ = true;
    visible_ = false;
    done.opened = OpenedPark{std::move(found.file.kept.park), found.file.kept.start, std::move(*model)};
}

}
