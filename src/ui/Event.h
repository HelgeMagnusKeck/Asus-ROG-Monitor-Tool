#pragma once

#include "ui/Geometry.h"

namespace rog::ui {

enum class MouseButton {
    None,
    Left,
    Right,
    Middle,
};

// In the receiving widget's coordinates.
struct MouseEvent {
    Point pos;
    MouseButton button = MouseButton::None;
    bool accepted = true;

    void accept() { accepted = true; }
    void ignore() { accepted = false; }
};

// angleDelta: eighths of a degree, as most mice step 15 degrees a notch
// (120 a notch); y positive away from the user.
struct WheelEvent {
    Point pos;
    Point angleDelta;
    bool accepted = false;

    void accept() { accepted = true; }
    void ignore() { accepted = false; }
};

enum class Key {
    Unknown,
    Escape,
    Left,
    Right,
    Up,
    Down,
    Digit0,
    Digit1,
    Digit2,
    Digit3,
    Digit4,
    Digit5,
    Digit6,
    Digit7,
    Digit8,
    Digit9,
};

struct KeyEvent {
    Key key = Key::Unknown;
    bool accepted = false;

    void accept() { accepted = true; }
};

// The digit a key is, 0..9; -1 for any other key.
constexpr int keyDigit(Key key)
{
    if (key < Key::Digit0 || key > Key::Digit9)
        return -1;
    return static_cast<int>(key) - static_cast<int>(Key::Digit0);
}

} // namespace rog::ui
