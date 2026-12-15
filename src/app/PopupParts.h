#pragma once

#include "ui/Animation.h"
#include "ui/Widget.h"

#include <string>

// What the popup is made of, each drawn in the Strix look (PopupStyle): an
// input's button, the switch, and the small glyphs at the corner -- the
// monitor's power, and the door out.
namespace rog::ui {

// One input of the monitor: a slanted bar with its number and its name --
// lit in the run of pink to cyan while it is the one showing, striped while
// the monitor is being sent to it. A click asks for it.
class InputButton : public Widget
{
public:
    static constexpr int kHeight = 46;

    enum class State {
        Idle,
        Active,      // the input the monitor shows
        Switching,   // asked for, the monitor not there yet
    };

    explicit InputButton(Widget* parent);

    // `number` from 1, as its key on the keyboard; `tag` its kind, short
    // ("HDMI"), shown at its right.
    void setInput(int number, const std::string& label, const std::string& tag);
    void setState(State state);
    State state() const { return m_state; }

    Signal<> clicked;

protected:
    void paintEvent(Painter& painter) override;
    void mousePressEvent(MouseEvent& e) override;
    void mouseReleaseEvent(MouseEvent& e) override;
    void enterEvent(const Point& pos) override;
    void leaveEvent() override;
    void hideEvent() override;

private:
    int m_number = 0;
    std::string m_label;
    std::string m_tag;
    State m_state = State::Idle;
    bool m_hovered = false;
    bool m_pressed = false;
    // The stripes running across while switching, 0..1 and round again.
    Animation m_sweep;
    float m_sweepAt = 0.0f;
};

// A bar in an input's place while the monitor is still being asked what it
// has: its outline, and a light passing over it.
class GhostButton : public Widget
{
public:
    explicit GhostButton(Widget* parent);
    // Whether the light passes: only while something is being waited for.
    void setRunning(bool running);
    // How far behind the first one's its light is, 0..1.
    void setDelay(float delay) { m_delay = delay; }

protected:
    void paintEvent(Painter& painter) override;
    void hideEvent() override;

private:
    Animation m_sheen;
    float m_sheenAt = 0.0f;
    float m_delay = 0.0f;
};

// On or off: a slanted track, its knob to the right and the track lit while
// on.
class SlantSwitch : public Widget
{
public:
    static constexpr int kWidth = 48;
    static constexpr int kHeight = 22;

    explicit SlantSwitch(Widget* parent);

    bool isChecked() const { return m_checked; }
    // Without toggled(), and without the slide: the state as it is found.
    void setCheckedSilently(bool checked);

    Signal<bool> toggled;

protected:
    void paintEvent(Painter& painter) override;
    void mouseReleaseEvent(MouseEvent& e) override;
    void enterEvent(const Point& pos) override;
    void leaveEvent() override;

private:
    bool m_checked = false;
    bool m_hovered = false;
    float m_position = 0.0f;
    Animation m_slide;
};

// A level, 0..maximum: a slanted track lit in the run as far as it is set,
// and a knob on it. Dragged or clicked along, or stepped by the wheel and by
// step(); each change it is moved to, moved() -- not one it is set to.
class SlantSlider : public Widget
{
public:
    static constexpr int kHeight = 22;

    explicit SlantSlider(Widget* parent);

    int value() const { return m_value; }
    int maximum() const { return m_maximum; }
    bool isDragging() const { return m_dragging; }
    void setMaximum(int maximum);
    // Without moved(): the level as it is found.
    void setValueSilently(int value);
    // By `steps` of a twentieth of the way, as a notch of the wheel.
    void step(int steps);

    Signal<int> moved;

protected:
    void paintEvent(Painter& painter) override;
    void mousePressEvent(MouseEvent& e) override;
    void mouseMoveEvent(MouseEvent& e) override;
    void mouseReleaseEvent(MouseEvent& e) override;
    void wheelEvent(WheelEvent& e) override;
    void enterEvent(const Point& pos) override;
    void leaveEvent() override;
    void hideEvent() override;

private:
    // The track, in from the ends by half a knob, so the knob stays inside
    // at either end.
    RectF track() const;
    int valueAt(int x) const;
    void moveTo(int value);

    int m_value = 0;
    int m_maximum = 100;
    bool m_hovered = false;
    bool m_dragging = false;
    // What the wheel turned short of a notch.
    int m_wheelRest = 0;
};

// A glyph at the popup's corner, red under the pointer: the power sign,
// which turns the monitor off, or the door, which ends the application.
class GlyphButton : public Widget
{
public:
    static constexpr int kSize = 26;

    enum class Glyph {
        Power,
        Exit,
    };

    GlyphButton(Glyph glyph, Widget* parent);

    Signal<> clicked;

protected:
    void paintEvent(Painter& painter) override;
    void mouseReleaseEvent(MouseEvent& e) override;
    void enterEvent(const Point& pos) override;
    void leaveEvent() override;

private:
    Glyph m_glyph;
    bool m_hovered = false;
};

} // namespace rog::ui
