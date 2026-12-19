#include "modules/integration/integrated_pipeline.h"
#include "modules/process/process_signals.h"

#include <QCoreApplication>
#include <QTemporaryDir>
#include <QImage>
#include <QColor>
#include <QDir>
#include <QFileInfo>

#include <iostream>
#include <stdexcept>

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
            "Temporary directory creation failed.");

        QStringList images;

        for (int i = 0; i < 12; ++i)
        {
            int size = (i % 3 == 0) ? 600 : 200;

            QImage image(
                size,
                size,
                QImage::Format_RGB32);

            image.fill(QColor(100, 100, 100));

            QString path =
                temporary.filePath(
                    QString("input_%1.png").arg(i));

            require(
                image.save(path),
                "Unable to save test image.");

            images.append(path);
        }

        std::cout
            << "PASS: Created 12 test images"
            << std::endl;

        process::ProcessSignals::install(false);

        integration::IntegratedPipeline pipeline;

        auto report = pipeline.run(
            images,
            temporary.filePath("output"),
            QCoreApplication::applicationDirPath(),
            [](const QString &message)
            {
                std::cout
                    << message.toStdString()
                    << std::endl;
            });

        require(
            report.error.isEmpty(),
            report.error);

        require(
            report.submitted == 12,
            "Incorrect submitted count.");

        require(
            report.processCompleted == 12,
            "Process Engine did not complete all jobs.");

        require(
            report.threadCompleted == 12,
            "Thread Pool did not complete all jobs.");

        require(
            report.batchCompleted == 12,
            "Batch Pipeline did not complete all jobs.");

        require(
            report.verified == 12,
            "Output verification failed.");

        require(
            report.failed == 0,
            "Integrated jobs failed.");

        require(
            report.fifoMessages == 25,
            "Incorrect FIFO message count.");

        require(
            report.summaryReceived,
            "Final FIFO summary was not received.");

        require(
            report.outputPaths.size() == 12,
            "Incorrect final output count.");

        for (const auto &path :
             report.outputPaths)
        {
            require(
                QFileInfo::exists(path),
                "Final output is missing.");

            QImage image(path);

            require(
                !image.isNull(),
                "Final image cannot be decoded.");

            QColor pixel =
                image.pixelColor(
                    image.width() / 2,
                    image.height() / 2);

            require(
                pixel.red() == 125 &&
                pixel.green() == 125 &&
                pixel.blue() == 125,
                "Incorrect final image pixel value.");
        }

        std::cout
            << "\n========== INTEGRATED RESULTS =========="
            << std::endl;

        std::cout
            << "Submitted: "
            << report.submitted << std::endl
            << "Process completed: "
            << report.processCompleted << std::endl
            << "Thread Pool completed: "
            << report.threadCompleted << std::endl
            << "Batch completed: "
            << report.batchCompleted << std::endl
            << "Verified images: "
            << report.verified << std::endl
            << "Failed: "
            << report.failed << std::endl
            << "FIFO messages: "
            << report.fifoMessages << std::endl
            << "Process seconds: "
            << report.processSeconds << std::endl
            << "Thread Pool seconds: "
            << report.threadSeconds << std::endl
            << "Batch seconds: "
            << report.batchSeconds << std::endl
            << "Total seconds: "
            << report.totalSeconds << std::endl;

        std::cout
            << "PASS: Final image pixel validation"
            << std::endl;

        std::cout
            << "PASS: Final batch summary received"
            << std::endl;

        std::cout
            << "ALL INTEGRATED PIPELINE TESTS PASSED"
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
