#include "modules/batch/buffer_allocator.h"

#include <iostream>
#include <cstdlib>
#include <thread>
#include <atomic>
#include <vector>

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
    const std::vector<std::size_t> capacities = {
        500, 200, 300, 600
    };

    BufferAllocator firstFit(capacities);
    BufferAllocator bestFit(capacities);

    auto first = firstFit.allocate(
        180, AllocationMode::FirstFit);

    auto best = bestFit.allocate(
        180, AllocationMode::BestFit);

    require(first.has_value(),
            "First Fit allocation failed");

    require(best.has_value(),
            "Best Fit allocation failed");

    require(first->index == 0,
            "First Fit selected wrong block");

    require(best->index == 1,
            "Best Fit selected wrong block");

    require(firstFit.snapshot().unusedBytes == 320,
            "First Fit unused memory incorrect");

    require(bestFit.snapshot().unusedBytes == 20,
            "Best Fit unused memory incorrect");

    std::cout << "PASS: First Fit selected 500-byte block\n";
    std::cout << "PASS: Best Fit selected 200-byte block\n";

    std::cout << "First Fit unused memory: "
              << firstFit.snapshot().unusedBytes
              << " bytes\n";

    std::cout << "Best Fit unused memory: "
              << bestFit.snapshot().unusedBytes
              << " bytes\n";

    first->data[0] = 42;
    first->data[179] = 99;

    require(first->data[0] == 42 &&
            first->data[179] == 99,
            "Buffer memory access failed");

    std::cout << "PASS: Actual memory read/write\n";

    require(firstFit.release(*first),
            "Buffer release failed");

    require(!firstFit.release(*first),
            "Double release accepted");

    auto reused = firstFit.allocate(
        180, AllocationMode::FirstFit);

    require(reused.has_value(),
            "Buffer reuse failed");

    require(reused->index == first->index,
            "Released buffer not reused");

    require(!firstFit.release(*first),
            "Stale lease accepted");

    require(firstFit.release(*reused),
            "Reused buffer release failed");

    require(bestFit.release(*best),
            "Best Fit release failed");

    std::cout << "PASS: Buffer reuse and safe release\n";

    require(!firstFit.allocate(
                1000, AllocationMode::FirstFit),
            "Oversized allocation accepted");

    require(!firstFit.allocate(
                0, AllocationMode::BestFit),
            "Zero allocation accepted");

    std::cout << "PASS: Invalid allocations rejected\n";

    BufferAllocator concurrent(
        {1024, 1024, 1024, 1024});

    std::atomic<int> successful{0};

    std::vector<std::thread> workers;

    for (int i = 0; i < 4; ++i)
    {
        workers.emplace_back([&, i]()
        {
            for (int j = 0; j < 100; ++j)
            {
                auto lease = concurrent.allocate(
                    512, AllocationMode::BestFit);

                require(lease.has_value(),
                        "Concurrent allocation failed");

                lease->data[0] =
                    static_cast<unsigned char>(i);

                require(
                    lease->data[0] ==
                    static_cast<unsigned char>(i),
                    "Concurrent memory corruption");

                require(concurrent.release(*lease),
                        "Concurrent release failed");

                ++successful;
            }
        });
    }

    for (auto &worker : workers)
        worker.join();

    require(successful.load() == 400,
            "Concurrent request count incorrect");

    const auto final = concurrent.snapshot();

    require(final.usedBuffers == 0,
            "Buffers still allocated");

    require(final.freeCapacity == 4096,
            "Free capacity incorrect");

    require(final.successfulAllocations == 400,
            "Allocation statistics incorrect");

    std::cout << "PASS: 400 concurrent allocation requests\n";
    std::cout << "PASS: All buffers released safely\n";
    std::cout << "ALL BUFFER ALLOCATOR TESTS PASSED\n";

    return 0;
}
