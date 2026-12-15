#pragma once

#include "ui/Signal.h"

#include <chrono>

namespace rog::ui {

// A value running from a start to an end value over a duration, stepped by
// the event loop once a frame while it runs.
class Animation : public Object
{
public:
    enum class Easing {
        Linear,
        InOutQuad,
    };

    Animation() = default;
    ~Animation() override;

    void setDuration(int ms) { m_durationMs = ms; }
    // How often it runs; -1 for over and over until stopped.
    void setLoopCount(int count) { m_loops = count; }
    void setEasing(Easing easing) { m_easing = easing; }
    void setStartValue(double value) { m_from = value; }
    void setEndValue(double value) { m_to = value; }

    void start();
    void stop();
    bool isRunning() const { return m_running; }

    Signal<double> valueChanged;
    Signal<> finished;

    // For the event loop: steps every running animation.
    static void tickAll(std::chrono::steady_clock::time_point now);
    static bool anyRunning();

private:
    void tick(std::chrono::steady_clock::time_point now);

    int m_durationMs = 250;
    int m_loops = 1;
    Easing m_easing = Easing::Linear;
    double m_from = 0.0;
    double m_to = 1.0;
    bool m_running = false;
    std::chrono::steady_clock::time_point m_started {};
};

} // namespace rog::ui
