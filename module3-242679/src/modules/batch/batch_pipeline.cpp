#include "batch_pipeline.h"
#include "batch_ipc_runner.h"
#include "batch_signals.h"
#include "common/image_processing.h"

#include <QImage>

#include <pthread.h>
#include <semaphore.h>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <deque>
#include <functional>
#include <condition_variable>
#include <algorithm>
#include <thread>

namespace g9::batch
{

namespace
{

constexpr std::size_t MB = 1024 * 1024;

using Clock = std::chrono::steady_clock;

struct PreparedImage
{
    BatchJobResult result;
    ipc::JobDescriptor job;

    std::optional<BufferLease> lease;

    int width = 0;
    int height = 0;
};

void *threadEntry(void *argument)
{
    auto *function =
        static_cast<std::function<void()> *>(argument);

    (*function)();

    return nullptr;
}

bool waitSemaphore(sem_t &semaphore)
{
    int result;

    do
    {
        result = sem_wait(&semaphore);
    }
    while (result == -1 && errno == EINTR);

    return result == 0;
}

}

BatchPipeline::BatchPipeline(group::ExecutionControl *control)
    : control_(control),
      allocator_({
        8 * MB,
        2 * MB,
        4 * MB,
        6 * MB
    })
{
}

void BatchPipeline::requestStop()
{
    stopRequested_.store(true);

    if (control_)
        control_->cancel();
}

BatchSnapshot BatchPipeline::snapshot() const
{
    std::lock_guard<std::mutex> lock(mutex_);

    auto result = snapshot_;

    result.memory = allocator_.snapshot();

    return result;
}

BatchReport BatchPipeline::runBatch(
    const std::vector<ipc::JobDescriptor> &jobs,
    AllocationMode mode,
    const QString &helperExecutable,
    unsigned int timeoutSeconds)
{
    BatchReport report;

    if (running_.exchange(true))
    {
        report.error = "A batch is already running.";
        return report;
    }

    struct RunningGuard
    {
        std::atomic<bool> &running;

        ~RunningGuard()
        {
            running.store(false);
        }
    } guard{running_};

    if (!BatchSignals::install(false))
    {
        report.error = "SIGALRM installation failed.";
        return report;
    }

    BatchSignals::armTimeout(timeoutSeconds);

    struct AlarmGuard
    {
        ~AlarmGuard()
        {
            BatchSignals::cancelTimeout();
        }
    } alarmGuard;

    auto shouldStop = [&]()
    {
        return stopRequested_.load() ||
               BatchSignals::timeoutRequested() ||
               BatchSignals::shutdownRequested() ||
               (control_ && control_->isCancelled());
    };

    auto waitForExecution = [&]()
    {
        while (control_ && control_->isPaused())
        {
            if (shouldStop())
                return false;

            std::this_thread::sleep_for(
                std::chrono::milliseconds(10));
        }

        return !shouldStop();
    };

    const auto start = Clock::now();

    {
        std::lock_guard<std::mutex> lock(mutex_);

        snapshot_ = {};
        snapshot_.total = jobs.size();
    }

    std::deque<PreparedImage> queue;

    std::mutex queueMutex;

    std::condition_variable queueChanged;

    bool preparationDone = false;

    sem_t availableSlots;

    if (sem_init(&availableSlots, 0, 2) != 0)
    {
        report.error = "Semaphore initialization failed.";
        return report;
    }

    std::function<void()> prepare = [&]()
    {
        for (const auto &job : jobs)
        {
            if (!waitForExecution())
                break;

            if (!waitSemaphore(availableSlots))
                break;

            if (!waitForExecution())
            {
                sem_post(&availableSlots);
                break;
            }

            PreparedImage item;

            item.job = job;
            item.result.jobId = job.jobId;
            item.result.outputPath = job.outputPath;

            QString validationError;

            if (!ipc::validateJobDescriptor(
                    job, &validationError))
            {
                item.result.error = validationError;
            }
            else
            {
                auto loaded =
                    image_processing::loadImage(
                        job.inputPath);

                if (!loaded.ok())
                {
                    item.result.error = loaded.error;
                }
                else
                {
                    QImage image =
                        loaded.image.convertToFormat(
                            QImage::Format_RGBA8888);

                    if (image.isNull())
                    {
                        item.result.error =
                            "Image conversion failed.";
                    }
                    else
                    {
                        item.width = image.width();
                        item.height = image.height();

                        const std::size_t bytes =
                            static_cast<std::size_t>(
                                image.sizeInBytes());

                        item.result.requestedBytes = bytes;

                        const auto allocationStart =
                            Clock::now();

                        item.lease =
                            allocator_.allocate(bytes, mode);

                        item.result.allocationMicroseconds =
                            std::chrono::duration<
                                double, std::micro>(
                                Clock::now() -
                                allocationStart).count();

                        if (!item.lease)
                        {
                            item.result.error =
                                "No suitable free buffer.";
                        }
                        else
                        {
                            item.result.allocatedBytes =
                                item.lease->capacity;

                            item.result.unusedBytes =
                                item.lease->capacity - bytes;

                            std::memcpy(
                                item.lease->data,
                                image.constBits(),
                                bytes);

                            std::lock_guard<std::mutex>
                                lock(mutex_);

                            report.peakUsedBuffers =
                                std::max(
                                    report.peakUsedBuffers,
                                    allocator_.snapshot()
                                        .usedBuffers);
                        }
                    }
                }
            }

            {
                std::lock_guard<std::mutex> lock(mutex_);

                ++snapshot_.prepared;
            }

            {
                std::lock_guard<std::mutex> lock(queueMutex);

                queue.push_back(std::move(item));
            }

            queueChanged.notify_one();
        }

        {
            std::lock_guard<std::mutex> lock(queueMutex);

            preparationDone = true;
        }

        queueChanged.notify_all();
    };

    std::function<void()> collect = [&]()
    {
        while (true)
        {
            PreparedImage item;

            {
                std::unique_lock<std::mutex> lock(queueMutex);

                queueChanged.wait(lock, [&]()
                {
                    return preparationDone ||
                           !queue.empty();
                });

                if (queue.empty() && preparationDone)
                    break;

                item = std::move(queue.front());

                queue.pop_front();
            }

            const bool runnable =
                !control_ || waitForExecution();

            if (!runnable)
            {
                if (item.lease)
                    allocator_.release(*item.lease);

                item.lease.reset();
                item.result.success = false;
                item.result.error = "Batch execution cancelled or stopped.";
            }

            if (item.lease)
            {
                {
                    QImage buffered(
                        static_cast<const uchar *>(
                            item.lease->data),
                        item.width,
                        item.height,
                        item.width * 4,
                        QImage::Format_RGBA8888);

                    image_processing::ImageResult processed;

                    switch (item.job.operation)
                    {
                    case ipc::ImageOperation::Grayscale:

                        processed =
                            image_processing::grayscale(
                                buffered);
                        break;

                    case ipc::ImageOperation::Brightness:

                        processed =
                            image_processing::adjustBrightness(
                                buffered,
                                item.job.parameter);
                        break;

                    case ipc::ImageOperation::Blur:

                        processed =
                            image_processing::boxBlur(
                                buffered,
                                item.job.parameter);
                        break;
                    }

                    if (processed.ok())
                    {
                        item.result.success =
                            image_processing::saveImage(
                                processed.image,
                                item.job.outputPath,
                                &item.result.error);
                    }
                    else
                    {
                        item.result.error = processed.error;
                    }
                }

                allocator_.release(*item.lease);
            }

            if (item.result.success &&
                !helperExecutable.isEmpty())
            {
                auto verification = verifyOutput(
                    helperExecutable,
                    item.job.outputPath);

                item.result.verified =
                    verification.success;

                item.result.verificationPid =
                    verification.workerPid;

                item.result.verificationReaped =
                    verification.reaped;

                item.result.checksum =
                    verification.verification
                        .value("checksum").toString();

                if (!verification.success)
                {
                    item.result.success = false;

                    item.result.error =
                        verification.error;
                }
            }

            {
                std::lock_guard<std::mutex> lock(mutex_);

                ++snapshot_.completed;

                if (item.result.verified)
                    ++report.verifiedImages;

                if (item.result.success)
                {
                    ++report.succeeded;
                }
                else
                {
                    ++report.failed;
                    ++snapshot_.failed;
                }

                report.totalUnusedBytes +=
                    item.result.unusedBytes;

                report.allocationMicroseconds +=
                    item.result.allocationMicroseconds;

                report.results.push_back(
                    std::move(item.result));
            }

            sem_post(&availableSlots);
        }
    };

    pthread_attr_t attributes;

    if (pthread_attr_init(&attributes) != 0)
    {
        sem_destroy(&availableSlots);
        report.error = "Thread attribute initialization failed.";
        return report;
    }

    if (pthread_attr_setstacksize(
            &attributes, 2 * MB) != 0)
    {
        pthread_attr_destroy(&attributes);
        sem_destroy(&availableSlots);
        report.error = "Custom thread stack setup failed.";
        return report;
    }

    pthread_t preparationThread;
    pthread_t collectionThread;

    const int collectorStatus =
        pthread_create(
            &collectionThread,
            &attributes,
            threadEntry,
            &collect);

    if (collectorStatus != 0)
    {
        pthread_attr_destroy(&attributes);
        sem_destroy(&availableSlots);
        report.error = "Collection thread creation failed.";
        return report;
    }

    const int preparationStatus =
        pthread_create(
            &preparationThread,
            &attributes,
            threadEntry,
            &prepare);

    pthread_attr_destroy(&attributes);

    if (preparationStatus == 0)
    {
        pthread_join(preparationThread, nullptr);
    }
    else
    {
        {
            std::lock_guard<std::mutex> lock(queueMutex);

            preparationDone = true;
        }

        queueChanged.notify_all();

        report.error = "Preparation thread creation failed.";
    }

    pthread_join(collectionThread, nullptr);

    sem_destroy(&availableSlots);

    report.timedOut =
        BatchSignals::timeoutRequested();

    report.stopped =
        shouldStop();

    if (report.timedOut)
        report.error = "Batch timeout: SIGALRM received.";
    else if (report.stopped)
        report.error = "Batch stopped safely.";

    report.totalSeconds =
        std::chrono::duration<double>(
            Clock::now() - start).count();

    return report;
}

} // namespace g9::batch
