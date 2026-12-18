#include "process_signals.h"

#include <signal.h>

namespace g9::process
{

static_assert(
    std::atomic<bool>::is_always_lock_free,
    "Signal flags must be lock-free");

std::atomic<bool>
    ProcessSignals::childNotification_{false};

std::atomic<bool>
    ProcessSignals::shutdownRequested_{false};

void ProcessSignals::handleSignal(
    int signalNumber)
{
    if (signalNumber == SIGCHLD)
    {
        childNotification_.store(
            true,
            std::memory_order_relaxed);
    }

    if (signalNumber == SIGINT)
    {
        shutdownRequested_.store(
            true,
            std::memory_order_relaxed);
    }
}

bool ProcessSignals::install(bool handleInterrupt)
{
    struct sigaction childAction {};

    childAction.sa_handler = handleSignal;

    sigemptyset(&childAction.sa_mask);

    childAction.sa_flags =
        SA_RESTART | SA_NOCLDSTOP;

    if (sigaction(
            SIGCHLD,
            &childAction,
            nullptr) != 0)
    {
        return false;
    }

    if (!handleInterrupt)
        return true;

    struct sigaction interruptAction {};

    interruptAction.sa_handler = handleSignal;

    sigemptyset(&interruptAction.sa_mask);

    interruptAction.sa_flags = SA_RESTART;

    if (sigaction(
            SIGINT,
            &interruptAction,
            nullptr) != 0)
    {
        return false;
    }

    return true;
}

bool ProcessSignals::takeChildNotification()
{
    return childNotification_.exchange(
        false,
        std::memory_order_relaxed);
}

bool ProcessSignals::shutdownRequested()
{
    return shutdownRequested_.load(
        std::memory_order_relaxed);
}

void ProcessSignals::reset()
{
    childNotification_.store(
        false,
        std::memory_order_relaxed);

    shutdownRequested_.store(
        false,
        std::memory_order_relaxed);
}

} // namespace g9::process
