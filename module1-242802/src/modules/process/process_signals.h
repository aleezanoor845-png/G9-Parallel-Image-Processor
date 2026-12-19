#pragma once

#include <atomic>

namespace g9::process
{

class ProcessSignals
{
public:
    static bool install(bool handleInterrupt = true);

    static bool takeChildNotification();

    static bool shutdownRequested();

    static void reset();

private:
    static std::atomic<bool> childNotification_;

    static std::atomic<bool> shutdownRequested_;

    static void handleSignal(int signalNumber);
};

} // namespace g9::process
