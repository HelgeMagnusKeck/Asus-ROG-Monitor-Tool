#include "app/ToolTips.h"

#include "app/PopupStyle.h"
#include "ui/Font.h"
#include "ui/Painter.h"
#include "ui/Surface.h"
#include "ui/Timer.h"
#include "ui/Widget.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <string>
#include <vector>

namespace rog::ui::tooltips {

namespace {

// How long the pointer rests before one shows; moved on to another while
// one shows, that one's shows at once.
constexpr int kDelayMs = 550;
// Its room round the text, and how wide it grows before it wraps.
constexpr float kPadX = 10.0f;
constexpr float kPadY = 6.0f;
constexpr int kMaxTextWidth = 240;
// Where it stands from the pointer's tip: below it, clear of the cursor.
constexpr int kOffsetX = 12;
constexpr int kOffsetY = 20;
// Kept this far inside the window's edges.
constexpr float kMargin = 6.0f;

struct State {
    std::unique_ptr<Timer> timer;
    // What the pointer rests on, what it says, and where the pointer was.
    Widget* target = nullptr;
    std::string text;
    Point pointer;
    bool showing = false;
};

State& state()
{
    // Never destroyed: its timer must not outlive the timers' registry at
    // exit.
    static State* s = new State;
    return *s;
}

void repaint()
{
    if (State& s = state(); s.target)
        s.target->update();
}

Timer& timer()
{
    State& s = state();
    if (!s.timer) {
        s.timer = std::make_unique<Timer>();
        s.timer->setSingleShot(true);
        s.timer->timeout.connect([] {
            State& st = state();
            st.showing = !st.text.empty();
            repaint();
        });
    }
    return *s.timer;
}

// What the widget the pointer is on says: its own, or the nearest one's it
// stands in.
Widget* speaker(Widget* widget)
{
    for (Widget* w = widget; w; w = w->parentWidget())
        if (!w->toolTip().empty())
            return w;
    return nullptr;
}

} // namespace

void hovered(Widget* widget, const Point& pointer)
{
    State& s = state();
    Widget* target = speaker(widget);
    if (target == s.target)
        return;
    const bool wasShowing = s.showing;
    repaint();
    s.target = target;
    s.text = target ? target->toolTip() : std::string();
    s.pointer = pointer;
    timer().stop();
    s.showing = false;
    if (!target)
        return;
    // From one to the next: there at once.
    if (wasShowing) {
        s.showing = true;
        repaint();
        return;
    }
    timer().start(kDelayMs);
}

void pressed()
{
    State& s = state();
    timer().stop();
    if (s.showing) {
        s.showing = false;
        repaint();
    }
}

void hide()
{
    State& s = state();
    timer().stop();
    s.showing = false;
    s.target = nullptr;
    s.text.clear();
}

void paint(Painter& painter, const Size& size)
{
    State& s = state();
    if (!s.showing || s.text.empty())
        return;
    const Font font = strix::bodyFont();
    const FontMetrics metrics(font);
    const std::vector<std::string> lines = metrics.wrappedLines(s.text, kMaxTextWidth);
    float textWidth = 0.0f;
    for (const std::string& line : lines)
        textWidth = std::max(textWidth, metrics.horizontalAdvanceF(line));
    const float lineHeight = static_cast<float>(metrics.height()) + 1.0f;
    const float W = std::ceil(textWidth) + 2.0f * kPadX + 1.0f;
    const float H = static_cast<float>(lines.size()) * lineHeight + 2.0f * kPadY + 2.0f;

    // Under the pointer where there is room, over it where there is not;
    // inside the window either way.
    const auto sw = static_cast<float>(size.width);
    const auto sh = static_cast<float>(size.height);
    float x = static_cast<float>(s.pointer.x + kOffsetX);
    float y = static_cast<float>(s.pointer.y + kOffsetY);
    if (y + H > sh - kMargin)
        y = static_cast<float>(s.pointer.y) - H - 6.0f;
    x = std::clamp(x, kMargin, std::max(kMargin, sw - W - kMargin));
    y = std::clamp(y, kMargin, std::max(kMargin, sh - H - kMargin));

    painter.save();
    painter.translate(x, y);
    painter.fillRect(RectF(0.0f, 0.0f, W, H), strix::ground());
    painter.setPen(Pen(Color(255, 255, 255, 40), 1.0f));
    painter.setNoBrush();
    painter.drawRect(RectF(0.5f, 0.5f, W - 1.0f, H - 1.0f));
    strix::fillRun(painter, RectF(0.0f, 0.0f, W, 2.0f), 0.0f);
    painter.setFont(font);
    painter.setPen(strix::ink());
    float line = kPadY + 2.0f;
    for (const std::string& text : lines) {
        painter.drawText(RectF(kPadX, line, W - 2.0f * kPadX, lineHeight), AlignLeft | AlignVCenter, text);
        line += lineHeight;
    }
    painter.restore();
}

} // namespace rog::ui::tooltips
