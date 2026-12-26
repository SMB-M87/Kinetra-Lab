#pragma once

#include "i4sim/presentation/session.h"
#include "kinetra_lab/guide.h"
#include "kinetra_lab/testing/explain_session.h"

#include <kinetra/view/synthetic_input.h>

#include <doctest/doctest.h>

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace i4sim::testing {
inline constexpr Vec2 desktop{1280, 720}, phone{390, 844};

inline std::shared_ptr<kinetra_lab::GuideMemory>
window_memory(std::shared_ptr<kinetra_lab::Store> store = std::make_shared<kinetra_lab::MemoryStore>(),
              std::shared_ptr<kinetra_lab::PageFiles> page = nullptr) {
    auto memory = std::make_shared<kinetra_lab::GuideMemory>();
    memory->gif = std::make_shared<kinetra_lab::GifPress>();
    memory->store = std::move(store);
    memory->files = std::move(page);
    return memory;
}

struct Screen {
    kinetra::Camera2D camera{};
    std::shared_ptr<kinetra_lab::GuideMemory> memory;
    std::unique_ptr<kinetra_lab::Session> session;
    kinetra::SyntheticInput input{};
    bool touch{};

    explicit Screen(Vec2 viewport,
                    std::shared_ptr<kinetra_lab::Store> store = std::make_shared<kinetra_lab::MemoryStore>(),
                    std::shared_ptr<kinetra_lab::PageFiles> page = nullptr)
        : memory(window_memory(std::move(store), std::move(page))),
          session(create_session(42, KINETRA_I4SIM_BLUEPRINT_SOURCE_DIR, std::nullopt, false, 200, memory)) {
        camera.viewport = viewport;
        frames(2);
    }
    void frames(int count = 3) { kinetra_lab::testing::run(*session, input, camera, count); }
    void press_at(Vec2 point) {
        if (touch)
            input.touch_tap(1, point);
        else
            input.move_to(point).click();
        frames(touch ? 10 : 3);
    }
    void click(std::string_view card, std::size_t nth = 0) {
        CAPTURE(card);
        const auto rect = kinetra_lab::testing::rect_of(*session, card, nth);
        REQUIRE(rect.has_value());
        press_at(rect->center());
    }
    void open(std::string_view card, std::size_t nth = 0) {
        click(card, nth);
        if (kinetra_lab::testing::shows(*session, card))
            click(card, nth);
    }
    void open_editor() {
        open("i4sim.screen.new_floor");
        REQUIRE(editing());
    }
    void leave_editor() {
        input.tap(kinetra::Key::control);
        frames();
        click("i4sim.editor.leave");
    }
    bool editing() const { return session->status() == "Editing | MY FLOOR 1"; }
};
}
