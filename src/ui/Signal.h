#pragma once

#include <functional>
#include <memory>
#include <vector>

namespace rog::ui {

// Something a signal can be connected in the context of: a slot connected
// with an Object as its context is dropped once the Object is destroyed.
class Object
{
public:
    Object() = default;
    virtual ~Object() = default;
    Object(const Object&) = delete;
    Object& operator=(const Object&) = delete;

    std::weak_ptr<void> lifetime() const { return m_life; }

private:
    std::shared_ptr<char> m_life = std::make_shared<char>(0);
};

// A list of callbacks, called in the order connected. Single-threaded: emit
// and connect on the main thread.
template <typename... Args>
class Signal
{
public:
    using Slot = std::function<void(Args...)>;

    void connect(Slot slot) { add(std::move(slot), {}, false); }

    void connect(const Object* context, Slot slot)
    {
        add(std::move(slot), context ? context->lifetime() : std::weak_ptr<void>(), context != nullptr);
    }

    // Safe if a slot destroys the signal's owner: the slots run from a copy,
    // and nothing of `this` is touched once the first has been called.
    void emit(Args... args) const
    {
        const std::vector<std::shared_ptr<Entry>> entries = m_entries;
        for (const std::shared_ptr<Entry>& entry : entries) {
            if (entry->guarded && entry->guard.expired())
                continue;
            entry->slot(args...);
        }
    }

    void disconnectAll() { m_entries.clear(); }

private:
    struct Entry {
        Slot slot;
        std::weak_ptr<void> guard;
        bool guarded = false;
    };

    void add(Slot slot, std::weak_ptr<void> guard, bool guarded)
    {
        // Slots whose context is gone are dropped here rather than in emit().
        std::erase_if(m_entries, [](const std::shared_ptr<Entry>& e) { return e->guarded && e->guard.expired(); });
        auto entry = std::make_shared<Entry>();
        entry->slot = std::move(slot);
        entry->guard = std::move(guard);
        entry->guarded = guarded;
        m_entries.push_back(std::move(entry));
    }

    std::vector<std::shared_ptr<Entry>> m_entries;
};

} // namespace rog::ui
