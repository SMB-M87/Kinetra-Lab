#include "i4sim/presentation/detail/blueprint_screen.h"

#include "i4sim/blueprint/blueprint.h"
#include "i4sim/presentation/theme.h"

#include <kinetra/runtime/hud_text.h>
#include <kinetra/runtime/ui/draw.h>
#include <kinetra/runtime/ui/status_strip.h>
#include <kinetra/view/actions.h>

#include <algorithm>
#include <exception>
#include <stdexcept>
#include <string>
#include <utility>

#include <kinetra/runtime/launcher.h>

namespace i4sim {
using namespace kinetra;

namespace {
constexpr std::string_view heading = "I4SIM";
constexpr std::string_view without_scenario = "without its scenario";

bool has_panel(const StartCard &card) {
    return card.kind == StartCardKind::own || card.kind == StartCardKind::scene ||
           card.kind == StartCardKind::blueprint;
}

std::string_view card_of(StartCardKind kind) {
    switch (kind) {
    case StartCardKind::new_floor:
        return "i4sim.screen.new_floor";
    case StartCardKind::open_file:
        return "i4sim.screen.open_file";
    case StartCardKind::own:
        return "i4sim.screen.own";
    case StartCardKind::broken:
        return "i4sim.screen.broken";
    case StartCardKind::scene:
        return "i4sim.screen.scene";
    case StartCardKind::blueprint:
        break;
    }
    return "i4sim.screen.blueprint";
}

bool same_card(const StartCard &a, const StartCard &b) {
    if (a.kind != b.kind)
        return false;
    if (a.floor && b.floor)
        return same_floor(*a.floor, *b.floor);
    return a.path == b.path;
}

LaunchChoice choice_of(const std::vector<StartCard> &cards) {
    LaunchChoice choice{.name = std::string(heading), .description = {}, .configurations = {}};
    for (std::size_t card = 0; card < cards.size(); ++card) {
        LaunchEntry entry{.name = cards[card].name, .text = cards[card].text, .preview = cards[card].picture};
        if (cards[card].kind != StartCardKind::broken)
            entry.configuration = card;
        choice.configurations.push_back(cards[card].name);
        choice.entries.push_back(std::move(entry));
    }
    return choice;
}
}

BlueprintScreen::BlueprintScreen(std::filesystem::path directory) : directory_(std::move(directory)) {
}

void BlueprintScreen::refresh(std::vector<StartCard> own) {
    shipped_.clear();
    cards_.clear();
    panel_.reset();
    menu_.reset();
    for (const auto &card : catalog_cards(directory_))
        shipped_.push_back(shipped_card(card));
    if (shipped_.empty())
        throw std::runtime_error("No JSON blueprints found in " + directory_.string());
    show(std::move(own), 0);
    unpainted_ = true;
}

void BlueprintScreen::paint_shipped() {
    if (!std::exchange(unpainted_, false))
        return;
    for (auto &card : shipped_)
        card.picture = shipped_picture(card);
    std::ranges::copy(shipped_, cards_.end() - std::ssize(shipped_));
    menu_->replace_choice(0, choice_of(cards_));
}

void BlueprintScreen::show(std::vector<StartCard> own, std::size_t selected) {
    cards_ = std::move(own);
    cards_.insert(cards_.end(), shipped_.begin(), shipped_.end());
    menu_ = std::make_unique<LaunchMenu>(std::vector{choice_of(cards_)}, std::string(heading),
                                         LauncherButton::every_page);
    menu_->show_configurations({0, selected});
}

void BlueprintScreen::renew(std::vector<StartCard> own, const std::optional<FloorFile> &left) {
    if (!menu_)
        return;
    panel_.reset();
    StartCard at = cards_.at(menu_->selected());
    if (at.kind == StartCardKind::own && left)
        at.floor = left;
    show(std::move(own), 0);
    for (std::size_t card = 0; card < cards_.size(); ++card)
        if (cards_[card].kind != StartCardKind::broken && same_card(cards_[card], at))
            menu_->show_configurations({0, card});
}

void BlueprintScreen::relist(std::vector<StartCard> own, const FloorFile &floor) {
    auto panel = std::move(panel_);
    renew(std::move(own));
    const auto listed = std::ranges::find_if(cards_, [&floor](const StartCard &card) {
        return card.kind == StartCardKind::own && same_floor(*card.floor, floor);
    });
    if (listed == cards_.end())
        return;
    opened_ = std::size_t(listed - cards_.begin());
    panel_ = std::move(panel);
}

void BlueprintScreen::removed(std::vector<StartCard> own) {
    panel_.reset();
    show(std::move(own), 0);
    std::size_t next = std::min(opened_, cards_.size() - 1);
    while (next > 0 && cards_[next].kind == StartCardKind::broken)
        --next;
    menu_->show_configurations({0, next});
}

void BlueprintScreen::still_there(std::vector<StartCard> own, const FloorFile &floor, std::string reason) {
    relist(std::move(own), floor);
    if (panel_)
        panel_->still_there(cards_[opened_].name, *cards_[opened_].floor->floor, std::move(reason));
}

void BlueprintScreen::renamed(std::vector<StartCard> own, const FloorFile &floor) {
    relist(std::move(own), floor);
    if (panel_)
        panel_->renamed(floor.name);
}

void BlueprintScreen::changed_elsewhere(std::vector<StartCard> own, const FloorFile &floor,
                                        std::string reason) {
    relist(std::move(own), floor);
    if (panel_)
        panel_->changed_elsewhere(cards_[opened_].name, *cards_[opened_].floor->floor, std::move(reason));
}

void BlueprintScreen::refuse(const FloorFile &floor, std::string reason) {
    if (!panel_)
        return;
    cards_[opened_].floor = floor;
    panel_->say(PanelRow::rename, std::move(reason), true);
}

void BlueprintScreen::saved_file(const kinetra_lab::HandedOut &handed) {
    if (panel_)
        panel_->say(PanelRow::save_file, handed.note, handed.refused);
}

void BlueprintScreen::opened(std::vector<StartCard> own, const OpenedFloor &opened, Vec2 mouse) {
    renew(std::move(own));
    if (!open_floor(*opened.file, mouse))
        return;
    if (opened.left_scenario_out)
        panel_->say(PanelRow::run, std::string(without_scenario), false);
}

void BlueprintScreen::light_open_file() {
    const auto card = std::ranges::find(cards_, StartCardKind::open_file, &StartCard::kind);
    if (menu_ && card != cards_.end())
        menu_->show_configurations({0, std::size_t(card - cards_.begin())});
}

bool BlueprintScreen::open_floor(const FloorFile &floor, Vec2 mouse) {
    if (!menu_)
        return false;
    for (std::size_t card = 0; card < cards_.size(); ++card)
        if (cards_[card].kind == StartCardKind::own && same_floor(*cards_[card].floor, floor)) {
            menu_->show_configurations({0, card});
            open_panel(card, mouse);
            return true;
        }
    return false;
}

void BlueprintScreen::open_panel(std::size_t card, Vec2 mouse) {
    const auto &chosen = cards_.at(card);
    opened_ = card;
    if (chosen.kind == StartCardKind::own)
        panel_.emplace(
            chosen.name, *chosen.floor->floor,
            chosen.floor->state == FloorState::saved
                ? std::vector{PanelRow::run, PanelRow::edit, PanelRow::rename, PanelRow::save_file,
                              PanelRow::remove}
                : std::vector{PanelRow::run, PanelRow::edit, PanelRow::save_file, PanelRow::remove},
            std::string{}, mouse, touched_);
    else
        panel_.emplace(chosen.name, load_blueprint(chosen.path), std::vector{PanelRow::run, PanelRow::copy},
                       chosen.kind == StartCardKind::scene ? std::string(without_scenario) : std::string{},
                       mouse, touched_);
}

ScreenEvent BlueprintScreen::choose(std::size_t card, const Input &input, std::string_view message) {
    menu_->show_configurations({0, card});
    if (cards_.at(card).kind == StartCardKind::new_floor)
        return {.action = ScreenAction::new_floor, .clicked = true};
    if (cards_.at(card).kind == StartCardKind::open_file)
        return {.action = ScreenAction::open_file, .clicked = true};
    try {
        open_panel(card, input.mouse);
    } catch (const std::exception &) {
        return {.action = ScreenAction::load, .blueprint = cards_.at(card).path, .clicked = true};
    }
    return {.action = message.empty() ? ScreenAction::none : ScreenAction::dismiss, .clicked = true};
}

ScreenEvent BlueprintScreen::read_panel(const Input &input, Vec2 viewport) {
    const auto event = panel_->update(input, viewport);
    const auto &card = cards_.at(opened_);
    if (event.closed)
        panel_.reset();
    if (event.name)
        return {.action = ScreenAction::rename,
                .floor = card.floor,
                .name = *event.name,
                .clicked = event.clicked};
    if (!event.pressed)
        return {.clicked = event.clicked};
    if (event.pressed == PanelRow::confirm_remove)
        return {.action = ScreenAction::remove, .floor = card.floor, .clicked = event.clicked};
    if (event.pressed == PanelRow::save_file)
        return {.action = ScreenAction::save_file, .floor = card.floor, .clicked = event.clicked};
    panel_.reset();
    ScreenEvent result{.blueprint = card.path, .floor = card.floor, .clicked = event.clicked};
    switch (*event.pressed) {
    case PanelRow::run:
        result.action = card.floor ? ScreenAction::run_own : ScreenAction::load;
        break;
    case PanelRow::edit:
        result.action = ScreenAction::edit_own;
        break;
    case PanelRow::copy:
        result.action = ScreenAction::edit_copy;
        break;
    case PanelRow::rename:
    case PanelRow::save_file:
    case PanelRow::remove:
    case PanelRow::confirm_remove:
    case PanelRow::keep:
        break;
    }
    return result;
}

ScreenEvent BlueprintScreen::update(const Input &input, Vec2 viewport, std::string_view message) {
    if (!input.fingers.empty())
        touched_ = true;
    else if (input.clicked || typed(input))
        touched_ = false;
    if (panel_)
        return read_panel(input, viewport);
    const auto actions = kinetra::ui_actions(input);
    if (actions[UiAction::back].started || actions[UiAction::menu].started)
        return {.action = menu_ && !message.empty() ? ScreenAction::dismiss : ScreenAction::leave};
    if (!menu_)
        return {.action = actions[UiAction::confirm].started ? ScreenAction::rediscover : ScreenAction::none};
    const auto choice = menu_->update(input, viewport, message);
    if (menu_->error_closed())
        return {.action = ScreenAction::dismiss};
    if (choice)
        return choose(choice->configuration, input, message);
    if (menu_->exit_requested())
        return {.action = ScreenAction::exit};
    if (menu_->launcher_requested())
        return {.action = ScreenAction::leave};
    const auto overlay = menu_->overlay_card();
    if (overlay && message.empty() && actions.point.started && !input.fingers.empty() &&
        has_panel(cards_.at(*overlay)))
        return choose(*overlay, input, message);
    return {};
}

void BlueprintScreen::explain(kinetra::ui::Frame &frame, Vec2 viewport) const {
    if (!menu_)
        return;
    if (panel_) {
        panel_->explain(frame, viewport);
        return;
    }
    const auto layout = menu_->layout(viewport);
    const std::size_t first = menu_->page() * MenuLayout::page_size;
    for (std::size_t slot = 0; slot < MenuLayout::page_size && first + slot < cards_.size(); ++slot)
        frame.explain(layout.card(slot), card_of(cards_[first + slot].kind));
    if (menu_->shows(FooterButton::launcher))
        frame.explain(layout.launcher_button, "i4sim.screen.launcher");
    if (menu_->shows(FooterButton::exit))
        frame.explain(layout.exit_button, "i4sim.screen.exit");
}

float load_error_scale(Vec2 viewport) {
    return std::min(hud::text_scale, viewport.x / 270);
}

kinetra::ui::MessageCardLayout load_error_card(const kinetra::ui::Theme &theme, Vec2 viewport,
                                               std::string_view message) {
    const float top = hud::margin + hud::line_height;
    return kinetra::ui::message_card_layout(theme, {"The blueprints did not load", std::string(message)},
                                            {{0, top}, {viewport.x, std::max(0.f, viewport.y - top)}},
                                            load_error_scale(viewport));
}

void BlueprintScreen::draw(Runtime &runtime, std::string_view message) {
    if (menu_) {
        paint_shipped();
        menu_->draw(runtime, message, {}, [this](Runtime &frame) {
            if (panel_)
                panel_->draw(frame);
        });
        return;
    }
    const auto &theme = runtime.theme();
    runtime.begin();
    kinetra::ui::draw_text(runtime, theme, kinetra::ui::TextRole::body,
                           "Enter tries again, Esc goes to the launcher", {hud::margin, hud::margin},
                           load_error_scale(runtime.camera.viewport), theme.colors.text);
    kinetra::ui::draw_message_card(runtime, theme, load_error_card(theme, runtime.camera.viewport, message),
                                   load_error_scale(runtime.camera.viewport), 1);
    runtime.end();
}
}
