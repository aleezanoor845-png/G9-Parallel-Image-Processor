#include "batch_signals.h"

#include <signal.h>
#include <unistd.h>

namespace g9::batch
{

static_assert(
    std::atomic<bool>::is_always_lock_free,
    "Signal flags must be lock-free");

std::atomic<bool> BatchSignals::timeout_{false};

std::atomic<bool> BatchSignals::shutdown_{false};

void BatchSignals::handleSignal(int signal)
{
    if (signal == SIGALRM)
    {
        timeout_.store(true);
    }
    else if (signal == SIGINT)
    {
        shutdown_.store(true);
    }
}

bool BatchSignals::install(bool handleInterrupt)
{
    struct sigaction action {};

    action.sa_handler = handleSignal;

    sigemptyset(&action.sa_mask);

    action.sa_flags = SA_RESTART;

    if (sigaction(SIGALRM, &action, nullptr) != 0)
        return false;

    if (handleInterrupt)
    {
        if (sigaction(SIGINT, &action, nullptr) != 0)
            return false;
    }

    return true;
}

void BatchSignals::armTimeout(unsigned int seconds)
{
    timeout_.store(false);

    alarm(seconds);
}

void BatchSignals::cancelTimeout()
{
    alarm(0);
}

bool BatchSignals::timeoutRequested()
{
    return timeout_.load();
}

bool BatchSignals::shutdownRequested()
{
    return shutdown_.load();
}

void BatchSignals::reset()
{
    cancelTimeout();

    timeout_.store(false);

    shutdown_.store(false);
}

} // namespace g9::batch
