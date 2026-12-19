#include "modules/batch/buffer_allocator.h"

#include <chrono>
#include <fstream>
#include <iostream>
#include <vector>
#include <cstdlib>
#include <algorithm>

using namespace g9::batch;

using Clock = std::chrono::steady_clock;

constexpr std::size_t KB = 1024;

struct Metrics
{
    double allocationMicroseconds = 0;
    double unusedBytes = 0;
};

Metrics runBenchmark(
    int requests,
    AllocationMode mode)
{
    BufferAllocator allocator({
        8192 * KB,
        2048 * KB,
        4096 * KB,
        6144 * KB
    });

    const std::vector<std::size_t> sizes = {
        256 * KB,
        1536 * KB,
        512 * KB,
        3072 * KB,
        1024 * KB,
        4096 * KB,
        768 * KB,
        2048 * KB
    };

    std::vector<BufferLease> active;

    active.reserve(2);

    Metrics metrics;

    for (int i = 0; i < requests; ++i)
    {
        if (active.size() == 2)
        {
            if (!allocator.release(active.front()))
            {
                std::cerr << "Release failed\n";
                std::exit(1);
            }

            active.erase(active.begin());
        }

        std::size_t bytes =
            sizes[i % sizes.size()];

        auto start = Clock::now();

        auto lease =
            allocator.allocate(bytes, mode);

        auto end = Clock::now();

        metrics.allocationMicroseconds +=
            std::chrono::duration<
                double, std::micro>(
                    end - start).count();

        if (!lease)
        {
            std::cerr << "Allocation failed\n";
            std::exit(1);
        }

        metrics.unusedBytes +=
            lease->capacity - lease->requested;

        lease->data[0] =
            static_cast<unsigned char>(i % 256);

        lease->data[bytes - 1] =
            static_cast<unsigned char>(i % 256);

        active.push_back(*lease);
    }

    for (const auto &lease : active)
    {
        if (!allocator.release(lease))
        {
            std::cerr << "Final release failed\n";
            std::exit(1);
        }
    }

    auto snapshot = allocator.snapshot();

    if (snapshot.usedBuffers != 0 ||
        snapshot.successfulAllocations !=
            static_cast<std::size_t>(requests))
    {
        std::cerr << "Memory verification failed\n";
        std::exit(1);
    }

    return metrics;
}

int main()
{
    const std::vector<int> requestCounts = {
        100, 500, 1000, 5000, 10000
    };

    constexpr int repetitions = 5;

    std::ofstream csv(
        "results/buffer_allocator_benchmark.csv");

    if (!csv)
    {
        std::cerr << "Cannot create CSV file\n";
        return 1;
    }

    csv << "requests,"
        << "first_fit_microseconds,"
        << "best_fit_microseconds,"
        << "first_fit_unused_bytes,"
        << "best_fit_unused_bytes\n";

    std::cout
        << "FIRST FIT VS BEST FIT BENCHMARK\n";

    std::cout
        << "5 repetitions per algorithm\n";

    std::cout
        << "Identical allocation request sequence\n\n";

    for (int requests : requestCounts)
    {
        Metrics first;
        Metrics best;

        for (int r = 0; r < repetitions; ++r)
        {
            Metrics f;
            Metrics b;

            if (r % 2 == 0)
            {
                f = runBenchmark(
                    requests,
                    AllocationMode::FirstFit);

                b = runBenchmark(
                    requests,
                    AllocationMode::BestFit);
            }
            else
            {
                b = runBenchmark(
                    requests,
                    AllocationMode::BestFit);

                f = runBenchmark(
                    requests,
                    AllocationMode::FirstFit);
            }

            first.allocationMicroseconds +=
                f.allocationMicroseconds;

            first.unusedBytes += f.unusedBytes;

            best.allocationMicroseconds +=
                b.allocationMicroseconds;

            best.unusedBytes += b.unusedBytes;
        }

        first.allocationMicroseconds /= repetitions;
        first.unusedBytes /= repetitions;

        best.allocationMicroseconds /= repetitions;
        best.unusedBytes /= repetitions;

        csv << requests << ','
            << first.allocationMicroseconds << ','
            << best.allocationMicroseconds << ','
            << first.unusedBytes << ','
            << best.unusedBytes << '\n';

        std::cout << "Requests: "
                  << requests << '\n';

        std::cout << "  First Fit time: "
                  << first.allocationMicroseconds
                  << " us\n";

        std::cout << "  Best Fit time: "
                  << best.allocationMicroseconds
                  << " us\n";

        std::cout << "  First Fit unused: "
                  << first.unusedBytes / requests / KB
                  << " KB/request\n";

        std::cout << "  Best Fit unused: "
                  << best.unusedBytes / requests / KB
                  << " KB/request\n\n";
    }

    csv.close();

    std::cout
        << "PASS: All allocation requests completed\n";

    std::cout
        << "PASS: All reusable buffers released\n";

    std::cout
        << "CSV saved: results/buffer_allocator_benchmark.csv\n";

    return 0;
}
