#pragma once

#include <atomic>

namespace g9::batch
{

class BatchSignals
{
public:
    static bool install(
        bool handleInterrupt = true);

    static void armTimeout(
        unsigned int seconds);

    static void cancelTimeout();

    static bool timeoutRequested();

    static bool shutdownRequested();

    static void reset();

private:
    static void handleSignal(int signal);

    static std::atomic<bool> timeout_;
    static std::atomic<bool> shutdown_;
};

} // namespace g9::batch
