#pragma once

#include <kinetra/view/input.h>

/// The key binding shared by the Lab applications. Headless: it uses only Kinetra's input
/// types, so the rule is testable without a window. The input mechanisms are Kinetra's:
/// kinetra::without_keys (view/input.h) and kinetra::ModalPause (view/modal_pause.h).
namespace kinetra_lab {

/// Movement direction from WASD or the arrow keys: x is right minus left, y is up minus
/// down (world axes, Y up). Opposite keys cancel; diagonals are not normalized.
inline kinetra::Vec2 direction(const kinetra::Input &input) {
    using kinetra::Key;
    auto axis = [&](Key positive, Key positive_arrow, Key negative, Key negative_arrow) {
        return static_cast<float>(input.down(positive) || input.down(positive_arrow)) -
               static_cast<float>(input.down(negative) || input.down(negative_arrow));
    };
    return {axis(Key::d, Key::right, Key::a, Key::left), axis(Key::w, Key::up, Key::s, Key::down)};
}

} // namespace kinetra_lab
