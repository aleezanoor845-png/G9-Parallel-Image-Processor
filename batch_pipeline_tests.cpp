#include "modules/batch/batch_pipeline.h"

#include <QCoreApplication>
#include <QTemporaryDir>
#include <QImage>
#include <QColor>
#include <QFileInfo>

#include <iostream>
#include <cstdlib>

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

    for (auto mode : {
        AllocationMode::FirstFit,
        AllocationMode::BestFit})
    {
        BatchPipeline pipeline;

        std::vector<g9::ipc::JobDescriptor> jobs;

        QString prefix =
            mode == AllocationMode::FirstFit
            ? "first" : "best";

        for (int i = 0; i < 12; ++i)
        {
            int size = i % 3 == 0 ? 600 : 150;

            QImage image(
                size, size,
                QImage::Format_RGBA8888);

            image.fill(QColor(100, 150, 200));

            QString input =
                directory.filePath(
                    prefix + QString("_input_%1.png").arg(i));

            require(image.save(input),
                    "Input image creation failed");

            g9::ipc::JobDescriptor job;

            job.jobId = QString("job_%1").arg(i);

            job.inputPath = input;

            job.outputPath =
                directory.filePath(
                    prefix + QString("_output_%1.png").arg(i));

            job.operation =
                g9::ipc::ImageOperation::Grayscale;

            job.parameter = 0;
            job.submittedOrder = i + 1;

            jobs.push_back(job);
        }

        auto report = pipeline.runBatch(jobs, mode);

        require(report.error.isEmpty(),
                "Pipeline error");

        require(report.succeeded == 12,
                "Not all images processed");

        require(report.failed == 0,
                "Unexpected image failures");

        require(report.results.size() == 12,
                "Incorrect result count");

        for (const auto &result : report.results)
        {
            require(result.success,
                    "Image processing failed");

            require(QFileInfo::exists(result.outputPath),
                    "Output image missing");

            require(result.requestedBytes > 0,
                    "No buffer allocation recorded");

            QImage output(result.outputPath);

            require(!output.isNull(),
                    "Invalid output image");

            QColor pixel = output.pixelColor(0, 0);

            require(pixel.red() == 141 &&
                    pixel.green() == 141 &&
                    pixel.blue() == 141,
                    "Incorrect grayscale pixels");
        }

        auto snapshot = pipeline.snapshot();

        require(snapshot.completed == 12,
                "Completed count incorrect");

        require(snapshot.memory.usedBuffers == 0,
                "Memory buffer leak");

        require(snapshot.memory.successfulAllocations == 12,
                "Allocation count incorrect");

        std::cout
            << prefix.toStdString()
            << " mode: 12 images processed successfully\n";

        std::cout
            << "Total unused bytes: "
            << report.totalUnusedBytes << '\n';

        std::cout
            << "Allocation time: "
            << report.allocationMicroseconds
            << " microseconds\n";

        std::cout
            << "Peak used buffers: "
            << report.peakUsedBuffers << '\n';

        std::cout
            << "Batch time: "
            << report.totalSeconds
            << " seconds\n";

        std::cout
            << "PASS: All buffers released\n";
    }

    BatchPipeline failurePipeline;

    g9::ipc::JobDescriptor missing;

    missing.jobId = "missing";
    missing.inputPath = directory.filePath("missing.png");
    missing.outputPath = directory.filePath("failed.png");
    missing.submittedOrder = 1;

    auto failed = failurePipeline.runBatch(
        {missing}, AllocationMode::FirstFit);

    require(failed.failed == 1,
            "Missing input not handled");

    require(failurePipeline.snapshot().memory.usedBuffers == 0,
            "Buffer leak after failure");

    std::cout << "PASS: Missing input handled\n";

    std::cout << "ALL BATCH PIPELINE TESTS PASSED\n";

    return 0;
}
