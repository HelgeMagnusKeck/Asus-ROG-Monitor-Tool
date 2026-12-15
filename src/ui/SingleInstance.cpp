#include "ui/SingleInstance.h"

#include "ui/MainThread.h"

#include <atomic>
#include <thread>

#if defined(_WIN32)
#include <windows.h>
#else
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#endif

namespace rog::ui {

namespace {

// Tells the guard's owner on the main thread, if it is still there.
void announce(SingleInstanceGuard* guard, const std::weak_ptr<void>& alive)
{
    MainThread::post([guard, alive] {
        if (!alive.expired())
            guard->activationRequested.emit();
    });
}

} // namespace

#if defined(_WIN32)

struct SingleInstanceGuard::Impl {
    HANDLE mutex = nullptr;
    HANDLE activate = nullptr;
    HANDLE stop = nullptr;
    std::thread listener;

    ~Impl()
    {
        if (listener.joinable()) {
            SetEvent(stop);
            listener.join();
        }
        for (HANDLE h : { activate, stop, mutex })
            if (h)
                CloseHandle(h);
    }
};

namespace {

std::wstring widen(const std::string& text)
{
    return std::wstring(text.begin(), text.end());
}

} // namespace

bool SingleInstanceGuard::tryAcquire()
{
    // Local\: this session's, as one tray belongs to one session.
    const std::wstring base = L"Local\\" + widen(m_name);
    const std::wstring eventName = base + L"-activate";

    d->mutex = CreateMutexW(nullptr, TRUE, base.c_str());
    if (d->mutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        if (HANDLE event = OpenEventW(EVENT_MODIFY_STATE, FALSE, eventName.c_str())) {
            SetEvent(event);
            CloseHandle(event);
        }
        return false;
    }

    d->activate = CreateEventW(nullptr, FALSE, FALSE, eventName.c_str());
    d->stop = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!d->activate || !d->stop)
        return true;
    d->listener = std::thread([this, impl = d.get(), alive = lifetime()] {
        const HANDLE handles[] = { impl->stop, impl->activate };
        for (;;) {
            const DWORD which = WaitForMultipleObjects(2, handles, FALSE, INFINITE);
            if (which != WAIT_OBJECT_0 + 1)
                return;
            announce(this, alive);
        }
    });
    return true;
}

#else

struct SingleInstanceGuard::Impl {
    int listening = -1;
    int wake[2] = { -1, -1 };
    std::string socketPath;
    std::thread listener;

    ~Impl()
    {
        if (listener.joinable()) {
            const char byte = 0;
            (void)!write(wake[1], &byte, 1);
            listener.join();
        }
        for (int fd : { listening, wake[0], wake[1] })
            if (fd >= 0)
                close(fd);
        if (!socketPath.empty())
            unlink(socketPath.c_str());
    }
};

namespace {

// In the user's own runtime folder where there is one; otherwise in the
// temporary folder, named for the user.
std::string socketPathFor(const std::string& name)
{
    if (const char* runtime = std::getenv("XDG_RUNTIME_DIR"); runtime && *runtime)
        return std::string(runtime) + "/" + name + ".sock";
    const char* tmp = std::getenv("TMPDIR");
    std::string dir = tmp && *tmp ? tmp : "/tmp";
    if (!dir.empty() && dir.back() == '/')
        dir.pop_back();
    return dir + "/" + name + "-" + std::to_string(getuid()) + ".sock";
}

bool addressFor(const std::string& path, sockaddr_un& address)
{
    std::memset(&address, 0, sizeof address);
    address.sun_family = AF_UNIX;
    if (path.size() >= sizeof address.sun_path)
        return false;
    std::memcpy(address.sun_path, path.c_str(), path.size() + 1);
    return true;
}

} // namespace

bool SingleInstanceGuard::tryAcquire()
{
    const std::string path = socketPathFor(m_name);
    sockaddr_un address {};
    if (!addressFor(path, address))
        return true;

    // Someone listening: the first copy. Tell it, and give way.
    const int probe = socket(AF_UNIX, SOCK_STREAM, 0);
    if (probe >= 0) {
        if (connect(probe, reinterpret_cast<const sockaddr*>(&address), sizeof address) == 0) {
            const char byte = 1;
            (void)!write(probe, &byte, 1);
            close(probe);
            return false;
        }
        close(probe);
    }

    // Nobody: a socket file left by a copy that crashed is taken over.
    unlink(path.c_str());
    d->listening = socket(AF_UNIX, SOCK_STREAM, 0);
    if (d->listening < 0)
        return true;
    if (bind(d->listening, reinterpret_cast<const sockaddr*>(&address), sizeof address) != 0
        || listen(d->listening, 4) != 0 || pipe(d->wake) != 0) {
        return true;
    }
    d->socketPath = path;

    d->listener = std::thread([this, impl = d.get(), alive = lifetime()] {
        for (;;) {
            pollfd fds[2] = { { impl->listening, POLLIN, 0 }, { impl->wake[0], POLLIN, 0 } };
            if (poll(fds, 2, -1) < 0) {
                if (errno == EINTR)
                    continue;
                return;
            }
            if (fds[1].revents)
                return;
            if (fds[0].revents & POLLIN) {
                const int client = accept(impl->listening, nullptr, nullptr);
                if (client >= 0) {
                    close(client);
                    announce(this, alive);
                }
            }
        }
    });
    return true;
}

#endif

SingleInstanceGuard::SingleInstanceGuard(std::string name)
    : m_name(std::move(name))
    , d(std::make_unique<Impl>())
{
}

SingleInstanceGuard::~SingleInstanceGuard() = default;

} // namespace rog::ui
