#include "ui/Animation.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace rog::ui {

namespace {

std::vector<Animation*>& running()
{
    static std::vector<Animation*> list;
    return list;
}

double ease(Animation::Easing easing, double t)
{
    switch (easing) {
    case Animation::Easing::InOutQuad:
        return t < 0.5 ? 2.0 * t * t : 1.0 - std::pow(-2.0 * t + 2.0, 2.0) / 2.0;
    case Animation::Easing::Linear:
    default:
        return t;
    }
}

} // namespace

Animation::~Animation()
{
    stop();
}

void Animation::start()
{
    m_started = std::chrono::steady_clock::now();
    if (!m_running) {
        m_running = true;
        running().push_back(this);
    }
    valueChanged.emit(m_from);
}

void Animation::stop()
{
    if (!m_running)
        return;
    m_running = false;
    std::erase(running(), this);
}

void Animation::tick(std::chrono::steady_clock::time_point now)
{
    const double duration = std::max(1, m_durationMs);
    const double elapsed = std::chrono::duration<double, std::milli>(now - m_started).count();
    double progress = elapsed / duration;
    bool done = false;
    if (m_loops < 0) {
        progress -= std::floor(progress);
    } else if (progress >= m_loops) {
        progress = 1.0;
        done = true;
    } else {
        progress -= std::floor(progress);
    }
    valueChanged.emit(m_from + (m_to - m_from) * ease(m_easing, progress));
    if (done) {
        stop();
        finished.emit();
    }
}

void Animation::tickAll(std::chrono::steady_clock::time_point now)
{
    // A step may stop or destroy other animations: each is looked up again.
    const std::vector<Animation*> snapshot = running();
    for (Animation* animation : snapshot)
        if (std::find(running().begin(), running().end(), animation) != running().end())
            animation->tick(now);
}

bool Animation::anyRunning()
{
    return !running().empty();
}

} // namespace rog::ui
