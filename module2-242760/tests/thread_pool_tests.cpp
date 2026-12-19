#include "modules/thread_pool/thread_pool.h"

#include <atomic>
#include <chrono>
#include <cstdio>
#include <memory>
#include <string>
#include <thread>
#include <vector>

using namespace g9::threadpool;

namespace
{
int failures = 0;

void check(bool condition, const char *what)
{
    std::printf("  [%s] %s\n", condition ? "PASS" : "FAIL", what);
    if (!condition)
    {
        ++failures;
    }
}

// Runs `count` tasks, each increments its own slot. Returns true if every task ran exactly once.
bool runExactlyOnce(ThreadPool &pool, std::size_t count, SchedulingMode mode)
{
    std::vector<std::atomic<int>> hits(count);
    for (auto &h : hits)
    {
        h = 0;
    }
    std::vector<Task> tasks;
    for (std::size_t i = 0; i < count; ++i)
    {
        tasks.push_back([&hits, i] {
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
            hits[i]++;
        });
    }
    if (!pool.runBatch(std::move(tasks), mode))
    {
        return false;
    }
    for (auto &h : hits)
    {
        if (h.load() != 1)
        {
            return false;
        }
    }
    return true;
}

double secondsFor(ThreadPool &pool, SchedulingMode mode)
{
    // Uneven workload: the first quarter of the tasks is slow, the rest is fast.
    std::vector<Task> tasks;
    for (int i = 0; i < 40; ++i)
    {
        const int ms = (i < 10) ? 30 : 3;
        tasks.push_back([ms] { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); });
    }
    const auto start = std::chrono::steady_clock::now();
    pool.runBatch(std::move(tasks), mode);
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}
} // namespace

int main()
{
    std::puts("Thread pool tests");

    {
        std::puts("Test 1: dynamic mode, more tasks than workers, exactly once");
        ThreadPool pool(4, 3);
        std::string error;
        check(pool.start(&error), "pool starts");
        check(runExactlyOnce(pool, 37, SchedulingMode::Dynamic), "all 37 tasks ran exactly once");
        check(pool.completedCount() == 37, "completed counter is 37");
        pool.shutdown();
    }

    {
        std::puts("Test 2: static mode, uneven last chunk, exactly once");
        ThreadPool pool(4, 3);
        check(pool.start(), "pool starts");
        check(runExactlyOnce(pool, 23, SchedulingMode::Static), "all 23 tasks ran exactly once");
        check(pool.completedCount() == 23, "completed counter is 23");
        pool.shutdown();
    }

    {
        std::puts("Test 3: pool is reusable (same threads, several batches, both modes)");
        ThreadPool pool(3, 2);
        check(pool.start(), "pool starts");
        bool ok = true;
        ok = ok && runExactlyOnce(pool, 10, SchedulingMode::Dynamic);
        ok = ok && runExactlyOnce(pool, 10, SchedulingMode::Static);
        ok = ok && runExactlyOnce(pool, 10, SchedulingMode::Dynamic);
        check(ok, "three batches ran correctly");
        check(pool.completedCount() == 30, "completed counter is 30");
        pool.shutdown();
    }

    {
        std::puts("Test 4: after stopAccepting() new work is refused");
        ThreadPool pool(2, 2);
        check(pool.start(), "pool starts");
        pool.stopAccepting();
        std::vector<Task> tasks;
        tasks.push_back([] {});
        check(!pool.runBatch(std::move(tasks), SchedulingMode::Dynamic), "batch rejected");
        pool.shutdown();
        pool.shutdown();
        check(true, "shutdown twice is safe");
    }

    {
        std::puts("Test 5: a throwing task does not kill the pool");
        ThreadPool pool(2, 2);
        check(pool.start(), "pool starts");
        std::vector<Task> tasks;
        tasks.push_back([] { throw 1; });
        check(pool.runBatch(std::move(tasks), SchedulingMode::Dynamic), "bad task handled");
        check(runExactlyOnce(pool, 6, SchedulingMode::Dynamic), "pool still works afterwards");
        pool.shutdown();
    }

    {
        std::puts("Info: timing on an uneven workload (not a pass/fail check)");
        ThreadPool pool(4, 8);
        pool.start();
        const double dynamicSeconds = secondsFor(pool, SchedulingMode::Dynamic);
        const double staticSeconds = secondsFor(pool, SchedulingMode::Static);
        std::printf("  dynamic: %.3f s   static: %.3f s\n", dynamicSeconds, staticSeconds);
        pool.shutdown();
    }

    if (failures == 0)
    {
        std::puts("ALL THREAD POOL TESTS PASSED");
        return 0;
    }
    std::printf("%d CHECK(S) FAILED\n", failures);
    return 1;
}
