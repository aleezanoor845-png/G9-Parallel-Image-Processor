#include "modules/thread_pool/thread_pool.h"
#include "modules/thread_pool/signal_controller.h"

#include <signal.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <thread>
#include <vector>

using namespace g9::threadpool;

int failures = 0;

void check(bool condition, const char *message)
{
    std::printf("[%s] %s\n",
                condition ? "PASS" : "FAIL",
                message);

    if (!condition)
        ++failures;
}

int main()
{
    std::puts("THREAD POOL SIGNAL TESTS");
    std::puts("------------------------");

    check(SignalController::install(),
          "Signal handlers installed");

    if (failures != 0)
        return 1;

    ThreadPool pool(4, 8);

    check(pool.start(), "Thread pool started");

    if (failures != 0)
        return 1;

    std::atomic<int> completed{0};

    std::vector<Task> tasks;

    for (int i = 0; i < 8; ++i)
    {
        tasks.push_back([&completed]()
        {
            std::this_thread::sleep_for(
                std::chrono::milliseconds(200));

            ++completed;
        });
    }

    std::atomic<bool> batchAccepted{false};

    std::thread producer([&]()
    {
        batchAccepted.store(
            pool.runBatch(
                std::move(tasks),
                SchedulingMode::Dynamic));
    });

    // Wait until all eight tasks are queued or running.
    const auto deadline =
        std::chrono::steady_clock::now()
        + std::chrono::seconds(3);

    while (pool.queuedCount() < 4 &&
           completed.load() == 0 &&
           std::chrono::steady_clock::now() < deadline)
    {
        std::this_thread::sleep_for(
            std::chrono::milliseconds(5));
    }

    check(kill(getpid(), SIGUSR1) == 0,
          "SIGUSR1 sent");

    bool refresh = false;

    for (int i = 0; i < 100 && !refresh; ++i)
    {
        refresh = SignalController::takeRefreshRequest();

        if (!refresh)
            std::this_thread::sleep_for(
                std::chrono::milliseconds(5));
    }

    check(refresh, "SIGUSR1 refresh received");

    std::printf("Queued tasks: %zu\n",
                pool.queuedCount());

    std::printf("Completed tasks: %zu\n",
                pool.completedCount());

    check(!SignalController::takeRefreshRequest(),
          "Refresh flag consumed");

    check(kill(getpid(), SIGINT) == 0,
          "SIGINT sent");

    for (int i = 0;
         i < 100 &&
         !SignalController::shutdownRequested();
         ++i)
    {
        std::this_thread::sleep_for(
            std::chrono::milliseconds(5));
    }

    check(SignalController::shutdownRequested(),
          "SIGINT shutdown request received");

    pool.stopAccepting();

    producer.join();

    check(batchAccepted.load(),
          "Original batch accepted");

    check(completed.load() == 8,
          "Existing tasks completed safely");

    std::vector<Task> rejectedTasks;

    rejectedTasks.push_back([](){});

    check(!pool.runBatch(
              std::move(rejectedTasks),
              SchedulingMode::Dynamic),
          "New tasks rejected after SIGINT");

    pool.shutdown();

    std::puts("Worker threads joined");

    std::printf("Final completed tasks: %d\n",
                completed.load());

    if (failures == 0)
    {
        std::puts("ALL SIGNAL TESTS PASSED");
        return 0;
    }

    std::printf("%d CHECK(S) FAILED\n", failures);

    return 1;
}
