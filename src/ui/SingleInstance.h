#pragma once

#include "ui/Signal.h"

#include <memory>
#include <string>

namespace rog::ui {

// Keeps the application to one running copy per user session. The first
// copy holds the guard; a later one, finding it held, asks the first to come
// forward (activationRequested() there, on the main thread) and should end.
//
// Windows: a named mutex and a named event. Elsewhere: a Unix domain socket
// in the user's runtime folder, which the first copy listens on.
class SingleInstanceGuard : public Object
{
public:
    explicit SingleInstanceGuard(std::string name);
    ~SingleInstanceGuard() override;

    // True: this is the first copy. False: another runs, and was told.
    bool tryAcquire();

    Signal<> activationRequested;

    struct Impl;

private:
    std::string m_name;
    std::unique_ptr<Impl> d;
};

} // namespace rog::ui
