#include "app/InputPopup.h"

#include "app/Autostart.h"
#include "app/Desktop.h"
#include "app/MonitorController.h"
#include "app/PopupParts.h"
#include "app/PopupStyle.h"
#include "app/ToolTips.h"
#include "app/TrayIcon.h"
#include "ui/Application.h"
#include "ui/Event.h"
#include "ui/Icon.h"
#include "ui/Timer.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace rog::ui {

namespace {

// A click on the icon that took the focus off the popup and so hid it: not
// one to show it again.
constexpr auto kReopenGrace = std::chrono::milliseconds(350);
// How long the popup stays after a switch, the input it went to lit: long
// enough to be seen, the screen about to go to another machine.
constexpr int kLingerMs = 700;

constexpr int kPad = 18;
constexpr int kHeaderHeight = 86;
constexpr int kListTop = 100;
constexpr int kRowGap = 4;
constexpr int kListBottomGap = 14;
constexpr int kFooterHeight = 54;
// The places kept while the monitor is asked what it has: the ROG monitors'
// three.
constexpr int kGhosts = 3;
// The room a message takes in the inputs' place.
constexpr int kMessageHeight = kGhosts * InputButton::kHeight + (kGhosts - 1) * kRowGap;
// Under the inputs, where the monitor says how bright it is: its caption,
// and the slider under it.
constexpr int kBrightnessGap = 14;
constexpr int kBrightnessCaption = 18;
constexpr int kBrightnessHeight = kBrightnessCaption + SlantSlider::kHeight;

std::string upper(const std::string& text)
{
    std::string out = text;
    std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return out;
}

// What is said in the inputs' place when there are none to show.
struct Message {
    std::string headline;
    std::string body;
};

Message messageFor(const MonitorState& state)
{
    switch (state.phase) {
    case MonitorState::Phase::NoMonitor:
        return { "NO MONITOR", "No external monitor is connected to this machine." };
    case MonitorState::Phase::NoAccess:
#if defined(__linux__)
        return { "ACCESS DENIED",
                 "No permission for " + state.detail
                     + ". publish/Linux/install.sh installs the udev rule that opens the monitor's I2C bus." };
#else
        return { "ACCESS DENIED", "The system does not let the tool reach the monitor." };
#endif
    case MonitorState::Phase::NoBus:
        return { "NO DDC BUS", "No I2C bus to the monitor was found." };
    case MonitorState::Phase::NoReply:
        return { "NO ANSWER", "The monitor does not answer. Switch DDC/CI on in its menu." };
    default:
        return {};
    }
}

} // namespace

// ---------------------------------------------------------------------
// What the popup shows, on the dialog's ground: the header, the inputs or
// what stands in their place, the footer.
// ---------------------------------------------------------------------

class PopupBody : public Widget
{
public:
    PopupBody(MonitorController* controller, Widget* parent)
        : Widget(parent)
        , m_controller(controller)
    {
        m_quit = new GlyphButton(GlyphButton::Glyph::Exit, this);
        m_quit->setToolTip("Quit ROG Monitor Tool");
        m_quit->clicked.connect(this, [this] { quit.emit(); });

        m_powerOff = new GlyphButton(GlyphButton::Glyph::Power, this);
        m_powerOff->setToolTip("Turn the monitor off, as its power button does. Only its power button turns it on again.");
        m_powerOff->setVisible(false);
        m_powerOff->clicked.connect(this, [this] { m_controller->powerOff(); });

        for (int i = 0; i < kGhosts; ++i) {
            auto* ghost = new GhostButton(this);
            ghost->setDelay(0.16f * static_cast<float>(i));
            m_ghosts.push_back(ghost);
        }

        m_retry = new InputButton(this);
        m_retry->setInput(0, "Look again", "");
        m_retry->setToolTip("Look for the monitor again");
        m_retry->clicked.connect(this, [this] { m_controller->refresh(); });

        m_brightness = new SlantSlider(this);
        m_brightness->setVisible(false);
        m_brightness->setToolTip("The monitor's brightness: drag it, click along it, scroll over it, or use the arrow keys");
        m_brightness->moved.connect(this, [this](int value) {
            m_controller->setBrightness(value);
            update();
        });

        m_autostart = new SlantSwitch(this);
        m_autostart->setCheckedSilently(autostart::enabled());
        m_autostart->setToolTip("Start ROG Monitor Tool when you log in");
        m_autostart->toggled.connect(this, [this](bool on) {
            // As it is, not as it was asked: an entry that would not be
            // written leaves the switch off.
            autostart::setEnabled(on);
            if (autostart::enabled() != on)
                m_autostart->setCheckedSilently(!on);
            update();
        });

        controller->changed.connect(this, [this] { rebuild(); });
        rebuild();
    }

    // How tall the popup is for what there is to show.
    int wantedHeight() const
    {
        const int extra = showsBrightness() ? kBrightnessGap + kBrightnessHeight : 0;
        return kListTop + listHeight() + extra + kListBottomGap + kFooterHeight;
    }

    // The brightness a step brighter (1) or darker (-1): its keys.
    void stepBrightness(int steps)
    {
        if (showsBrightness())
            m_brightness->step(steps);
    }

    // As the popup opens: the switch as the system has it now.
    void aboutToShow() { m_autostart->setCheckedSilently(autostart::enabled()); }

    // The input with this number, from 1: its key.
    void press(int number)
    {
        const MonitorState& state = m_controller->state();
        if (state.phase == MonitorState::Phase::Ready && number >= 1 && number <= static_cast<int>(state.inputs.size()))
            choose(state.inputs[static_cast<size_t>(number - 1)].code);
    }

    Signal<> quit;
    // What there is to show changed, and with it, maybe, the height.
    Signal<> resized;

protected:
    void resizeEvent(const Size& oldSize, const Size& newSize) override
    {
        Widget::resizeEvent(oldSize, newSize);
        arrange();
    }

    void hideEvent() override
    {
        Widget::hideEvent();
        for (GhostButton* ghost : m_ghosts)
            ghost->setRunning(false);
    }

    void showEvent() override
    {
        Widget::showEvent();
        rebuild();
    }

    void paintEvent(Painter& painter) override
    {
        const MonitorState& state = m_controller->state();
        const auto W = static_cast<float>(width());
        const auto H = static_cast<float>(height());
        const auto radius = Surface::cornerRadius();

        paintGround(painter, W, H, radius);
        paintHeader(painter, state, W);

        // Marks at the corners of where the inputs stand, as on ROG's own
        // panels.
        const float listTop = static_cast<float>(kListTop) - 7.0f;
        const float listBottom = H - static_cast<float>(kFooterHeight) - 7.0f;
        painter.setPen(Pen(Color(255, 255, 255, 64), 1.0f));
        const float tick = 6.0f;
        for (const float x : { 7.5f, W - 7.5f }) {
            const float inward = x < W / 2.0f ? tick : -tick;
            for (const float y : { listTop, listBottom }) {
                const float down = y < H / 2.0f ? tick : -tick;
                painter.drawLine(x, y, x + inward, y);
                painter.drawLine(x, y, x, y + down);
            }
        }

        if (const Message message = messageFor(state); !message.headline.empty())
            paintMessage(painter, message, W);

        // Over the slider: what it is, and where it stands.
        if (m_brightness->isVisible()) {
            const float middle = static_cast<float>(brightnessTop()) + kBrightnessCaption / 2.0f - 2.0f;
            painter.setFont(strix::captionFont());
            painter.setPen(strix::inkDim());
            strix::drawTracked(painter, static_cast<float>(kPad) + 2.0f, middle, "BRIGHTNESS", 1.6f);
            const int percent = static_cast<int>(
                std::lround(100.0 * m_brightness->value() / std::max(1, m_brightness->maximum())));
            const std::string level = std::to_string(percent) + "%";
            painter.setPen(strix::ink());
            const float levelWidth = strix::trackedWidth(strix::captionFont(), level, 1.4f);
            strix::drawTracked(painter, W - static_cast<float>(kPad) - 2.0f - levelWidth, middle, level, 1.4f);
        }

        // The footer: what the switch is for.
        const float footerMiddle = H - static_cast<float>(kFooterHeight) / 2.0f + 2.0f;
        painter.setFont(strix::captionFont());
        painter.setPen(m_autostart->isChecked() ? strix::ink() : strix::inkDim());
        strix::drawTracked(painter, static_cast<float>(kPad) + 2.0f, footerMiddle, "START WITH SYSTEM", 1.6f);

        // ROG_FPS=1: the popup's frames a second, on stderr -- what an
        // animation costs is paid that often.
        static const bool countFrames = std::getenv("ROG_FPS") != nullptr;
        if (countFrames) {
            static int frames = 0;
            static auto since = std::chrono::steady_clock::now();
            ++frames;
            const auto now = std::chrono::steady_clock::now();
            if (now - since >= std::chrono::seconds(1)) {
                std::fprintf(stderr, "ROG_FPS %.1f frames/s\n", frames / std::chrono::duration<double>(now - since).count());
                frames = 0;
                since = now;
            }
        }
    }

private:
    // The inputs' room, or a message's in their place.
    int listHeight() const
    {
        const MonitorState& state = m_controller->state();
        const int count = static_cast<int>(state.inputs.size());
        const bool list = state.phase == MonitorState::Phase::Ready && count > 0;
        return list ? count * InputButton::kHeight + (count - 1) * kRowGap : kMessageHeight;
    }

    // Whether the monitor told its brightness, and so has its slider.
    bool showsBrightness() const
    {
        const MonitorState& state = m_controller->state();
        return state.phase == MonitorState::Phase::Ready && state.brightness >= 0;
    }

    int brightnessTop() const { return kListTop + listHeight() + kBrightnessGap; }

    // Whether there is a monitor to turn off.
    bool showsPowerOff() const { return m_controller->state().phase == MonitorState::Phase::Ready; }

    void choose(int code)
    {
        const MonitorState& state = m_controller->state();
        // The one it shows already: nothing to send.
        if (code == state.current || state.switching >= 0)
            return;
        m_controller->switchTo(code);
    }

    // The children as the monitor's state has them.
    void rebuild()
    {
        const MonitorState& state = m_controller->state();
        const bool ready = state.phase == MonitorState::Phase::Ready;
        const bool searching = state.phase == MonitorState::Phase::Searching;

        const size_t count = ready ? state.inputs.size() : 0;
        while (m_inputs.size() < count) {
            auto* button = new InputButton(this);
            const size_t index = m_inputs.size();
            button->clicked.connect(this, [this, index] {
                const MonitorState& now = m_controller->state();
                if (index < now.inputs.size())
                    choose(now.inputs[index].code);
            });
            m_inputs.push_back(button);
        }
        for (size_t i = 0; i < m_inputs.size(); ++i) {
            InputButton* button = m_inputs[i];
            button->setVisible(i < count);
            if (i >= count)
                continue;
            const InputItem& input = state.inputs[i];
            button->setInput(static_cast<int>(i) + 1, input.label, input.tag);
            const std::string key = i < 9 ? " (key " + std::to_string(i + 1) + ")" : std::string();
            button->setToolTip(input.code == state.current ? "The monitor shows " + input.label + " now"
                                                           : "Switch the monitor to " + input.label + key);
            // While the monitor is on its way: the one asked for striped,
            // the rest out of reach.
            const bool switching = state.switching >= 0;
            button->setState(input.code == state.switching ? InputButton::State::Switching
                             : input.code == state.current && !switching ? InputButton::State::Active
                                                                         : InputButton::State::Idle);
            button->setEnabled(!switching || input.code == state.switching);
        }
        for (GhostButton* ghost : m_ghosts) {
            ghost->setVisible(searching);
            ghost->setRunning(searching && isVisible());
        }
        m_retry->setVisible(!ready && !searching);

        // The level as the monitor has it -- not while it is being dragged,
        // the hand's ahead of what the monitor has been told.
        m_brightness->setVisible(showsBrightness());
        if (showsBrightness()) {
            m_brightness->setMaximum(state.brightnessMax);
            if (!m_brightness->isDragging())
                m_brightness->setValueSilently(state.brightness);
        }

        m_powerOff->setVisible(showsPowerOff());
        m_powerOff->setEnabled(state.switching < 0);

        arrange();
        update();
        resized.emit();
    }

    void arrange()
    {
        const int W = width();
        const int H = height();
        // The door at the corner, the power sign beside it.
        m_quit->move(W - kPad - GlyphButton::kSize + 6, 12);
        m_powerOff->move(W - kPad - 2 * GlyphButton::kSize + 4, 12);
        int y = kListTop;
        for (InputButton* button : m_inputs) {
            if (button->isHidden())
                continue;
            button->setGeometry(kPad - 3, y, W - 2 * kPad + 6, InputButton::kHeight);
            y += InputButton::kHeight + kRowGap;
        }
        y = kListTop;
        for (GhostButton* ghost : m_ghosts) {
            ghost->setGeometry(kPad - 3, y, W - 2 * kPad + 6, InputButton::kHeight);
            y += InputButton::kHeight + kRowGap;
        }
        m_retry->setGeometry(kPad - 3, kListTop + kMessageHeight - InputButton::kHeight, W - 2 * kPad + 6, InputButton::kHeight);
        m_brightness->setGeometry(kPad - 3, brightnessTop() + kBrightnessCaption, W - 2 * kPad + 6, SlantSlider::kHeight);
        m_autostart->move(W - kPad - SlantSwitch::kWidth, H - kFooterHeight / 2 + 2 - SlantSwitch::kHeight / 2);
    }

    // Over the dialog's own ground: the light at the top in pink and at the
    // foot in cyan, the slash across, and the lines that part header and
    // footer from the inputs.
    void paintGround(Painter& painter, float W, float H, float radius)
    {
        {
            const float reach = 170.0f;
            const Painter::DrawMark mark = painter.drawMark();
            painter.fillRoundedRect(RectF(0.0f, 0.0f, W, reach), radius, Color::white(), RoundTop);
            strix::recolor(painter, mark, [&](const PointF& at) {
                const float across = std::clamp(at.x / W, 0.0f, 1.0f);
                const float down = std::clamp(at.y / reach, 0.0f, 1.0f);
                Color color = strix::gradientAt(across * 0.55f);
                color.a = static_cast<uint8_t>(std::lround((84.0f - 50.0f * across) * (1.0f - down)));
                return color;
            });
        }
        {
            const float reach = 130.0f;
            const Painter::DrawMark mark = painter.drawMark();
            painter.fillRoundedRect(RectF(0.0f, H - reach, W, reach), radius, Color::white(), RoundBottom);
            strix::recolor(painter, mark, [&](const PointF& at) {
                const float across = std::clamp(at.x / W, 0.0f, 1.0f);
                const float up = std::clamp((at.y - (H - reach)) / reach, 0.0f, 1.0f);
                Color color = strix::gradientAt(0.45f + across * 0.55f);
                color.a = static_cast<uint8_t>(std::lround((16.0f + 44.0f * across) * up));
                return color;
            });
        }

        // The slash: a wide band from the top right down to the left, faint,
        // and a thin bright one beside it.
        const float slant = strix::slantFor(H);
        strix::fillRun(painter, RectF(W - 132.0f - slant, 0.0f, 74.0f + slant, H), slant, 0.045f);
        strix::fillRun(painter, RectF(W - 50.0f - slant, 0.0f, 3.0f + slant, H), slant, 0.20f);

        // Under the header: a hairline, and the run over its first stretch.
        const float rule = static_cast<float>(kHeaderHeight);
        painter.fillRect(RectF(static_cast<float>(kPad), rule, W - 2.0f * kPad, 1.0f), Color(255, 255, 255, 30));
        const RectF accent(static_cast<float>(kPad), rule - 1.0f, 96.0f, 3.0f);
        strix::fillRun(painter, accent, strix::slantFor(accent.height) + 2.0f);
        // And at its far end the slashes, each a little brighter than the
        // one before.
        const int slashes = 5;
        for (int i = 0; i < slashes; ++i) {
            const RectF slash(W - static_cast<float>(kPad) - static_cast<float>((slashes - i) * 8), rule - 9.0f, 7.0f, 9.0f);
            Color color = strix::gradientAt(0.55f + 0.1f * static_cast<float>(i));
            color.a = static_cast<uint8_t>(70 + 46 * i);
            painter.fillConvexPolygon(strix::slanted(slash, 3.0f), color);
        }
        // Over the footer: a hairline.
        painter.fillRect(RectF(static_cast<float>(kPad), H - static_cast<float>(kFooterHeight), W - 2.0f * kPad, 1.0f),
                         Color(255, 255, 255, 30));
    }

    void paintHeader(Painter& painter, const MonitorState& state, float W)
    {
        // ROG's mark, in the run's first half.
        const float left = static_cast<float>(kPad);
        const RectF mark(left - 3.0f, 15.0f, 50.0f, 50.0f);
        const Painter::DrawMark before = painter.drawMark();
        paintSvgIcon(painter, mark, "icons/rog.svg", Color::white());
        strix::shade(painter, before, strix::between(PointF(mark.x, 0.0f), PointF(mark.right(), 0.0f)), 0.0f, 0.62f);

        // The monitor's name.
        const float textLeft = mark.right() + 10.0f;
        // (Clear of the two glyphs at the corner.)
        const float textWidth = W - textLeft - static_cast<float>(kPad) - 2.0f * GlyphButton::kSize;
        painter.setFont(strix::titleFont());
        painter.setPen(strix::ink());
        strix::drawLeaning(painter, textLeft, 31.0f, state.name.empty() ? "ROG MONITOR" : upper(state.name), textWidth);

        // Under it: whose it is, and how the link to it stands.
        const bool ready = state.phase == MonitorState::Phase::Ready;
        const bool searching = state.phase == MonitorState::Phase::Searching;
        const std::string maker = state.maker.empty() || state.maker == "ASUS" ? "REPUBLIC OF GAMERS" : upper(state.maker);
        const bool linked = ready && state.answering;
        const std::string link = linked ? "LINKED" : ready ? "NO REPLY" : searching ? "SCANNING" : "OFFLINE";
        const Color linkColor = linked ? strix::cyan() : searching ? strix::pink() : strix::red();
        const float line = 55.0f;
        painter.setFont(strix::captionFont());
        painter.setPen(strix::inkDim());
        float x = textLeft + strix::drawTracked(painter, textLeft, line, maker, 1.5f) + 9.0f;
        // Two slashes between them.
        for (int i = 0; i < 2; ++i) {
            painter.fillConvexPolygon(strix::slanted(RectF(x, line - 5.0f, 5.5f, 10.0f), 3.0f), linkColor);
            x += 5.0f;
        }
        painter.setPen(linkColor);
        strix::drawTracked(painter, x + 7.0f, line, link, 1.5f);
    }

    void paintMessage(Painter& painter, const Message& message, float W)
    {
        const float left = static_cast<float>(kPad) + 2.0f;
        const float width = W - 2.0f * left;
        float y = static_cast<float>(kListTop) + 14.0f;
        painter.setFont(strix::labelFont());
        painter.setPen(strix::red());
        strix::drawLeaning(painter, left, y, message.headline, width);
        y += 20.0f;
        const Font body = strix::bodyFont();
        const FontMetrics metrics(body);
        painter.setFont(body);
        painter.setPen(strix::inkDim());
        const float lineHeight = static_cast<float>(metrics.height()) + 2.0f;
        int shown = 0;
        for (const std::string& text : metrics.wrappedLines(message.body, static_cast<int>(width))) {
            if (++shown > 3)
                break;
            painter.drawText(RectF(left, y, width, lineHeight), AlignLeft | AlignVCenter, text);
            y += lineHeight;
        }
    }

    MonitorController* m_controller;
    GlyphButton* m_quit = nullptr;
    GlyphButton* m_powerOff = nullptr;
    std::vector<InputButton*> m_inputs;
    std::vector<GhostButton*> m_ghosts;
    InputButton* m_retry = nullptr;
    SlantSlider* m_brightness = nullptr;
    SlantSwitch* m_autostart = nullptr;
};

// ---------------------------------------------------------------------
// The popup
// ---------------------------------------------------------------------

InputPopup::InputPopup(MonitorController* controller)
    : m_controller(controller)
{
    m_body = new PopupBody(controller, nullptr);
    setContent(m_body);
    setFixedSize(kWidth, m_body->wantedHeight());

    m_body->quit.connect(this, [this] { quitRequested.emit(); });
    m_body->resized.connect(this, [this] { fit(); });
    // The monitor took the switch: the popup has done what it was opened
    // for.
    controller->switched.connect(this, [this](bool taken) {
        if (taken && isWindowVisible())
            Timer::singleShot(kLingerMs, this, [this] { dismiss(); });
    });
    // The monitor went dark: nothing left to show on it.
    controller->poweredOff.connect(this, [this](bool taken) {
        if (taken)
            dismiss();
    });
}

void InputPopup::fit()
{
    const int wanted = m_body->wantedHeight();
    if (wanted == height())
        return;
    setFixedSize(kWidth, wanted);
    if (isWindowVisible())
        place();
}

void InputPopup::place()
{
    // In screen coordinates: device pixels on Windows and X11.
    const Size frame = frameSize();
    const int popupWidth = frame.width;
    const int popupHeight = frame.height;
    if (m_icon.isEmpty()) {
        const Rect avail = workArea(Application::primaryScreen().availableGeometry);
        setScreenPos(Point(avail.x + (avail.width - popupWidth) / 2, avail.y + (avail.height - popupHeight) / 2));
        return;
    }
    // On the screen the icon is on: under it where it is in the upper half
    // (a menu bar), over it otherwise (a taskbar at the bottom), centred on
    // it and kept on the screen.
    // (The work area as the desktop has it: on Linux GLFW reports the whole
    // monitor, and the popup would stand under GNOME's top bar.)
    Rect avail = workArea(Application::primaryScreen().availableGeometry);
    for (const Screen& s : Application::screens())
        if (s.geometry.contains(Point(m_icon.x + m_icon.width / 2, m_icon.y + m_icon.height / 2)))
            avail = workArea(s.availableGeometry);
    int x = m_icon.x + m_icon.width / 2 - popupWidth / 2;
    x = std::clamp(x, avail.x + 8, std::max(avail.x + 8, avail.x + avail.width - popupWidth - 8));
    const bool top = m_icon.y + m_icon.height / 2 < avail.y + avail.height / 2;
    int y = top ? std::max(m_icon.y + m_icon.height, avail.y) + 6 : std::min(m_icon.y, avail.y + avail.height) - popupHeight - 8;
    y = std::clamp(y, avail.y + 4, std::max(avail.y + 4, avail.y + avail.height - popupHeight - 4));
    setScreenPos(Point(x, y));
}

void InputPopup::open()
{
    // As it opens: the monitor looked at again -- which input it shows may
    // have been changed at the monitor itself -- and the switch as the
    // system has it.
    m_controller->refresh();
    m_body->aboutToShow();
    fit();
    place();
    showWindow();
    TrayIcon::activateApplication();
    activateWindow();
    m_background.watch(true);
}

void InputPopup::toggleAt(const Rect& icon)
{
    if (isWindowVisible()) {
        dismiss();
        return;
    }
    if (std::chrono::steady_clock::now() - m_hiddenAt < kReopenGrace)
        return;
    showAt(icon);
}

void InputPopup::showAt(const Rect& icon)
{
    m_icon = icon;
    open();
}

void InputPopup::showCentred()
{
    m_icon = Rect();
    open();
}

void InputPopup::dismiss()
{
    if (!isWindowVisible())
        return;
    m_hiddenAt = std::chrono::steady_clock::now();
    hideWindow();
    dismissed.emit();
}

void InputPopup::activeChangeEvent(bool active)
{
    // Gone as soon as anything else -- another window, another application,
    // the icon itself -- takes the focus.
    if (!active)
        dismiss();
}

void InputPopup::keyPressEvent(KeyEvent& e)
{
    if (e.key == Key::Escape) {
        dismiss();
        return;
    }
    // An input by its number.
    if (const int digit = keyDigit(e.key); digit >= 1) {
        m_body->press(digit);
        return;
    }
    // The brightness, a step at a time.
    if (e.key == Key::Left || e.key == Key::Right)
        m_body->stepBrightness(e.key == Key::Right ? 1 : -1);
}

void InputPopup::hideEvent()
{
    tooltips::hide();
    // However it went.
    m_background.watch(false);
}

void InputPopup::paintOverlay(Painter& painter)
{
    tooltips::paint(painter, Size(width(), height()));
}

void InputPopup::hoverChanged(Widget* widget, const Point& pointer)
{
    tooltips::hovered(widget, pointer);
}

void InputPopup::pressed()
{
    tooltips::pressed();
}

} // namespace rog::ui
