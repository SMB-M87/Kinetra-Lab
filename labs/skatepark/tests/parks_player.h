#pragma once

#include "kinetra_lab/gif_button.h"
#include "kinetra_lab/testing/touch_session.h"
#include "parks_helpers.h"

#include "skatepark/presentation/build_mode.h"
#include "skatepark/presentation/parks_screen.h"
#include "skatepark/presentation/session.h"

#include <doctest/doctest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace skatepark::testing {

using kinetra::Key;
using kinetra::Vec2;

struct GivenPage final : kinetra_lab::PageFiles {
    struct Download {
        std::string name, bytes, media_type;
    };
    std::vector<Download> downloads;
    std::vector<kinetra_lab::FileWanted> asked;
    kinetra_lab::TakenIn pick;
    bool refuses{};

    bool download(std::string_view name, std::string_view bytes, std::string_view media_type) override {
        if (!refuses)
            downloads.push_back({std::string(name), std::string(bytes), std::string(media_type)});
        return !refuses;
    }
    void choose(const kinetra_lab::FileWanted &wanted) override {
        asked.push_back(wanted);
        pick = {};
    }
    kinetra_lab::TakenIn chosen() override { return pick; }
    void restart() override {}
    void picks(std::string_view name, std::string_view bytes) {
        pick = {kinetra_lab::TakenIn::State::chosen, std::string(name), std::string(bytes)};
    }
};

inline constexpr Vec2 desktop{1280, 800}, phone{390, 844}, phone_on_its_side{844, 390}, small_phone{320, 568};
inline constexpr std::array screens{desktop, phone, phone_on_its_side, small_phone};

enum class Way { keys, pad, mouse, finger };
inline constexpr std::array ways{Way::keys, Way::pad, Way::mouse, Way::finger};

struct ParksPlayer {
    explicit ParksPlayer(Way by = Way::keys, Vec2 viewport = desktop,
                         std::shared_ptr<MoodyStore> kept = std::make_shared<MoodyStore>(),
                         std::shared_ptr<GivenPage> files = nullptr, std::size_t others = 0)
        : way(by), store(std::move(kept)), browser(std::move(files)), guide(memory(store, browser)),
          session(skatepark::create_session(field(), field_start, guide, others)), touch{*session, {}} {
        touch.camera.viewport = viewport;
        touch.frames();
        tap(Key::b);
    }

    static std::shared_ptr<kinetra_lab::GuideMemory>
    memory(const std::shared_ptr<MoodyStore> &store, const std::shared_ptr<GivenPage> &files = nullptr) {
        auto guide = std::make_shared<kinetra_lab::GuideMemory>();
        guide->store = store;
        guide->files = files;
        guide->gif = std::make_shared<kinetra_lab::GifPress>();
        return guide;
    }

    const skatepark::ParksScreen &parks() const { return session->parks(); }
    const skatepark::ParksPicture &picture() const { return parks().picture(); }

    void tap(Key key) {
        touch.input.press(key);
        touch.frames(1);
        touch.input.release(key);
        touch.frames(1);
    }
    void point_and_press(Vec2 at) {
        if (way == Way::finger) {
            touch.input.touch_tap(7, at);
            touch.frames(2);
            return;
        }
        touch.input.move_to(at);
        touch.frames(2);
        touch.input.click();
        touch.frames(2);
    }
    const skatepark::ParksCell &cell(ParksPress press) const {
        const auto found = std::ranges::find(picture().cells, press, &skatepark::ParksCell::press);
        REQUIRE_MESSAGE(found != picture().cells.end(), "no such cell");
        return *found;
    }
    bool offers(ParksButton button) const {
        return std::ranges::find(picture().cells, ParksPress{button}, &skatepark::ParksCell::press) !=
               picture().cells.end();
    }
    void press(ParksPress wanted) {
        REQUIRE(parks().visible());
        if (way == Way::mouse || way == Way::finger) {
            point_and_press(cell(wanted).rect.center());
            return;
        }
        const bool pad = way == Way::pad;
        for (int taps = 0; taps < 60 && parks().focus() != wanted; ++taps) {
            const auto &to = cell(wanted);
            const auto &on = cell(parks().focus().value());
            if (on.line != to.line)
                tap(on.line < to.line ? (pad ? Key::pad_down : Key::down) : (pad ? Key::pad_up : Key::up));
            else
                tap(on.rect.left() < to.rect.left() ? (pad ? Key::pad_right : Key::right)
                                                    : (pad ? Key::pad_left : Key::left));
        }
        REQUIRE(parks().focus() == wanted);
        tap(pad ? Key::pad_a : Key::enter);
    }
    void press(ParksButton button) { press(ParksPress{button}); }
    bool types() const { return way == Way::keys || way == Way::mouse; }
    void name(std::string_view name) {
        if (!types())
            return;
        REQUIRE(parks().page() == ParksPage::name);
        while (!parks().typed().empty())
            tap(Key::backspace);
        touch.input.type(name);
        touch.frames(1);
        if (way == Way::keys)
            tap(Key::enter);
        else
            press(ParksButton::keep);
    }
    void open_parks() {
        if (way == Way::keys) {
            tap(Key::p);
        } else {
            const auto at = static_cast<std::size_t>(
                std::ranges::find(skatepark::bar_actions, skatepark::BuildAction::parks) -
                skatepark::bar_actions.begin());
            if (way == Way::pad) {
                if (!session->build().focus()) {
                    tap(Key::pad_b);
                    tap(Key::pad_down);
                }
                while (session->build().focus()->index != at)
                    tap(Key::pad_right);
                tap(Key::pad_a);
            } else {
                point_and_press(session->build().layout().actions.at(at).center());
            }
        }
        REQUIRE(parks().visible());
        touch.frames(static_cast<int>(parks().shelf().parks().size()) + 2);
    }
    void choose(std::string_view entry) {
        const auto &all = parks().shelf().parks();
        const auto found = std::ranges::find(all, entry, &skatepark::ShelfPark::entry);
        const auto row = found == all.end() ? 0 : static_cast<std::size_t>(found - all.begin()) + 1;
        for (int page = 0; page < 40 && row < picture().first; ++page)
            press(ParksButton::up);
        for (int page = 0; page < 40 && row >= picture().first + picture().shown; ++page)
            press(ParksButton::down);
        press({ParksButton::park, row});
        CHECK(parks().selected() == (row == 0 ? "" : entry));
    }
    void build_something(int tool = 4) {
        if (parks().visible())
            press(ParksButton::back);
        const auto before = session->park();
        while (static_cast<int>(session->build().tool()) != tool)
            tap(Key::e);
        for (int tries = 0; tries < 60 && session->park() == before; ++tries) {
            tap(Key::space);
            tap(tries % 7 < 4 ? Key::up : Key::left);
        }
        REQUIRE(session->park() != before);
    }
    void leave() {
        touch.input.tap(Key::control);
        touch.frames(2);
        const auto &entries = session->explained().entries();
        const auto launcher =
            std::ranges::find(entries, "skatepark.settings.launcher", &kinetra::ui::ExplainEntry::card);
        REQUIRE(launcher != entries.end());
        const Vec2 at = launcher->rect.center();
        const auto used = std::exchange(way, way == Way::finger ? Way::finger : Way::mouse);
        point_and_press(at);
        way = used;
    }

    Way way;
    std::shared_ptr<MoodyStore> store;
    std::shared_ptr<GivenPage> browser;
    std::shared_ptr<kinetra_lab::GuideMemory> guide;
    std::unique_ptr<skatepark::RideSession> session;
    kinetra_lab::testing::TouchSession touch;
};

}
