#pragma once

#include <functional>

// Work handed to the main thread from any thread, run by the event loop
// (Application::exec) or by drain().
namespace rog::ui::MainThread {

// Marks the calling thread as the main one. Call first thing in main().
void adopt();
bool isCurrent();

// Queues `work` for the main thread and wakes the event loop. Thread-safe.
void post(std::function<void()> work);

// Runs everything queued so far. Main thread only.
void drain();
bool hasPending();

// What wakes the event loop when work is posted (set by Application).
void setWaker(std::function<void()> waker);

} // namespace rog::ui::MainThread
