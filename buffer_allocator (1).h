#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>
#include <mutex>
#include <optional>

namespace g9::batch
{

enum class AllocationMode
{
    FirstFit,
    BestFit
};

struct BufferLease
{
    std::size_t index = 0;
    std::size_t capacity = 0;
    std::size_t requested = 0;
    std::uint64_t generation = 0;
    unsigned char *data = nullptr;
};

struct BufferSnapshot
{
    std::size_t totalBuffers = 0;
    std::size_t usedBuffers = 0;
    std::size_t totalCapacity = 0;
    std::size_t reservedCapacity = 0;
    std::size_t requestedBytes = 0;
    std::size_t unusedBytes = 0;
    std::size_t freeCapacity = 0;
    std::size_t successfulAllocations = 0;
    std::size_t failedAllocations = 0;
};

class BufferAllocator
{
public:
    explicit BufferAllocator(
        const std::vector<std::size_t> &capacities);

    BufferAllocator(const BufferAllocator &) = delete;

    BufferAllocator &operator=(
        const BufferAllocator &) = delete;

    std::optional<BufferLease> allocate(
        std::size_t bytes,
        AllocationMode mode);

    bool release(const BufferLease &lease);

    BufferSnapshot snapshot() const;

private:
    struct Block
    {
        std::vector<unsigned char> storage;
        bool used = false;
        std::size_t requested = 0;
        std::uint64_t generation = 0;
    };

    mutable std::mutex mutex_;

    std::vector<Block> blocks_;

    std::size_t successfulAllocations_ = 0;
    std::size_t failedAllocations_ = 0;
};

} // namespace g9::batch
