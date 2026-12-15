#include "app/PopupParts.h"

#include "app/PopupStyle.h"
#include "ui/Event.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>

namespace rog::ui {



namespace {

// A shape's room inside its widget: the glow round a lit one needs some.
constexpr float kInset = 3.0f;

RectF barRect(const Widget& widget)
{
    return RectF(kInset, kInset, static_cast<float>(widget.width()) - 2.0f * kInset,
                 static_cast<float>(widget.height()) - 2.0f * kInset);
}

std::string upper(const std::string& text)
{
    std::string out = text;
    std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return out;
}

// One upright stretch of a band fading from `from` at `left` to `to` at
// `right`, cut to [`minX`, `maxX`] with its colours where the cuts fall.
void fillBandPart(Painter& painter, float left, float right, float top, float height, const Color& from,
                  const Color& to, float minX, float maxX)
{
    const float l = std::max(left, minX);
    const float r = std::min(right, maxX);
    if (r <= l || right <= left)
        return;
    const auto at = [&](float x) {
        const float t = (x - left) / (right - left);
        const auto mix = [t](int a, int b) { return static_cast<int>(std::lround(a + (b - a) * t)); };
        return Color(mix(from.r, to.r), mix(from.g, to.g), mix(from.b, to.b), mix(from.a, to.a));
    };
    const Color cl = at(l);
    const Color cr = at(r);
    painter.fillRectGradient(RectF(l, top, r - l, height), cl, cr, cr, cl);
}

// A light band, as slanted as the bar, passing over `bar` from left to
// right as `at` goes from 0 to 1 -- cut to the bar's own shape.
void paintSheen(Painter& painter, const RectF& bar, float slant, float at, const Color& color)
{
    const float width = bar.width * 0.34f;
    const float x = bar.x - width - slant + (bar.width + width + slant) * at;
    const Color clear(color.r, color.g, color.b, 0);
    // Upright and in two halves, each fading out from the middle they
    // share, cut to the bar as it stands before it leans -- an upright
    // rectangle, bar.width - slant wide -- and then leant over with it.
    const float minX = bar.x;
    const float maxX = bar.right() - slant;
    const Painter::DrawMark mark = painter.drawMark();
    fillBandPart(painter, x, x + width / 2.0f, bar.y, bar.height, clear, color, minX, maxX);
    fillBandPart(painter, x + width / 2.0f, x + width, bar.y, bar.height, color, clear, minX, maxX);
    strix::lean(painter, mark, bar.bottom(), slant / bar.height);
}

} // namespace

// ---------------------------------------------------------------------
// An input
// ---------------------------------------------------------------------

InputButton::InputButton(Widget* parent)
    : Widget(parent)
{
    setHoverEnabled(true);
    setCursor(CursorShape::PointingHand);
    setFixedHeight(kHeight);
    m_sweep.setDuration(900);
    m_sweep.setLoopCount(-1);
    m_sweep.valueChanged.connect(this, [this](double value) {
        m_sweepAt = static_cast<float>(value);
        update();
    });
}

void InputButton::setInput(int number, const std::string& label, const std::string& tag)
{
    m_number = number;
    m_label = upper(label);
    m_tag = tag;
    update();
}

void InputButton::setState(State state)
{
    if (m_state == state)
        return;
    m_state = state;
    if (state == State::Switching && isVisible())
        m_sweep.start();
    else
        m_sweep.stop();
    update();
}

void InputButton::hideEvent()
{
    Widget::hideEvent();
    // Nothing runs unseen: an animation has the loop draw every frame.
    m_sweep.stop();
    m_hovered = m_pressed = false;
}

void InputButton::enterEvent(const Point& pos)
{
    Widget::enterEvent(pos);
    m_hovered = true;
    update();
}

void InputButton::leaveEvent()
{
    Widget::leaveEvent();
    m_hovered = m_pressed = false;
    update();
}

void InputButton::mousePressEvent(MouseEvent& e)
{
    if (e.button != MouseButton::Left) {
        Widget::mousePressEvent(e);
        return;
    }
    m_pressed = true;
    update();
}

void InputButton::mouseReleaseEvent(MouseEvent& e)
{
    if (e.button != MouseButton::Left) {
        Widget::mouseReleaseEvent(e);
        return;
    }
    const bool wasPressed = m_pressed;
    m_pressed = false;
    update();
    if (wasPressed && rect().contains(e.pos))
        clicked.emit();
}

void InputButton::paintEvent(Painter& painter)
{
    painter.save();
    if (!isEnabled())
        painter.setOpacity(0.38f);

    const RectF bar = barRect(*this);
    const float slant = strix::slantFor(bar.height);
    const bool active = m_state == State::Active;
    const bool switching = m_state == State::Switching;
    const bool lit = isEnabled() && (m_hovered || m_pressed);

    // The bar itself.
    if (active) {
        strix::glowRun(painter, bar, slant);
        strix::fillRun(painter, bar, slant);
    } else if (switching) {
        strix::fillRun(painter, bar, slant, 0.30f);
        paintSheen(painter, bar, slant, m_sweepAt, Color(255, 255, 255, 120));
        strix::strokeRun(painter, bar.adjusted(0.5f, 0.5f, -0.5f, -0.5f), slant, 1.5f);
    } else {
        painter.fillConvexPolygon(strix::slanted(bar, slant), Color(255, 255, 255, m_pressed ? 34 : lit ? 22 : 11));
        if (m_pressed)
            strix::fillRun(painter, bar, slant, 0.22f);
        if (lit) {
            strix::strokeRun(painter, bar.adjusted(0.5f, 0.5f, -0.5f, -0.5f), slant, 1.5f);
        } else {
            painter.setPen(Pen(Color(255, 255, 255, 40), 1.0f));
            painter.setNoBrush();
            painter.drawPolygon(strix::slanted(bar.adjusted(0.5f, 0.5f, -0.5f, -0.5f), slant));
        }
    }

    const float middle = bar.y + bar.height / 2.0f;
    // Its number, as the key that asks for it; none for a bar that is no
    // input's.
    const float numberLeft = bar.x + slant + 8.0f;
    if (m_number > 0) {
        char number[16];
        std::snprintf(number, sizeof number, "%02d", m_number);
        painter.setFont(strix::indexFont());
        painter.setPen(active ? Color(255, 255, 255, 210) : lit ? strix::ink() : strix::inkDim());
        painter.drawText(RectF(numberLeft, bar.y, 24.0f, bar.height), AlignLeft | AlignVCenter, number);
    }

    // What stands at its right: that it is the one showing, that the
    // monitor is on its way to it, or its kind.
    painter.setFont(strix::captionFont());
    const std::string note = active ? "LIVE" : switching ? "SWITCHING" : m_tag;
    const float noteWidth = strix::trackedWidth(strix::captionFont(), note, 1.4f);
    const float noteRight = bar.right() - slant - 10.0f;
    if (active) {
        // On a dark chip: white on the run's cyan end does not read.
        const RectF chip(noteRight - noteWidth - 26.0f, middle - 9.0f, noteWidth + 30.0f, 18.0f);
        const float chipSlant = strix::slantFor(chip.height);
        painter.fillConvexPolygon(strix::slanted(chip, chipSlant), Color(6, 5, 12, 190));
        painter.setPen(Pen::noPen());
        painter.setBrush(strix::ink());
        painter.drawEllipse(RectF(chip.x + chipSlant + 5.0f, middle - 2.5f, 5.0f, 5.0f));
        painter.setPen(strix::ink());
        strix::drawTracked(painter, chip.x + chipSlant + 15.0f, middle, note, 1.4f);
    } else {
        painter.setPen(switching || lit ? strix::ink() : strix::inkDim());
        strix::drawTracked(painter, noteRight - noteWidth, middle, note, 1.4f);
    }

    // Its name, leaning as ROG sets its headlines.
    painter.setFont(strix::labelFont());
    painter.setPen(active || switching || lit ? strix::ink() : Color(255, 255, 255, 215));
    const float labelLeft = numberLeft + (m_number > 0 ? 30.0f : 4.0f);
    strix::drawLeaning(painter, labelLeft, middle, m_label, noteRight - noteWidth - 36.0f - labelLeft);

    painter.restore();
}

// ---------------------------------------------------------------------
// A place kept for one
// ---------------------------------------------------------------------

GhostButton::GhostButton(Widget* parent)
    : Widget(parent)
{
    setFixedHeight(InputButton::kHeight);
    m_sheen.setDuration(1300);
    m_sheen.setLoopCount(-1);
    m_sheen.valueChanged.connect(this, [this](double value) {
        m_sheenAt = static_cast<float>(value);
        update();
    });
}

void GhostButton::setRunning(bool running)
{
    if (running && isVisible()) {
        if (!m_sheen.isRunning())
            m_sheen.start();
    } else {
        m_sheen.stop();
    }
    update();
}

void GhostButton::hideEvent()
{
    Widget::hideEvent();
    m_sheen.stop();
}

void GhostButton::paintEvent(Painter& painter)
{
    const RectF bar = barRect(*this);
    const float slant = strix::slantFor(bar.height);
    painter.fillConvexPolygon(strix::slanted(bar, slant), Color(255, 255, 255, 8));
    painter.setPen(Pen(Color(255, 255, 255, 26), 1.0f));
    painter.setNoBrush();
    painter.drawPolygon(strix::slanted(bar.adjusted(0.5f, 0.5f, -0.5f, -0.5f), slant));
    if (m_sheen.isRunning()) {
        float at = m_sheenAt - m_delay;
        if (at < 0.0f)
            at += 1.0f;
        paintSheen(painter, bar, slant, at, Color(255, 255, 255, 34));
    }
}

// ---------------------------------------------------------------------
// The switch
// ---------------------------------------------------------------------

SlantSwitch::SlantSwitch(Widget* parent)
    : Widget(parent)
{
    setHoverEnabled(true);
    setCursor(CursorShape::PointingHand);
    setFixedSize(kWidth, kHeight);
    m_slide.setDuration(140);
    m_slide.setEasing(Animation::Easing::InOutQuad);
    m_slide.valueChanged.connect(this, [this](double value) {
        m_position = static_cast<float>(value);
        update();
    });
}

void SlantSwitch::setCheckedSilently(bool checked)
{
    m_checked = checked;
    m_slide.stop();
    m_position = checked ? 1.0f : 0.0f;
    update();
}

void SlantSwitch::enterEvent(const Point& pos)
{
    Widget::enterEvent(pos);
    m_hovered = true;
    update();
}

void SlantSwitch::leaveEvent()
{
    Widget::leaveEvent();
    m_hovered = false;
    update();
}

void SlantSwitch::mouseReleaseEvent(MouseEvent& e)
{
    if (e.button != MouseButton::Left || !rect().contains(e.pos)) {
        Widget::mouseReleaseEvent(e);
        return;
    }
    m_checked = !m_checked;
    m_slide.stop();
    m_slide.setStartValue(m_position);
    m_slide.setEndValue(m_checked ? 1.0 : 0.0);
    m_slide.start();
    toggled.emit(m_checked);
}

void SlantSwitch::paintEvent(Painter& painter)
{
    const RectF track(1.0f, 1.0f, static_cast<float>(width()) - 2.0f, static_cast<float>(height()) - 2.0f);
    const float slant = strix::slantFor(track.height);

    // The track: dark while off, the run coming up as the knob crosses.
    painter.fillConvexPolygon(strix::slanted(track, slant), Color(255, 255, 255, m_hovered ? 26 : 16));
    if (m_position > 0.0f)
        strix::fillRun(painter, track, slant, m_position);
    if (m_position < 1.0f) {
        painter.setPen(Pen(Color(255, 255, 255, static_cast<int>(std::lround((m_hovered ? 120 : 70) * (1.0f - m_position)))), 1.0f));
        painter.setNoBrush();
        painter.drawPolygon(strix::slanted(track.adjusted(0.5f, 0.5f, -0.5f, -0.5f), slant));
    }

    // The knob, as slanted, a little in from the track's edge.
    const float pad = 3.0f;
    const float knobHeight = track.height - 2.0f * pad;
    const float knobSlant = slant * knobHeight / track.height;
    const float knobWidth = 15.0f + knobSlant;
    const float travel = track.width - knobWidth - 2.0f * pad - (slant - knobSlant);
    const float x = track.x + pad + (slant - knobSlant) / 2.0f + travel * m_position;
    const int light = static_cast<int>(std::lround(150.0f + 105.0f * m_position));
    painter.fillConvexPolygon(strix::slanted(RectF(x, track.y + pad, knobWidth, knobHeight), knobSlant),
                              Color(255, 255, 255, m_hovered ? 255 : light));
}

// ---------------------------------------------------------------------
// The slider
// ---------------------------------------------------------------------

namespace {

constexpr float kTrackHeight = 10.0f;
constexpr float kKnobHeight = 20.0f;
constexpr float kKnobBody = 7.0f;

float knobWidth()
{
    return kKnobBody + strix::slantFor(kKnobHeight);
}

} // namespace

SlantSlider::SlantSlider(Widget* parent)
    : Widget(parent)
{
    setHoverEnabled(true);
    setCursor(CursorShape::PointingHand);
    setFixedHeight(kHeight);
}

void SlantSlider::setMaximum(int maximum)
{
    maximum = std::max(1, maximum);
    if (m_maximum == maximum)
        return;
    m_maximum = maximum;
    m_value = std::min(m_value, m_maximum);
    update();
}

void SlantSlider::setValueSilently(int value)
{
    value = std::clamp(value, 0, m_maximum);
    if (m_value == value)
        return;
    m_value = value;
    update();
}

void SlantSlider::step(int steps)
{
    const int stride = std::max(1, (m_maximum + 10) / 20);
    moveTo(m_value + steps * stride);
}

void SlantSlider::moveTo(int value)
{
    value = std::clamp(value, 0, m_maximum);
    if (m_value == value)
        return;
    m_value = value;
    update();
    moved.emit(value);
}

RectF SlantSlider::track() const
{
    const float inset = knobWidth() / 2.0f;
    return RectF(inset, (static_cast<float>(height()) - kTrackHeight) / 2.0f, static_cast<float>(width()) - 2.0f * inset,
                 kTrackHeight);
}

int SlantSlider::valueAt(int x) const
{
    const RectF bar = track();
    const float slant = strix::slantFor(bar.height);
    const float body = std::max(1.0f, bar.width - slant);
    const float along = std::clamp((static_cast<float>(x) - bar.x - slant / 2.0f) / body, 0.0f, 1.0f);
    return static_cast<int>(std::lround(along * static_cast<float>(m_maximum)));
}

void SlantSlider::enterEvent(const Point& pos)
{
    Widget::enterEvent(pos);
    m_hovered = true;
    update();
}

void SlantSlider::leaveEvent()
{
    Widget::leaveEvent();
    m_hovered = false;
    update();
}

void SlantSlider::hideEvent()
{
    Widget::hideEvent();
    m_hovered = m_dragging = false;
    m_wheelRest = 0;
}

void SlantSlider::mousePressEvent(MouseEvent& e)
{
    if (e.button != MouseButton::Left) {
        Widget::mousePressEvent(e);
        return;
    }
    m_dragging = true;
    moveTo(valueAt(e.pos.x));
    update();
}

void SlantSlider::mouseMoveEvent(MouseEvent& e)
{
    if (!m_dragging) {
        Widget::mouseMoveEvent(e);
        return;
    }
    moveTo(valueAt(e.pos.x));
}

void SlantSlider::mouseReleaseEvent(MouseEvent& e)
{
    if (e.button != MouseButton::Left || !m_dragging) {
        Widget::mouseReleaseEvent(e);
        return;
    }
    m_dragging = false;
    moveTo(valueAt(e.pos.x));
    update();
}

void SlantSlider::wheelEvent(WheelEvent& e)
{
    // A notch is 120; a trackpad's run of smaller ones adds up to them.
    m_wheelRest += e.angleDelta.y != 0 ? e.angleDelta.y : e.angleDelta.x;
    const int notches = m_wheelRest / 120;
    m_wheelRest -= notches * 120;
    if (notches != 0)
        step(notches);
    e.accept();
}

void SlantSlider::paintEvent(Painter& painter)
{
    const RectF bar = track();
    const float slant = strix::slantFor(bar.height);
    const float body = bar.width - slant;
    const float at = static_cast<float>(m_value) / static_cast<float>(m_maximum);
    const bool lit = m_hovered || m_dragging;

    // The track: dark, and lit in the run as far as the level goes -- each
    // point in the colour it has along the whole track.
    painter.fillConvexPolygon(strix::slanted(bar, slant), Color(255, 255, 255, lit ? 24 : 14));
    painter.setPen(Pen(Color(255, 255, 255, lit ? 70 : 40), 1.0f));
    painter.setNoBrush();
    painter.drawPolygon(strix::slanted(bar.adjusted(0.5f, 0.5f, -0.5f, -0.5f), slant));
    if (at > 0.0f)
        strix::fillRunPart(painter, bar, slant, at, lit ? 1.0f : 0.85f);

    // The knob: upright where the level is, as slanted as the slash.
    const float knobSlant = strix::slantFor(kKnobHeight);
    const float centre = bar.x + slant / 2.0f + body * at;
    const RectF knob(centre - knobWidth() / 2.0f, (static_cast<float>(height()) - kKnobHeight) / 2.0f, knobWidth(),
                     kKnobHeight);
    if (lit)
        strix::glowRun(painter, knob, knobSlant, 0.8f);
    painter.fillConvexPolygon(strix::slanted(knob, knobSlant), Color(255, 255, 255, lit ? 255 : 225));
}

// ---------------------------------------------------------------------
// The corner's glyphs
// ---------------------------------------------------------------------

GlyphButton::GlyphButton(Glyph glyph, Widget* parent)
    : Widget(parent)
    , m_glyph(glyph)
{
    setHoverEnabled(true);
    setCursor(CursorShape::PointingHand);
    setFixedSize(kSize, kSize);
}

void GlyphButton::enterEvent(const Point& pos)
{
    Widget::enterEvent(pos);
    m_hovered = true;
    update();
}

void GlyphButton::leaveEvent()
{
    Widget::leaveEvent();
    m_hovered = false;
    update();
}

void GlyphButton::mouseReleaseEvent(MouseEvent& e)
{
    if (e.button != MouseButton::Left || !rect().contains(e.pos)) {
        Widget::mouseReleaseEvent(e);
        return;
    }
    clicked.emit();
}

void GlyphButton::paintEvent(Painter& painter)
{
    const float cx = static_cast<float>(width()) / 2.0f;
    const float cy = static_cast<float>(height()) / 2.0f + 0.5f;
    painter.setPen(Pen(m_hovered ? strix::red() : strix::inkDim(), 1.6f));
    painter.setNoBrush();
    if (m_glyph == Glyph::Power) {
        // The power sign: a ring open at the top, a stroke through the gap.
        const float radius = 6.0f;
        painter.drawArc(RectF(cx - radius, cy - radius, 2.0f * radius, 2.0f * radius), 125.0f, 290.0f);
        painter.drawLine(cx, cy - radius - 1.5f, cx, cy - 1.0f);
        return;
    }
    // The door out: its frame, open on the right, and an arrow leaving
    // through it.
    const float top = cy - 6.5f;
    const float bottom = cy + 6.5f;
    const float left = cx - 6.5f;
    const float jamb = cx + 0.5f;
    painter.drawLine(jamb, top, left, top);
    painter.drawLine(left, top, left, bottom);
    painter.drawLine(left, bottom, jamb, bottom);
    painter.drawLine(jamb, top, jamb, top + 3.0f);
    painter.drawLine(jamb, bottom, jamb, bottom - 3.0f);
    const float tip = cx + 7.0f;
    painter.drawLine(cx - 3.0f, cy, tip, cy);
    painter.drawLine(tip - 3.5f, cy - 3.5f, tip, cy);
    painter.drawLine(tip - 3.5f, cy + 3.5f, tip, cy);
}

} // namespace rog::ui
