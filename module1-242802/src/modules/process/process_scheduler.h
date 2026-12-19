#pragma once

#include "common/ipc_protocol.h"
#include "modules/group_control/execution_control.h"
#include "modules/process/process_job_runner.h"

#include <QString>
#include <vector>
#include <cstddef>
#include <cstdint>
#include <pthread.h>
#include <atomic>
#include <map>

namespace g9::process
{

enum class SchedulingMode
{
    FCFS,
    SJF
};

struct ScheduledJob
{
    ipc::JobDescriptor job;
    std::uint64_t estimatedCost = 0;
};

struct ProcessJobResult
{
    QString jobId;
    QString outputPath;
    ExecutionResult execution;
    std::size_t dispatchOrder = 0;
    double completionSeconds = 0.0;
};

struct ProcessBatchReport
{
    std::vector<ProcessJobResult> results;
    std::vector<QString> dispatchOrder;

    std::size_t succeeded = 0;
    std::size_t failed = 0;
    std::size_t peakActiveWorkers = 0;

    double totalSeconds = 0.0;
    double totalCompletionSeconds = 0.0;

    QString error;
};

struct ProcessSnapshot
{
    std::size_t queued = 0;
    std::size_t active = 0;
    std::size_t completed = 0;
    std::size_t failed = 0;
    std::size_t childNotifications = 0;
};

std::uint64_t estimateJobCost(
    const ipc::JobDescriptor &job);

std::vector<ScheduledJob> orderJobs(
    const std::vector<ipc::JobDescriptor> &jobs,
    SchedulingMode mode);

class ProcessScheduler
{
public:
    explicit ProcessScheduler(
        QString workerExecutable,
        std::size_t maxWorkers = 4,
        pid_t processGroupId = 0,
        group::ExecutionControl *control = nullptr);

    ProcessBatchReport runBatch(
        const std::vector<ipc::JobDescriptor> &jobs,
        SchedulingMode mode);

    ProcessSnapshot snapshot() const;

    std::vector<ProcessJobResult> activeResults() const;

    void requestStop();

    std::vector<ProcessJobResult> completedResults() const;

private:
    QString workerExecutable_;
    std::size_t maxWorkers_;
    pid_t processGroupId_ = 0;
    group::ExecutionControl *control_ = nullptr;

    mutable pthread_mutex_t mutex_ =
        PTHREAD_MUTEX_INITIALIZER;

    ProcessSnapshot snapshot_;

    std::map<std::size_t, ProcessJobResult> activeResults_;

    std::atomic<bool> stopRequested_{false};

    std::vector<ProcessJobResult> completedResults_;

public:
    ~ProcessScheduler();

    ProcessScheduler(const ProcessScheduler &) = delete;

    ProcessScheduler &operator=(
        const ProcessScheduler &) = delete;
};

} // namespace g9::process
