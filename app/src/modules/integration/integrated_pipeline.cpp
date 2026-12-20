#include <utility>
#include "modules/integration/integrated_pipeline.h"
#include "modules/integration/fifo_ring.h"

#include "modules/process/process_scheduler.h"
#include "modules/thread_pool/image_batch_runner.h"
#include "modules/batch/batch_pipeline.h"

#include <QDir>
#include <QFileInfo>
#include <QImageReader>
#include <QUuid>
#include <QJsonObject>

#include <chrono>
#include <vector>
#include <stdexcept>

namespace g9::integration
{

namespace
{

using Clock = std::chrono::steady_clock;
using M = ipc::Module;
using T = ipc::MessageType;

ipc::ImageMetadata readMetadata(
    const QString &path)
{
    QImageReader reader(path);

    const QSize size = reader.size();

    ipc::ImageMetadata metadata;

    metadata.path = path;
    metadata.width = size.width();
    metadata.height = size.height();
    metadata.format =
        QString::fromLatin1(reader.format());

    metadata.fileSizeBytes =
        QFileInfo(path).size();

    QString error;

    if (!ipc::validateImageMetadata(
            metadata, &error))
    {
        throw std::runtime_error(
            error.toStdString());
    }

    return metadata;
}

ipc::IpcMessage transfer(
    FifoRing &ring,
    const ipc::IpcMessage &outgoing,
    IntegratedReport &report)
{
    QString error;

    if (!ring.send(outgoing, &error))
        throw std::runtime_error(
            error.toStdString());

    ipc::IpcMessage incoming;

    if (!ring.receive(
            outgoing.recipient,
            &incoming,
            &error))
    {
        throw std::runtime_error(
            error.toStdString());
    }

    if (incoming.correlationId !=
            outgoing.correlationId ||
        incoming.type != outgoing.type)
    {
        throw std::runtime_error(
            "FIFO message mismatch.");
    }

    ++report.fifoMessages;

    return incoming;
}

} // namespace

void IntegratedPipeline::requestStop()
{
    std::lock_guard<std::mutex> lock(controlMutex_);

    stopRequested_.store(true);
    executionControl_.cancel();

    if (activeStop_)
        activeStop_();

    if (processGroup_.pgid() > 1)
        processGroup_.cancel();
}

bool IntegratedPipeline::pause()
{
    std::lock_guard<std::mutex> lock(controlMutex_);

    if (stopRequested_.load() ||
        processGroup_.state() != group::GroupState::Running)
        return false;

    if (!executionControl_.pause())
        return false;

    if (!processGroup_.pause())
    {
        executionControl_.resume();
        return false;
    }

    return true;
}

bool IntegratedPipeline::resume()
{
    std::lock_guard<std::mutex> lock(controlMutex_);

    if (stopRequested_.load() ||
        processGroup_.state() != group::GroupState::Paused)
        return false;

    if (!processGroup_.resume())
        return false;

    return executionControl_.resume();
}

pid_t IntegratedPipeline::processGroupId() const
{
    return processGroup_.pgid();
}

group::GroupState IntegratedPipeline::groupState() const
{
    return processGroup_.state();
}

IntegratedReport IntegratedPipeline::run(
    const QStringList &images,
    const QString &outputDirectory,
    const QString &helperDirectory,
    const Logger &logger)
{
    IntegratedReport report;

    auto checkStop = [&]()
    {
        if (stopRequested_.load() ||
            !executionControl_.waitUntilRunnable())
            throw std::runtime_error("Integrated processing cancelled.");
    };

    auto setActiveStop = [&](std::function<void()> callback)
    {
        std::lock_guard<std::mutex> lock(controlMutex_);
        activeStop_ = std::move(callback);

        if (stopRequested_.load() && activeStop_)
            activeStop_();
    };

    auto clearActiveStop = [&]()
    {
        std::lock_guard<std::mutex> lock(controlMutex_);
        activeStop_ = {};
    };

    struct CallbackGuard
    {
        std::function<void()> cleanup;

        ~CallbackGuard()
        {
            cleanup();
        }
    };


    report.submitted = images.size();

    const auto started = Clock::now();

    auto log = [&](const QString &text)
    {
        if (logger)
            logger(text);
    };

    try
    {
        checkStop();

        if (images.isEmpty())
            throw std::runtime_error(
                "No input images selected.");

        {
            std::lock_guard<std::mutex> lock(controlMutex_);

            if (stopRequested_.load())
                throw std::runtime_error(
                    "Integrated processing cancelled.");

            std::string groupError;

            if (!processGroup_.start(&groupError))
                throw std::runtime_error(groupError);
        }

        log(QString("Process group initialized. PGID: %1")
                .arg(static_cast<qlonglong>(
                    processGroup_.pgid())));

        const QString batchId =
            QUuid::createUuid().toString(
                QUuid::WithoutBraces);

        const QDir root(
            QDir(outputDirectory).filePath(batchId));

        if (!QDir().mkpath(
                root.filePath("process")) ||
            !QDir().mkpath(
                root.filePath("thread_pool")) ||
            !QDir().mkpath(
                root.filePath("batch")))
        {
            throw std::runtime_error(
                "Unable to create output directories.");
        }

        FifoRing ring;

        QString error;

        if (!ring.initialize(&error))
            throw std::runtime_error(
                error.toStdString());

        log("Three named FIFOs initialized.");

        const QDir helpers(helperDirectory);

        std::vector<ipc::JobDescriptor> processJobs;

        for (qsizetype i = 0;
             i < images.size(); ++i)
        {
            ipc::JobDescriptor job;

            job.jobId =
                QString("job_%1").arg(i + 1);

            job.inputPath =
                QFileInfo(images[i]).absoluteFilePath();

            job.outputPath =
                root.filePath(
                    "process/" + job.jobId + ".png");

            job.operation =
                ipc::ImageOperation::Grayscale;

            job.parameter = 0;
            job.submittedOrder = i + 1;

            processJobs.push_back(job);
        }

        log("MODULE 1: Process Engine started.");

        process::ProcessScheduler scheduler(
            helpers.filePath("image_worker"),
            3,
            processGroup_.pgid(),
            &executionControl_);

        CallbackGuard processGuard{clearActiveStop};

        setActiveStop([&scheduler]()
        {
            scheduler.requestStop();
        });



        checkStop();

        auto processReport = scheduler.runBatch(
            processJobs,
            process::SchedulingMode::FCFS);

        report.processCompleted =
            processReport.succeeded;

        report.processSeconds =
            processReport.totalSeconds;

        clearActiveStop();
        checkStop();

        std::vector<ipc::JobDescriptor> threadJobs;

        for (const auto &result :
             processReport.results)
        {
            checkStop();
            if (!result.execution.succeeded())
                continue;

            ipc::JobDescriptor nextJob;

            nextJob.jobId = result.jobId;
            nextJob.inputPath = result.outputPath;

            nextJob.outputPath =
                root.filePath(
                    "thread_pool/" +
                    result.jobId + ".png");

            nextJob.operation =
                ipc::ImageOperation::Brightness;

            nextJob.parameter = 25;

            nextJob.submittedOrder =
                threadJobs.size() + 1;

            const auto metadata =
                readMetadata(result.outputPath);

            ipc::IpcMessage outgoing;

            outgoing.type = T::JobSubmitted;
            outgoing.sender = M::ProcessEngine;
            outgoing.recipient = M::ThreadPoolEngine;
            outgoing.correlationId = nextJob.jobId;

            outgoing.payload.insert(
                "job",
                ipc::jobDescriptorToJson(nextJob));

            outgoing.payload.insert(
                "image",
                ipc::imageMetadataToJson(metadata));

            auto incoming =
                transfer(ring, outgoing, report);

            ipc::JobDescriptor receivedJob;
            ipc::ImageMetadata receivedMetadata;

            if (!ipc::jobDescriptorFromJson(
                    incoming.payload.value(
                        "job").toObject(),
                    &receivedJob, &error) ||
                !ipc::imageMetadataFromJson(
                    incoming.payload.value(
                        "image").toObject(),
                    &receivedMetadata, &error))
            {
                throw std::runtime_error(
                    error.toStdString());
            }

            if (receivedMetadata.path !=
                receivedJob.inputPath)
            {
                throw std::runtime_error(
                    "Image metadata path mismatch.");
            }

            threadJobs.push_back(receivedJob);

            log("FIFO 1: Process -> Thread Pool: " +
                receivedJob.jobId);
        }

        log("MODULE 2: Thread Pool started.");

        threadpool::ThreadPool pool(
            4, 16, &executionControl_);

        std::string poolError;

        if (!pool.start(&poolError))
            throw std::runtime_error(poolError);

        CallbackGuard threadGuard{clearActiveStop};

        setActiveStop([&pool]()
        {
            pool.stopAccepting();
        });



        checkStop();

        auto threadReport =
            threadpool::runImageJobs(
                pool,
                threadJobs,
                threadpool::SchedulingMode::Dynamic);

        clearActiveStop();

        pool.shutdown();

        report.threadCompleted =
            threadReport.succeeded;

        report.threadSeconds =
            threadReport.totalSeconds;

        checkStop();

        std::vector<ipc::JobDescriptor> batchJobs;

        for (const auto &result :
             threadReport.results)
        {
            checkStop();
            ipc::IpcMessage outgoing;

            outgoing.type = T::JobResult;
            outgoing.sender = M::ThreadPoolEngine;
            outgoing.recipient = M::BatchPipeline;
            outgoing.correlationId = result.jobId;

            outgoing.payload.insert(
                "success", result.ok);

            outgoing.payload.insert(
                "processing_ms",
                static_cast<double>(
                    static_cast<qint64>(
                        result.seconds * 1000.0)));

            if (result.ok)
            {
                outgoing.payload.insert(
                    "image",
                    ipc::imageMetadataToJson(
                        readMetadata(
                            result.outputPath)));
            }
            else
            {
                outgoing.payload.insert(
                    "error",
                    result.error.isEmpty()
                        ? QString("Processing failed.")
                        : result.error.left(250));
            }

            auto incoming =
                transfer(ring, outgoing, report);

            log("FIFO 2: Thread Pool -> Batch: " +
                incoming.correlationId);

            if (!incoming.payload.value(
                    "success").toBool())
                continue;

            ipc::ImageMetadata metadata;

            if (!ipc::imageMetadataFromJson(
                    incoming.payload.value(
                        "image").toObject(),
                    &metadata, &error))
            {
                throw std::runtime_error(
                    error.toStdString());
            }

            ipc::JobDescriptor job;

            job.jobId = incoming.correlationId;
            job.inputPath = metadata.path;

            job.outputPath =
                root.filePath(
                    "batch/" + job.jobId + ".png");

            job.operation =
                ipc::ImageOperation::Blur;

            job.parameter = 2;

            job.submittedOrder =
                batchJobs.size() + 1;

            batchJobs.push_back(job);
        }

        log("MODULE 3: Batch Pipeline started.");

        batch::BatchPipeline pipeline(
            &executionControl_);

        CallbackGuard batchGuard{clearActiveStop};

        setActiveStop([&pipeline]()
        {
            pipeline.requestStop();
        });



        checkStop();

        auto batchReport = pipeline.runBatch(
            batchJobs,
            batch::AllocationMode::BestFit,
            helpers.filePath("batch_worker"),
            0);

        report.batchCompleted =
            batchReport.succeeded;

        report.batchSeconds =
            batchReport.totalSeconds;

        report.verified =
            batchReport.verifiedImages;

        clearActiveStop();

        for (const auto &result :
             batchReport.results)
        {
            if (result.success && result.verified)
                report.outputPaths.append(
                    result.outputPath);
        }

        report.failed =
            report.submitted -
            report.batchCompleted;

        checkStop();

        ipc::IpcMessage summary;

        summary.type = T::BatchCompleted;
        summary.sender = M::BatchPipeline;
        summary.recipient = M::ProcessEngine;
        summary.correlationId = batchId;

        summary.payload.insert(
            "completed_jobs",
            static_cast<double>(
                report.batchCompleted));

        summary.payload.insert(
            "failed_jobs",
            static_cast<double>(report.failed));

        summary.payload.insert(
            "elapsed_ms",
            static_cast<double>(
                static_cast<qint64>(
                    report.batchSeconds * 1000.0)));

        summary.payload.insert(
            "verified_images",
            static_cast<double>(report.verified));

        summary.payload.insert(
            "process_seconds",
            report.processSeconds);

        summary.payload.insert(
            "thread_seconds",
            report.threadSeconds);

        summary.payload.insert(
            "allocation_microseconds",
            batchReport.allocationMicroseconds);

        auto receivedSummary =
            transfer(ring, summary, report);

        report.summaryReceived =
            receivedSummary.payload ==
            summary.payload;

        log("FIFO 3: Batch -> Process: Summary received.");

        ring.close();

        log("All three named FIFOs cleaned up.");
    }
    catch (const std::exception &exception)
    {
        report.error =
            QString::fromUtf8(exception.what());

        log("ERROR: " + report.error);
    }

    report.failed =
        report.submitted -
        report.batchCompleted;

    {
        std::lock_guard<std::mutex> lock(controlMutex_);

        activeStop_ = {};
        processGroup_.cleanup();

        report.cancelled = stopRequested_.load();
    }

    report.totalSeconds =
        std::chrono::duration<double>(
            Clock::now() - started).count();

    return report;
}

} // namespace g9::integration
