#include "modules/thread_pool/signal_controller.h"

#include <signal.h>
#include <atomic>

namespace
{

static_assert(
    std::atomic<bool>::is_always_lock_free,
    "Signal flags must be lock-free");

std::atomic<bool> refreshRequested{false};
std::atomic<bool> stopRequested{false};

void handleSignal(int signalNumber)
{
    if (signalNumber == SIGUSR1)
    {
        refreshRequested.store(
            true, std::memory_order_relaxed);
    }
    else if (signalNumber == SIGINT)
    {
        stopRequested.store(
            true, std::memory_order_relaxed);
    }
}

} // namespace

namespace g9::threadpool
{

bool SignalController::install()
{
    struct sigaction action {};

    action.sa_handler = handleSignal;
    sigemptyset(&action.sa_mask);
    action.sa_flags = SA_RESTART;

    if (sigaction(SIGUSR1, &action, nullptr) == -1)
        return false;

    if (sigaction(SIGINT, &action, nullptr) == -1)
        return false;

    return true;
}

bool SignalController::takeRefreshRequest()
{
    return refreshRequested.exchange(
        false, std::memory_order_relaxed);
}

bool SignalController::shutdownRequested()
{
    return stopRequested.load(
        std::memory_order_relaxed);
}

} // namespace g9::threadpool
