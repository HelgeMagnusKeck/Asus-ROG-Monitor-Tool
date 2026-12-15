#include "ui/MainThread.h"

#include <deque>
#include <mutex>
#include <thread>

namespace rog::ui::MainThread {

namespace {

struct Queue {
    std::mutex mutex;
    std::deque<std::function<void()>> work;
    std::function<void()> waker;
    std::thread::id mainId = std::this_thread::get_id();
};

Queue& queue()
{
    static Queue q;
    return q;
}

} // namespace

void adopt()
{
    std::lock_guard<std::mutex> lock(queue().mutex);
    queue().mainId = std::this_thread::get_id();
}

bool isCurrent()
{
    std::lock_guard<std::mutex> lock(queue().mutex);
    return queue().mainId == std::this_thread::get_id();
}

void post(std::function<void()> work)
{
    std::function<void()> waker;
    {
        std::lock_guard<std::mutex> lock(queue().mutex);
        queue().work.push_back(std::move(work));
        waker = queue().waker;
    }
    if (waker)
        waker();
}

void drain()
{
    // One batch: what is posted while it runs waits for the next call, so a
    // job that posts itself again cannot keep the loop here.
    std::deque<std::function<void()>> batch;
    {
        std::lock_guard<std::mutex> lock(queue().mutex);
        batch.swap(queue().work);
    }
    for (std::function<void()>& work : batch)
        work();
}

bool hasPending()
{
    std::lock_guard<std::mutex> lock(queue().mutex);
    return !queue().work.empty();
}

void setWaker(std::function<void()> waker)
{
    std::lock_guard<std::mutex> lock(queue().mutex);
    queue().waker = std::move(waker);
}

} // namespace rog::ui::MainThread
