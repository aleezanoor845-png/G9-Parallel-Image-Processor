#include "modules/integration/integrated_pipeline.h"
#include "modules/process/process_signals.h"

#include <QCoreApplication>
#include <QTemporaryDir>
#include <QImage>
#include <QColor>

#include <iostream>
#include <stdexcept>
#include <thread>
#include <chrono>
#include <atomic>

using namespace g9;

void require(bool condition, const QString &message)
{
    if (!condition)
        throw std::runtime_error(
            message.toStdString());
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    try
    {
        QTemporaryDir temporary;

        require(
            temporary.isValid(),
            "Temporary directory failed.");

        QStringList images;

        for (int i = 0; i < 60; ++i)
        {
            QImage image(
                800,
                800,
                QImage::Format_RGB32);

            image.fill(QColor(100, 120, 140));

            QString path =
                temporary.filePath(
                    QString("input_%1.png").arg(i));

            require(
                image.save(path),
                "Image creation failed.");

            images.append(path);
        }

        std::cout
            << "PASS: Created 60 cancellation test images"
            << std::endl;

        process::ProcessSignals::install(false);

        const QString helpers =
            QCoreApplication::applicationDirPath();

        {
            integration::IntegratedPipeline pipeline;

            pipeline.requestStop();

            auto report = pipeline.run(
                images,
                temporary.filePath("pre_cancel"),
                helpers);

            require(
                report.cancelled,
                "Pre-start cancellation failed.");

            require(
                report.processCompleted == 0,
                "Jobs started after cancellation.");

            std::cout
                << "PASS: Cancellation before processing"
                << std::endl;
        }

        const QStringList stages = {
            "MODULE 1:",
            "MODULE 2:",
            "MODULE 3:"
        };

        for (const auto &stage : stages)
        {
            integration::IntegratedPipeline pipeline;

            std::atomic<bool> stageStarted{false};
            std::atomic<bool> finished{false};
            std::atomic<bool> stopSent{false};

            integration::IntegratedReport report;

            std::thread worker([&]()
            {
                report = pipeline.run(
                    images,
                    temporary.filePath("active_cancel"),
                    helpers,
                    [&](const QString &message)
                    {
                        if (message.startsWith(stage))
                            stageStarted.store(true);
                    });

                finished.store(true);
            });

            const auto deadline =
                std::chrono::steady_clock::now() +
                std::chrono::seconds(45);

            while (!stageStarted.load() &&
                   !finished.load() &&
                   std::chrono::steady_clock::now()
                       < deadline)
            {
                std::this_thread::sleep_for(
                    std::chrono::milliseconds(10));
            }

            if (stageStarted.load() &&
                !finished.load())
            {
                std::this_thread::sleep_for(
                    std::chrono::milliseconds(100));

                pipeline.requestStop();
                stopSent.store(true);
            }
            else
            {
                pipeline.requestStop();
            }

            worker.join();

            require(
                stageStarted.load(),
                "Requested module was not reached.");

            require(
                stopSent.load(),
                "Stop request was not sent.");

            require(
                report.cancelled,
                "Cancellation was not reported.");

            require(
                report.batchCompleted <
                    report.submitted,
                "All jobs finished before cancellation.");

            require(
                !report.summaryReceived,
                "Unexpected successful batch summary.");

            std::cout
                << "\nCancellation stage: "
                << stage.toStdString()
                << "\nSubmitted: "
                << report.submitted
                << "\nProcess completed: "
                << report.processCompleted
                << "\nThread Pool completed: "
                << report.threadCompleted
                << "\nBatch completed: "
                << report.batchCompleted
                << "\nCancelled: YES"
                << "\nPASS: Graceful cancellation"
                << std::endl;
        }

        std::cout
            << "\nALL INTEGRATED CANCELLATION TESTS PASSED"
            << std::endl;

        return 0;
    }
    catch (const std::exception &exception)
    {
        std::cerr
            << "FAIL: "
            << exception.what()
            << std::endl;

        return 1;
    }
}
