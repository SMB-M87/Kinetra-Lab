#include "skatepark/presentation/parks_screen.h"

#include "skatepark/presentation/build_mode.h"

#include <kinetra/runtime/engine.h>
#include <kinetra/runtime/settings_view.h>
#include <kinetra/runtime/ui/draw.h>
#include <kinetra/runtime/ui/widgets.h>
#include <kinetra/simulation/math.h>
#include <kinetra/view/ui/touch_target.h>

#include <algorithm>
#include <array>
#include <limits>
#include <span>
#include <utility>

namespace skatepark {
namespace {

namespace ui = kinetra::ui;
using kinetra::Key;
using kinetra::UiAction;
using kinetra::Vec2;

constexpr float edge = 8, gap = 4, widest_panel = 520, header_button = 74;
constexpr float mouse_height = 24, touch_height = 44;
constexpr std::size_t most_rows = 9, told_lines = 3;
constexpr std::string_view first_name = "My park";
constexpr std::array<std::string_view, 4> letter_lines{"1234567890", "QWERTYUIOP", "ASDFGHJKL", "ZXCVBNM"};

struct Choice {
    ParksButton button;
    std::string label;
    std::string_view card;
    bool usable{true};
};

std::string in_quotes(std::string_view name) {
    return '"' + std::string(name) + '"';
}

std::string fitting(const ui::Theme &theme, const std::string &text, float width) {
    const auto fits = [&](std::string_view part) {
        return ui::text_width(theme, ui::TextRole::body, part) <= width;
    };
    std::string shown = text;
    for (std::size_t bytes = text.size(); bytes > 0 && !fits(shown); --bytes)
        shown = kinetra_lab::shortened(text, bytes - 1);
    return shown;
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

bool continues_a_letter(char byte) {
    return (static_cast<unsigned char>(byte) & 0xc0u) == 0x80u;
}

std::size_t first_letter(std::string_view text) {
    const auto next = std::find_if_not(text.begin() + 1, text.end(), continues_a_letter);
    return static_cast<std::size_t>(next - text.begin());
}

}

ParksScreen::ParksScreen(std::shared_ptr<kinetra_lab::Store> store, Park standard, const Spot &start)
    : shelf_(std::move(store)), standard_{std::string(standard_name), std::move(standard), start},
      kept_(standard_.park) {
}

void ParksScreen::begin(const Park &now, kinetra::Device device) {
    shelf_.look();
    if (!entry_.empty() && !shelf_.at(entry_)) {
        entry_.clear();
        kept_.reset();
    }
    visible_ = true;
    unsaved_ = unsaved(now);
    then_ = Then::nothing;
    selected_ = entry_;
    first_ = 0;
    picture_ = {};
    actions_ = {.device = device};
    tell(shelf_.message(), !shelf_.message().empty());
}

void ParksScreen::show(const Park &now, kinetra::Device device) {
    begin(now, device);
    to_list({ParksButton::park, row_of(selected_)});
}

void ParksScreen::ask_to_leave(const Park &now, kinetra::Device device) {
    begin(now, device);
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
        return suggested_ ? "Type another name, or KEEP this one." : "ENTER or KEEP keeps this name.";
    if (page_ == ParksPage::question) {
        switch (question_) {
        case Question::replace:
            return "You already have a park named " + in_quotes(typed_) + ". Replace it with this one?";
        case Question::remove:
            return "Remove " + in_quotes(name_of(selected_)) + "? It cannot be brought back.";
        case Question::open:
        case Question::leave:
            return "The park in the builder has changes that are not saved. Save them first?";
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
        name_page(picture, theme, room);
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
    const std::array chosen{Choice{ParksButton::open, "OPEN", "skatepark.parks.open", opens},
                            Choice{ParksButton::rename, "RENAME", "skatepark.parks.rename", own && opens},
                            Choice{ParksButton::copy, "COPY", "skatepark.parks.copy", opens},
                            Choice{ParksButton::remove, "REMOVE", "skatepark.parks.remove", own}};
    add_line(picture, {{left, top}, {width, height}}, chosen);
    top += height + gap;
    picture.told = {{left, top + gap}, {width, told_height}};
    add_text(picture, theme, picture.told, told(), told_lines, note_.refused || !opens);
    top += told_height + gap;

    std::vector<Choice> last{{ParksButton::back, "BACK", "skatepark.parks.back"}};
    if (picture.shown < rows()) {
        last.push_back({ParksButton::up, "UP", "skatepark.parks.more", picture.first > 0});
        last.push_back(
            {ParksButton::down, "DOWN", "skatepark.parks.more", picture.first + picture.shown < rows()});
    }
    add_line(picture, {{left, top}, {width, height}}, last);
    picture.panel.size.y = top + height + padding - picture.panel.top();
}

void ParksScreen::name_page(ParksPicture &picture, const ui::Theme &theme, float room) const {
    const float padding = theme.metrics.padding, line = theme.metrics.row_height;
    const float left = picture.panel.left() + padding, width = picture.panel.size.x - 2 * padding;
    const float told_height = 2 * line;
    const auto lines = static_cast<float>(letter_lines.size()) + 2;
    const float wanted = actions_.device == kinetra::Device::touch ? touch_height : mouse_height;
    const float height = std::min(wanted, (room - 2 * padding - line - told_height - gap) / lines - gap);
    float top = picture.panel.top() + padding + line;
    picture.field = ui::Rect{{left, top}, {width, height}};
    top += height + gap;
    picture.told = {{left, top + gap}, {width, told_height}};
    add_text(picture, theme, picture.told, told(), 2, note_.refused);
    top += told_height + gap;
    const auto across = static_cast<float>(letter_lines.front().size());
    const float key = (width - gap * (across - 1)) / across;
    for (std::size_t row = 0; row < letter_lines.size(); ++row) {
        const auto taken = static_cast<float>(letter_lines[row].size()) * (key + gap) - gap;
        float at = left + (width - taken) / 2;
        for (const char letter : letter_lines[row]) {
            picture.cells.push_back(
                {.rect = {{at, top}, {key, height}},
                 .press = {ParksButton::letter, static_cast<std::size_t>(static_cast<unsigned char>(letter))},
                 .label = std::string(1, letter),
                 .card = "skatepark.parks.letters",
                 .line = row});
            at += key + gap;
        }
        top += height + gap;
    }
    const std::array last{Choice{ParksButton::cancel, "CANCEL", "skatepark.parks.cancel"},
                          Choice{ParksButton::space, "SPACE", "skatepark.parks.letters"},
                          Choice{ParksButton::erase, "ERASE", "skatepark.parks.letters", !typed_.empty()},
                          Choice{ParksButton::keep, "KEEP", "skatepark.parks.keep"}};
    add_line(picture, {{left, top}, {width, height}}, last);
    picture.panel.size.y = top + height + padding - picture.panel.top();
}

void ParksScreen::question_page(ParksPicture &picture, const ui::Theme &theme) const {
    const float height = actions_.device == kinetra::Device::touch ? touch_height : mouse_height;
    const float padding = theme.metrics.padding, line = theme.metrics.row_height;
    const float left = picture.panel.left() + padding, width = picture.panel.size.x - 2 * padding;
    const float told_height = static_cast<float>(told_lines) * line;
    float top = picture.panel.top() + padding + line;
    picture.told = {{left, top + gap}, {width, told_height}};
    add_text(picture, theme, picture.told, told(), told_lines, note_.refused);
    top += told_height + gap;
    std::vector<Choice> answers;
    constexpr std::string_view card = "skatepark.parks.question";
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
        frame.explain(*picture.field, "skatepark.parks.name");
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
        const auto &field = *picture.field;
        const float padding = theme.metrics.padding, top = field.center().y - text_height / 2;
        const auto width = [&](std::string_view text) {
            return ui::text_width(theme, ui::TextRole::body, text);
        };
        std::string_view shown = typed_;
        while (width(shown) > field.size.x - 3 * padding)
            shown.remove_prefix(first_letter(shown));
        ui::draw_frame(runtime, field, ui::control_frame(theme, true), 1);
        ui::draw_text(runtime, theme, ui::TextRole::body, shown, {field.left() + padding, top}, 1,
                      suggested_ ? colors.dim : colors.bright);
        ui::draw_frame(runtime, {{field.left() + padding + width(shown) + 1, top - 2}, {1, text_height + 4}},
                       {.fill = colors.bright}, 1);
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
    if (page_ == ParksPage::name) {
        if (kinetra_lab::valid_utf8(input.text))
            type(input.text);
        if (actions_[UiAction::erase].started)
            erase();
        if (!input.text.empty() || actions_[UiAction::erase].started)
            focus_ = ParksPress{ParksButton::keep};
    }
    if (pressed_) {
        press(*std::exchange(pressed_, std::nullopt), now, done);
        return done;
    }
    const auto way = [&](UiAction one, UiAction other) {
        return static_cast<int>(actions_[one].started) - static_cast<int>(actions_[other].started);
    };
    move(way(UiAction::right, UiAction::left), way(UiAction::down, UiAction::up));
    const bool typing = page_ == ParksPage::name;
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
        tell(on.button == ParksButton::save ? "Nothing has changed since this park was saved or opened."
                                            : "");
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
        ask_name(suggestion(), false);
        break;
    case ParksButton::open:
        wanted_ = selected_;
        then_ = Then::open;
        if (unsaved_)
            ask(Question::open);
        else
            go_on(done);
        break;
    case ParksButton::rename:
        ask_name(name_of(selected_), true);
        break;
    case ParksButton::copy:
        copied(selected_.empty() ? shelf_.copy(standard_) : shelf_.copy(selected_));
        break;
    case ParksButton::remove:
        ask(Question::remove);
        break;
    case ParksButton::back:
    case ParksButton::cancel:
        go_back();
        break;
    case ParksButton::letter:
        type_letter(static_cast<char>(on.which));
        break;
    case ParksButton::space:
        type(" ");
        break;
    case ParksButton::erase:
        erase();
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
    if (page_ == ParksPage::list) {
        visible_ = false;
    } else if (page_ == ParksPage::name && then_ != Then::nothing) {
        ask(then_ == Then::leave ? Question::leave : Question::open);
    } else if (page_ == ParksPage::question && question_ == Question::replace) {
        go_to(ParksPage::name, {ParksButton::keep});
    } else if (then_ == Then::leave) {
        visible_ = false;
    } else {
        to_list({ParksButton::park, row_of(selected_)});
    }
}

void ParksScreen::ask(Question question) {
    question_ = question;
    const bool unsaved = question == Question::open || question == Question::leave;
    go_to(ParksPage::question, {unsaved ? ParksButton::yes : ParksButton::no});
}

void ParksScreen::ask_name(std::string name, bool renaming) {
    typed_ = std::move(name);
    renaming_ = renaming;
    suggested_ = !renaming;
    note_ = {};
    go_to(ParksPage::name, {ParksButton::keep});
}

std::string ParksScreen::suggestion() {
    return shelf_.free_name(name_ == standard_name ? first_name : std::string_view(name_));
}

void ParksScreen::type_letter(char letter) {
    const bool starts = suggested_ || typed_.empty() || typed_.back() == ' ';
    const bool capital = letter >= 'A' && letter <= 'Z';
    type(std::string(1, capital && !starts ? static_cast<char>(letter - 'A' + 'a') : letter));
}

void ParksScreen::type(std::string_view text) {
    if (text.empty())
        return;
    note_ = {};
    if (std::exchange(suggested_, false))
        typed_.clear();
    if (typed_.size() + text.size() > kinetra_lab::scene_name_longest)
        tell("This name is as long as a name can be.", true);
    else
        typed_ += text;
}

void ParksScreen::erase() {
    note_ = {};
    if (std::exchange(suggested_, false))
        typed_.clear();
    while (!typed_.empty() && continues_a_letter(typed_.back()))
        typed_.pop_back();
    if (!typed_.empty())
        typed_.pop_back();
}

void ParksScreen::save(const ParkNow &now, ParksStep &done) {
    if (entry_.empty())
        ask_name(suggestion(), false);
    else
        kept(shelf_.replace(entry_, {name_, now.park, now.start}), now, done);
}

void ParksScreen::name_given(const ParkNow &now, ParksStep &done) {
    typed_ = trimmed(typed_);
    suggested_ = false;
    if (typed_.empty()) {
        tell("A park needs a name.", true);
        return;
    }
    if (typed_ == standard_name) {
        tell("That is the name of the park that comes with Skatepark: choose another.", true);
        return;
    }
    const auto *same = shelf_.named(typed_);
    if (renaming_) {
        if (same && same->entry != selected_)
            tell("You already have a park named " + in_quotes(typed_) + ": choose another name.", true);
        else
            renamed(shelf_.rename(selected_, typed_));
    } else if (same && same->entry != entry_) {
        replaced_ = same->entry;
        ask(Question::replace);
    } else {
        const KeptPark mine{typed_, now.park, now.start};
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
    to_list({ParksButton::rename});
    tell("Renamed to " + in_quotes(shelved.name) + '.');
}

void ParksScreen::copied(const Shelved &shelved) {
    if (!shelved.done()) {
        tell(shelved.message + '.', true);
        return;
    }
    selected_ = shelved.entry;
    to_list({ParksButton::rename});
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
        tell(file.message + '.', true);
        return;
    }
    ParkModel model(file.kept.park);
    if (model.triangles() > most_park_triangles) {
        tell(in_quotes(file.kept.name) + " has more shapes than a phone can draw, so it cannot be opened.",
             true);
        return;
    }
    entry_ = entry;
    name_ = file.kept.name;
    kept_ = file.kept.park;
    unsaved_ = false;
    visible_ = false;
    done.opened = OpenedPark{std::move(file.kept.park), file.kept.start, std::move(model)};
}

void ParksScreen::answer(ParksButton button, const ParkNow &now, ParksStep &done) {
    if (button == ParksButton::no) {
        go_back();
        return;
    }
    if (question_ == Question::replace) {
        kept(shelf_.replace(replaced_, {typed_, now.park, now.start}), now, done);
    } else if (question_ == Question::remove) {
        removed(shelf_.remove(selected_));
    } else if (button == ParksButton::other) {
        go_on(done);
    } else {
        save(now, done);
    }
}

}
