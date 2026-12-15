#include "ui/Timer.h"

#include <algorithm>
#include <memory>
#include <vector>

namespace rog::ui {

namespace {

struct OneShot {
    Timer::Clock::time_point deadline;
    std::weak_ptr<void> guard;
    bool guarded = false;
    std::function<void()> work;
};

struct Registry {
    std::vector<Timer*> timers;
    std::vector<OneShot> oneShots;
};

Registry& registry()
{
    static Registry r;
    return r;
}

} // namespace

Timer::Timer() = default;

Timer::~Timer()
{
    stop();
}

void Timer::start()
{
    m_deadline = Clock::now() + std::chrono::milliseconds(std::max(0, m_intervalMs));
    if (!m_active) {
        m_active = true;
        registry().timers.push_back(this);
    }
}

void Timer::start(int ms)
{
    m_intervalMs = ms;
    start();
}

void Timer::stop()
{
    if (!m_active)
        return;
    m_active = false;
    std::erase(registry().timers, this);
}

void Timer::singleShot(int ms, const Object* context, std::function<void()> work)
{
    OneShot shot;
    shot.deadline = Clock::now() + std::chrono::milliseconds(std::max(0, ms));
    if (context) {
        shot.guard = context->lifetime();
        shot.guarded = true;
    }
    shot.work = std::move(work);
    registry().oneShots.push_back(std::move(shot));
}

void Timer::fireDue(Clock::time_point now)
{
    Registry& r = registry();

    // Timers can be stopped, started or destroyed by what a timeout runs:
    // each due one is looked up again before it is fired.
    std::vector<Timer*> due;
    for (Timer* timer : r.timers)
        if (timer->m_deadline <= now)
            due.push_back(timer);
    for (Timer* timer : due) {
        if (std::find(r.timers.begin(), r.timers.end(), timer) == r.timers.end() || timer->m_deadline > now)
            continue;
        if (timer->m_singleShot)
            timer->stop();
        else
            timer->m_deadline = now + std::chrono::milliseconds(std::max(1, timer->m_intervalMs));
        timer->timeout.emit();
    }

    std::vector<OneShot> ready;
    for (auto it = r.oneShots.begin(); it != r.oneShots.end();) {
        if (it->deadline <= now) {
            ready.push_back(std::move(*it));
            it = r.oneShots.erase(it);
        } else {
            ++it;
        }
    }
    for (OneShot& shot : ready)
        if (!shot.guarded || !shot.guard.expired())
            shot.work();
}

bool Timer::nextDeadline(Clock::time_point& deadline)
{
    const Registry& r = registry();
    bool any = false;
    for (const Timer* timer : r.timers) {
        if (!any || timer->m_deadline < deadline)
            deadline = timer->m_deadline;
        any = true;
    }
    for (const OneShot& shot : r.oneShots) {
        if (!any || shot.deadline < deadline)
            deadline = shot.deadline;
        any = true;
    }
    return any;
}

} // namespace rog::ui
