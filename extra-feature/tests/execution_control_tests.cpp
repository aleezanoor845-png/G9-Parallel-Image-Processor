#include "modules/group_control/execution_control.h"

#include <iostream>
#include <thread>
#include <vector>
#include <atomic>
#include <chrono>

using namespace g9::group;
using namespace std::chrono_literals;

int main()
{
    ExecutionControl control;

    std::atomic<int> entered{0};
    std::atomic<int> completed{0};
    std::atomic<int> cancelled{0};

    bool passed = true;

    auto check = [&](bool condition, const char *message)
    {
        std::cout << (condition ? "PASS: " : "FAIL: ")
                  << message << std::endl;

        if (!condition)
            passed = false;
    };

    check(control.state() == ExecutionState::Running,
          "Initial state is Running");

    check(control.pause(),
          "Shared execution paused");

    std::vector<std::thread> workers;

    for (int i = 0; i < 4; ++i)
    {
        workers.emplace_back([&]()
        {
            ++entered;

            if (control.waitUntilRunnable())
                ++completed;
        });
    }

    for (int i = 0; i < 200 && entered.load() < 4; ++i)
        std::this_thread::sleep_for(5ms);

    std::this_thread::sleep_for(100ms);

    check(entered.load() == 4,
          "Four concurrent threads reached control gate");

    check(completed.load() == 0,
          "Paused threads cannot continue");

    check(control.resume(),
          "Shared execution resumed");

    for (auto &worker : workers)
        worker.join();

    check(completed.load() == 4,
          "All four threads resumed successfully");

    workers.clear();
    entered.store(0);

    check(control.pause(),
          "Execution paused again");

    for (int i = 0; i < 4; ++i)
    {
        workers.emplace_back([&]()
        {
            ++entered;

            if (!control.waitUntilRunnable())
                ++cancelled;
        });
    }

    for (int i = 0; i < 200 && entered.load() < 4; ++i)
        std::this_thread::sleep_for(5ms);

    std::this_thread::sleep_for(100ms);

    check(entered.load() == 4,
          "Four threads reached cancellation gate");

    check(cancelled.load() == 0,
          "Threads waiting before cancellation");

    control.cancel();

    for (auto &worker : workers)
        worker.join();

    check(cancelled.load() == 4,
          "Cancellation released all waiting threads");

    check(control.isCancelled(),
          "Final state is Cancelled");

    check(!control.resume(),
          "Cancelled execution cannot resume");

    check(!control.waitUntilRunnable(),
          "New work rejected after cancellation");

    if (passed)
        std::cout << "\nALL EXECUTION CONTROL TESTS PASSED\n";

    return passed ? 0 : 1;
}
