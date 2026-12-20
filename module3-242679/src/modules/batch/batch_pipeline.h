#pragma once

#include "buffer_allocator.h"
#include "common/ipc_protocol.h"
#include "modules/group_control/execution_control.h"

#include <atomic>
#include <vector>
#include <mutex>
#include <QString>

namespace g9::batch
{

struct BatchJobResult
{
    QString jobId;
    QString outputPath;
    QString error;

    bool success = false;

    bool verified = false;
    bool verificationReaped = false;

    qint64 verificationPid = -1;

    QString checksum;

    std::size_t requestedBytes = 0;
    std::size_t allocatedBytes = 0;
    std::size_t unusedBytes = 0;

    double allocationMicroseconds = 0;
};

struct BatchReport
{
    std::vector<BatchJobResult> results;

    std::size_t succeeded = 0;
    std::size_t failed = 0;

    std::size_t totalUnusedBytes = 0;
    std::size_t peakUsedBuffers = 0;

    double allocationMicroseconds = 0;
    double totalSeconds = 0;

    std::size_t verifiedImages = 0;

    bool timedOut = false;
    bool stopped = false;

    QString error;
};

struct BatchSnapshot
{
    std::size_t total = 0;
    std::size_t prepared = 0;
    std::size_t completed = 0;
    std::size_t failed = 0;

    BufferSnapshot memory;
};

class BatchPipeline
{
public:
    explicit BatchPipeline(group::ExecutionControl *control = nullptr);

    BatchReport runBatch(
        const std::vector<ipc::JobDescriptor> &jobs,
        AllocationMode mode,
        const QString &helperExecutable = QString(),
        unsigned int timeoutSeconds = 0);

    void requestStop();

    BatchSnapshot snapshot() const;

private:
    group::ExecutionControl *control_ = nullptr;

    BufferAllocator allocator_;

    mutable std::mutex mutex_;
    BatchSnapshot snapshot_;

    std::atomic<bool> stopRequested_{false};
    std::atomic<bool> running_{false};
};

} // namespace g9::batch
