#include "modules/batch/batch_pipeline.h"
#include "modules/batch/batch_signals.h"

#include <QCoreApplication>
#include <QTemporaryDir>
#include <QImage>
#include <QColor>

#include <iostream>
#include <cstdlib>
#include <thread>
#include <chrono>

#include <signal.h>
#include <unistd.h>

using namespace g9::batch;

void require(bool condition, const char *message)
{
    if (!condition)
    {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    QTemporaryDir directory;

    require(directory.isValid(),
            "Temporary directory failed");

    require(BatchSignals::install(),
            "Signal installation failed");

    BatchSignals::reset();

    QString helper =
        QCoreApplication::applicationDirPath()
        + "/batch_worker";

    QString input =
        directory.filePath("input.png");

    QImage image(
        600, 600,
        QImage::Format_RGBA8888);

    image.fill(QColor(100, 150, 200));

    require(image.save(input),
            "Input creation failed");

    std::vector<g9::ipc::JobDescriptor> jobs;

    for (int i = 0; i < 12; ++i)
    {
        g9::ipc::JobDescriptor job;

        job.jobId = QString("job_%1").arg(i);
        job.inputPath = input;

        job.outputPath =
            directory.filePath(
                QString("verified_%1.png").arg(i));

        job.operation =
            g9::ipc::ImageOperation::Grayscale;

        job.submittedOrder = i + 1;

        jobs.push_back(job);
    }

    BatchPipeline pipeline;

    auto report = pipeline.runBatch(
        jobs,
        AllocationMode::BestFit,
        helper,
        30);

    require(report.error.isEmpty(),
            "Integrated pipeline failed");

    require(report.succeeded == 12,
            "Image processing failed");

    require(report.verifiedImages == 12,
            "Not all images verified");

    for (const auto &result : report.results)
    {
        require(result.verified,
                "Verification failed");

        require(result.verificationPid > 0,
                "Invalid verification PID");

        require(result.verificationReaped,
                "Verification child not reaped");

        require(result.checksum.size() == 64,
                "Invalid checksum");
    }

    require(
        pipeline.snapshot().memory.usedBuffers == 0,
        "Buffer leak");

    std::cout
        << "PASS: 12 images processed and verified\n";

    std::cout
        << "PASS: All verification children reaped\n";

    std::cout
        << "PASS: All reusable buffers released\n";

    BatchSignals::reset();

    std::vector<g9::ipc::JobDescriptor> timeoutJobs;

    for (int i = 0; i < 100; ++i)
    {
        auto job = jobs.front();

        job.jobId =
            QString("timeout_%1").arg(i);

        job.outputPath =
            directory.filePath(
                QString("timeout_%1.png").arg(i));

        job.submittedOrder = i + 1;

        timeoutJobs.push_back(job);
    }

    BatchPipeline timeoutPipeline;

    auto timeoutReport =
        timeoutPipeline.runBatch(
            timeoutJobs,
            AllocationMode::FirstFit,
            helper,
            1);

    require(timeoutReport.timedOut,
            "Pipeline timeout not detected");

    require(timeoutReport.stopped,
            "Pipeline did not stop");

    require(timeoutReport.results.size() <
            timeoutJobs.size(),
            "Timeout did not stop new jobs");

    require(
        timeoutPipeline.snapshot().memory.usedBuffers == 0,
        "Buffer leak after timeout");

    std::cout << "PASS: Real SIGALRM stopped new jobs\n";

    std::cout << "Completed before timeout shutdown: "
              << timeoutReport.results.size()
              << " / 100\n";

    std::cout
        << "PASS: Safe buffer cleanup after timeout\n";

    BatchSignals::reset();

    BatchPipeline interruptPipeline;

    for (std::size_t i = 0; i < timeoutJobs.size(); ++i)
    {
        timeoutJobs[i].outputPath =
            directory.filePath(
                QString("interrupt_%1.png").arg(i));
    }

    std::thread interruptSender([&]()
    {
        while (interruptPipeline.snapshot().prepared == 0)
        {
            std::this_thread::sleep_for(
                std::chrono::milliseconds(5));
        }

        kill(getpid(), SIGINT);
    });

    auto interruptReport =
        interruptPipeline.runBatch(
            timeoutJobs,
            AllocationMode::BestFit,
            helper,
            30);

    interruptSender.join();

    require(interruptReport.stopped,
            "SIGINT did not stop pipeline");

    require(interruptReport.results.size() <
            timeoutJobs.size(),
            "SIGINT did not stop new jobs");

    require(
        interruptPipeline.snapshot().memory.usedBuffers == 0,
        "Buffer leak after SIGINT");

    std::cout
        << "PASS: SIGINT stopped active batch safely\n";

    BatchSignals::reset();

    std::cout
        << "ALL BATCH INTEGRATION TESTS PASSED\n";

    return 0;
}
