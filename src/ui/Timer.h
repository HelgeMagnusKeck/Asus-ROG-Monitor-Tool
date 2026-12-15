#pragma once

#include "ui/Signal.h"

#include <chrono>
#include <functional>

namespace rog::ui {

// A main-thread timer, fired by the event loop (Application::exec).
class Timer : public Object
{
public:
    using Clock = std::chrono::steady_clock;

    Timer();
    ~Timer() override;

    void setInterval(int ms) { m_intervalMs = ms; }
    int interval() const { return m_intervalMs; }
    void setSingleShot(bool singleShot) { m_singleShot = singleShot; }

    void start();
    void start(int ms);
    void stop();
    bool isActive() const { return m_active; }

    Signal<> timeout;

    // Calls `work` once after `ms`, unless `context` is gone by then.
    static void singleShot(int ms, const Object* context, std::function<void()> work);

    // For the event loop: fires what is due, and says when the next is.
    static void fireDue(Clock::time_point now);
    static bool nextDeadline(Clock::time_point& deadline);

private:
    int m_intervalMs = 0;
    bool m_singleShot = false;
    bool m_active = false;
    Clock::time_point m_deadline {};
};

} // namespace rog::ui
