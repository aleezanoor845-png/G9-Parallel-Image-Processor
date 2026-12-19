#include "modules/thread_pool/image_batch_runner.h"

#include <chrono>
#include <utility>

#include "common/image_processing.h"

namespace g9::threadpool
{

namespace
{
using Clock = std::chrono::steady_clock;

double secondsSince(Clock::time_point start)
{
    return std::chrono::duration<double>(
        Clock::now() - start).count();
}

// Process one image job in its own result slot.
void processOne(const g9::ipc::JobDescriptor &job,
                ImageTaskResult *result)
{
    namespace ip = g9::image_processing;

    const auto start = Clock::now();

    result->jobId = job.jobId;
    result->outputPath = job.outputPath;

    QString error;

    if (!g9::ipc::validateJobDescriptor(job, &error))
    {
        result->error = QStringLiteral("invalid job: ") + error;
        result->seconds = secondsSince(start);
        return;
    }

    ip::ImageResult loaded = ip::loadImage(job.inputPath);

    if (!loaded.ok())
    {
        result->error = loaded.error;
        result->seconds = secondsSince(start);
        return;
    }

    ip::ImageResult processed;

    switch (job.operation)
    {
    case g9::ipc::ImageOperation::Grayscale:
        processed = ip::grayscale(loaded.image);
        break;

    case g9::ipc::ImageOperation::Brightness:
        processed = ip::adjustBrightness(
            loaded.image, job.parameter);
        break;

    case g9::ipc::ImageOperation::Blur:
        processed = ip::boxBlur(
            loaded.image, job.parameter);
        break;
    }

    if (!processed.ok())
    {
        result->error = processed.error;
        result->seconds = secondsSince(start);
        return;
    }

    if (!ip::saveImage(
            processed.image, job.outputPath, &error))
    {
        result->error = error;
        result->seconds = secondsSince(start);
        return;
    }

    result->ok = true;
    result->seconds = secondsSince(start);
}

} // namespace

BatchReport runImageJobs(
    ThreadPool &pool,
    const std::vector<g9::ipc::JobDescriptor> &jobs,
    SchedulingMode mode)
{
    BatchReport report;
    report.results.resize(jobs.size());

    std::vector<Task> tasks;
    tasks.reserve(jobs.size());

    for (std::size_t i = 0; i < jobs.size(); ++i)
    {
        const g9::ipc::JobDescriptor *job = &jobs[i];

        ImageTaskResult *slot = &report.results[i];

        tasks.push_back([job, slot]
        {
            processOne(*job, slot);
        });
    }

    const auto start = Clock::now();

    report.accepted = pool.runBatch(
        std::move(tasks), mode);

    report.totalSeconds = secondsSince(start);

    for (const auto &r : report.results)
    {
        if (r.ok)
        {
            ++report.succeeded;
        }
        else
        {
            ++report.failed;
        }
    }

    return report;
}

} // namespace g9::threadpool
