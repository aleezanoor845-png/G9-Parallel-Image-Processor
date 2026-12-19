#include "modules/batch/batch_signals.h"

#include <signal.h>
#include <unistd.h>

#include <iostream>
#include <cstdlib>
#include <chrono>
#include <thread>

using namespace g9::batch;

void require(bool condition, const char *message)
{
    if (!condition)
    {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

int main()
{
    require(BatchSignals::install(),
            "Signal installation failed");

    BatchSignals::reset();

    require(!BatchSignals::timeoutRequested(),
            "Unexpected initial timeout");

    std::cout << "PASS: Signal handlers installed\n";

    BatchSignals::armTimeout(1);

    auto start =
        std::chrono::steady_clock::now();

    auto deadline =
        start + std::chrono::seconds(3);

    while (!BatchSignals::timeoutRequested() &&
           std::chrono::steady_clock::now() < deadline)
    {
        std::this_thread::sleep_for(
            std::chrono::milliseconds(10));
    }

    require(BatchSignals::timeoutRequested(),
            "SIGALRM was not received");

    double elapsed =
        std::chrono::duration<double>(
            std::chrono::steady_clock::now()
            - start).count();

    std::cout << "PASS: Real SIGALRM received\n";

    std::cout << "Timeout response: "
              << elapsed << " seconds\n";

    BatchSignals::reset();

    require(!BatchSignals::timeoutRequested(),
            "Timeout flag reset failed");

    std::cout << "PASS: Timeout flag reset\n";

    BatchSignals::armTimeout(1);

    BatchSignals::cancelTimeout();

    std::this_thread::sleep_for(
        std::chrono::milliseconds(1200));

    require(!BatchSignals::timeoutRequested(),
            "Cancelled alarm still triggered");

    std::cout << "PASS: Alarm cancellation\n";

    require(kill(getpid(), SIGINT) == 0,
            "SIGINT delivery failed");

    require(BatchSignals::shutdownRequested(),
            "SIGINT not handled");

    std::cout << "PASS: SIGINT shutdown request\n";

    BatchSignals::reset();

    require(!BatchSignals::shutdownRequested(),
            "Shutdown flag reset failed");

    std::cout << "PASS: Shutdown flag reset\n";

    std::cout << "ALL BATCH SIGNAL TESTS PASSED\n";

    return 0;
}
