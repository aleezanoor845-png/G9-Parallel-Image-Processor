#include "process_scheduler.h"
#include "process_signals.h"
#include <atomic>
#include <thread>

#include <QImageReader>
#include <QTemporaryDir>
#include <QFile>

#include <algorithm>
#include <chrono>
#include <cerrno>
#include <functional>
#include <numeric>
#include <semaphore.h>
#include <sys/stat.h>
#include <utility>

namespace g9::process
{

using Clock = std::chrono::steady_clock;

namespace
{

class MutexGuard
{
public:
    explicit MutexGuard(pthread_mutex_t &mutex)
        : mutex_(mutex)
    {
        pthread_mutex_lock(&mutex_);
    }

    ~MutexGuard()
    {
        pthread_mutex_unlock(&mutex_);
    }

private:
    pthread_mutex_t &mutex_;
};

void *threadEntry(void *argument)
{
    auto *function =
        static_cast<std::function<void()> *>(argument);

    (*function)();

    return nullptr;
}

} // namespace

std::uint64_t estimateJobCost(
    const ipc::JobDescriptor &job)
{
    QImageReader reader(job.inputPath);

    const QSize size = reader.size();

    if (!size.isValid())
        return 1;

    std::uint64_t pixels =
        static_cast<std::uint64_t>(size.width()) *
        static_cast<std::uint64_t>(size.height());

    if (job.operation == ipc::ImageOperation::Blur)
        pixels *= 10;

    return pixels;
}

std::vector<ScheduledJob> orderJobs(
    const std::vector<ipc::JobDescriptor> &jobs,
    SchedulingMode mode)
{
    std::vector<ScheduledJob> ordered;

    for (const auto &job : jobs)
    {
        ordered.push_back({
            job,
            estimateJobCost(job)
        });
    }

    if (mode == SchedulingMode::SJF)
    {
        std::stable_sort(
            ordered.begin(),
            ordered.end(),
            [](const ScheduledJob &a,
               const ScheduledJob &b)
            {
                return a.estimatedCost <
                       b.estimatedCost;
            });
    }

    return ordered;
}

ProcessScheduler::ProcessScheduler(
    QString workerExecutable,
    std::size_t maxWorkers,
    pid_t processGroupId,
    group::ExecutionControl *control)
    : workerExecutable_(
          std::move(workerExecutable)),
      maxWorkers_(
          std::max<std::size_t>(
              1,
              std::min<std::size_t>(
                  maxWorkers, 64))),
      processGroupId_(processGroupId),
      control_(control)
{
}

ProcessScheduler::~ProcessScheduler()
{
    pthread_mutex_destroy(&mutex_);
}

ProcessSnapshot ProcessScheduler::snapshot() const
{
    MutexGuard lock(mutex_);

    return snapshot_;
}

void ProcessScheduler::requestStop()
{
    stopRequested_.store(true);
}

std::vector<ProcessJobResult>
ProcessScheduler::completedResults() const
{
    MutexGuard lock(mutex_);
    return completedResults_;
}

std::vector<ProcessJobResult>
ProcessScheduler::activeResults() const
{
    MutexGuard lock(mutex_);

    std::vector<ProcessJobResult> results;

    for (const auto &entry : activeResults_)
        results.push_back(entry.second);

    return results;
}

ProcessBatchReport ProcessScheduler::runBatch(
    const std::vector<ipc::JobDescriptor> &jobs,
    SchedulingMode mode)
{
    ProcessBatchReport report;

    const auto ordered = orderJobs(jobs, mode);

    {
        MutexGuard lock(mutex_);

        snapshot_ = {};
        completedResults_.clear();
        activeResults_.clear();

        snapshot_.queued = ordered.size();
    }

    if (ordered.empty())
        return report;

    QTemporaryDir directory;

    if (!directory.isValid())
    {
        report.error =
            "Could not create temporary FIFO directory.";

        return report;
    }

    sem_t workerSlots;

    if (sem_init(
            &workerSlots,
            0,
            static_cast<unsigned int>(
                maxWorkers_)) != 0)
    {
        report.error =
            "Could not initialize worker semaphore.";

        return report;
    }

    report.results.resize(ordered.size());

    std::size_t nextJob = 0;

    const auto batchStart = Clock::now();

    std::function<void()> worker = [&]()
    {
        while (true)
        {
            int waitResult;

            do
            {
                waitResult = sem_wait(&workerSlots);
            }
            while (waitResult == -1 &&
                   errno == EINTR);

            if (waitResult != 0)
                return;

            if (control_ &&
                !control_->waitUntilRunnable())
            {
                sem_post(&workerSlots);
                return;
            }

            std::size_t index;

            {
                MutexGuard lock(mutex_);

                if (nextJob >= ordered.size() ||
                    stopRequested_.load() ||
                    (control_ && control_->isCancelled()))
                {
                    sem_post(&workerSlots);

                    return;
                }

                index = nextJob++;

                --snapshot_.queued;
                ++snapshot_.active;

                report.peakActiveWorkers =
                    std::max(
                        report.peakActiveWorkers,
                        snapshot_.active);

                report.dispatchOrder.push_back(
                    ordered[index].job.jobId);
            }

            const auto &job = ordered[index].job;

            ProcessJobResult result;

            result.jobId = job.jobId;
            result.outputPath = job.outputPath;
            result.dispatchOrder = index;

            const QString fifoPath =
                directory.filePath(
                    QString("worker_%1.fifo")
                        .arg(
                            static_cast<qulonglong>(
                                index)));

            const QByteArray localPath =
                fifoPath.toLocal8Bit();

            if (mkfifo(
                    localPath.constData(),
                    0600) == 0)
            {
                ProcessJobRunner runner(
                    workerExecutable_,
                    fifoPath,
                    processGroupId_,
                    control_);

                result.execution = runner.run(
                    job,
                    [&](qint64 pid)
                    {
                        MutexGuard lock(mutex_);

                        ProcessJobResult active;
                        active.jobId = job.jobId;
                        active.outputPath = job.outputPath;
                        active.dispatchOrder = index;
                        active.execution.workerPid = pid;
                        active.execution.started = true;

                        activeResults_[index] = active;
                    });

                QFile::remove(fifoPath);
            }
            else
            {
                result.execution.error =
                    "Could not create job FIFO.";
            }

            result.completionSeconds =
                std::chrono::duration<double>(
                    Clock::now() - batchStart)
                    .count();

            const bool success =
                result.execution.succeeded();

            {
                MutexGuard lock(mutex_);

                activeResults_.erase(index);
                completedResults_.push_back(result);

                report.results[index] =
                    std::move(result);

                --snapshot_.active;
                ++snapshot_.completed;

                if (success)
                {
                    ++report.succeeded;
                }
                else
                {
                    ++report.failed;
                    ++snapshot_.failed;
                }
            }

            sem_post(&workerSlots);
        }
    };

    std::atomic<bool> monitoring{true};

    pthread_attr_t attributes;

    if (pthread_attr_init(&attributes) != 0)
    {
        sem_destroy(&workerSlots);

        report.error =
            "Could not initialize pthread attributes.";

        return report;
    }

    if (pthread_attr_setstacksize(
            &attributes,
            2 * 1024 * 1024) != 0)
    {
        pthread_attr_destroy(&attributes);

        sem_destroy(&workerSlots);

        report.error =
            "Could not configure pthread stack size.";

        return report;
    }

    std::thread monitor([&]()
    {
        while (monitoring.load())
        {
            if (ProcessSignals::takeChildNotification())
            {
                MutexGuard lock(mutex_);
                ++snapshot_.childNotifications;
            }

            std::this_thread::sleep_for(
                std::chrono::milliseconds(10));
        }

        if (ProcessSignals::takeChildNotification())
        {
            MutexGuard lock(mutex_);
            ++snapshot_.childNotifications;
        }
    });

    const std::size_t threadCount =
        std::min(
            maxWorkers_ + 1,
            ordered.size());

    std::vector<pthread_t> threads;

    for (std::size_t i = 0;
         i < threadCount;
         ++i)
    {
        pthread_t thread;

        if (pthread_create(
                &thread,
                &attributes,
                threadEntry,
                &worker) == 0)
        {
            threads.push_back(thread);
        }
    }

    pthread_attr_destroy(&attributes);

    if (threads.empty())
    {
        report.error =
            "Could not create scheduler threads.";
    }

    for (pthread_t thread : threads)
    {
        pthread_join(thread, nullptr);
    }

    if (stopRequested_.load() ||
        (control_ && control_->isCancelled()))
    {
        MutexGuard lock(mutex_);
        snapshot_.queued = 0;
        report.error = "Batch stopped by user.";
    }

    monitoring.store(false);
    monitor.join();

    sem_destroy(&workerSlots);

    report.totalSeconds =
        std::chrono::duration<double>(
            Clock::now() - batchStart)
            .count();

    for (const auto &result : report.results)
    {
        report.totalCompletionSeconds +=
            result.completionSeconds;
    }

    return report;
}

} // namespace g9::process
