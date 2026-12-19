#pragma once

#include <QString>

#include <vector>

#include "common/ipc_protocol.h"
#include "modules/thread_pool/thread_pool.h"

namespace g9::threadpool
{

struct ImageTaskResult
{
    QString jobId;
    QString outputPath;
    bool ok = false;
    QString error;
    double seconds = 0.0;
};

struct BatchReport
{
    std::vector<ImageTaskResult> results;
    double totalSeconds = 0.0;
    std::size_t succeeded = 0;
    std::size_t failed = 0;
    bool accepted = true;
};

BatchReport runImageJobs(
    ThreadPool &pool,
    const std::vector<g9::ipc::JobDescriptor> &jobs,
    SchedulingMode mode);

} // namespace g9::threadpool
