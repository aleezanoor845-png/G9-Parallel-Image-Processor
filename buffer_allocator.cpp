#include "buffer_allocator.h"

#include <limits>
#include <utility>

namespace g9::batch
{

BufferAllocator::BufferAllocator(
    const std::vector<std::size_t> &capacities)
{
    blocks_.reserve(capacities.size());

    for (std::size_t capacity : capacities)
    {
        if (capacity == 0)
            continue;

        Block block;
        block.storage.resize(capacity);

        blocks_.push_back(std::move(block));
    }
}

std::optional<BufferLease>
BufferAllocator::allocate(
    std::size_t bytes,
    AllocationMode mode)
{
    std::lock_guard<std::mutex> lock(mutex_);

    if (bytes == 0)
    {
        ++failedAllocations_;
        return std::nullopt;
    }

    std::size_t selected = blocks_.size();

    std::size_t smallestWaste =
        std::numeric_limits<std::size_t>::max();

    for (std::size_t i = 0; i < blocks_.size(); ++i)
    {
        auto &block = blocks_[i];

        if (block.used || block.storage.size() < bytes)
            continue;

        if (mode == AllocationMode::FirstFit)
        {
            selected = i;
            break;
        }

        const std::size_t waste =
            block.storage.size() - bytes;

        if (waste < smallestWaste)
        {
            smallestWaste = waste;
            selected = i;
        }
    }

    if (selected == blocks_.size())
    {
        ++failedAllocations_;
        return std::nullopt;
    }

    auto &block = blocks_[selected];

    block.used = true;
    block.requested = bytes;
    ++block.generation;

    ++successfulAllocations_;

    BufferLease lease;

    lease.index = selected;
    lease.capacity = block.storage.size();
    lease.requested = bytes;
    lease.generation = block.generation;
    lease.data = block.storage.data();

    return lease;
}

bool BufferAllocator::release(
    const BufferLease &lease)
{
    std::lock_guard<std::mutex> lock(mutex_);

    if (lease.index >= blocks_.size())
        return false;

    auto &block = blocks_[lease.index];

    if (!block.used ||
        block.generation != lease.generation ||
        block.storage.data() != lease.data)
    {
        return false;
    }

    block.used = false;
    block.requested = 0;

    return true;
}

BufferSnapshot BufferAllocator::snapshot() const
{
    std::lock_guard<std::mutex> lock(mutex_);

    BufferSnapshot result;

    result.totalBuffers = blocks_.size();

    result.successfulAllocations =
        successfulAllocations_;

    result.failedAllocations =
        failedAllocations_;

    for (const auto &block : blocks_)
    {
        const auto capacity = block.storage.size();

        result.totalCapacity += capacity;

        if (block.used)
        {
            ++result.usedBuffers;

            result.reservedCapacity += capacity;

            result.requestedBytes += block.requested;

            result.unusedBytes +=
                capacity - block.requested;
        }
        else
        {
            result.freeCapacity += capacity;
        }
    }

    return result;
}

} // namespace g9::batch
