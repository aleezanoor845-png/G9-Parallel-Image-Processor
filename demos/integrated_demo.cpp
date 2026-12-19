#include "modules/integration/integrated_pipeline.h"
#include "modules/process/process_signals.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <iostream>

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    if (argc != 3)
    {
        std::cerr
            << "Usage: integrated_demo INPUT_DIR OUTPUT_DIR"
            << std::endl;

        return 1;
    }

    QDir input(QString::fromLocal8Bit(argv[1]));

    QString output =
        QFileInfo(
            QString::fromLocal8Bit(argv[2]))
            .absoluteFilePath();

    QStringList images;

    const auto files = input.entryInfoList(
        QStringList{
            "*.png", "*.jpg", "*.jpeg", "*.bmp"
        },
        QDir::Files,
        QDir::Name);

    for (const auto &file : files)
        images.append(file.absoluteFilePath());

    if (images.isEmpty())
    {
        std::cerr
            << "No input images found."
            << std::endl;

        return 1;
    }

    g9::process::ProcessSignals::install(false);

    g9::integration::IntegratedPipeline pipeline;

    auto report = pipeline.run(
        images,
        output,
        QCoreApplication::applicationDirPath(),
        [](const QString &message)
        {
            std::cout
                << message.toStdString()
                << std::endl;
        });

    std::cout
        << "\n========== GROUP PIPELINE DEMO ==========\n"
        << "Submitted images: "
        << report.submitted << "\n"
        << "Process completed: "
        << report.processCompleted << "\n"
        << "Thread Pool completed: "
        << report.threadCompleted << "\n"
        << "Batch completed: "
        << report.batchCompleted << "\n"
        << "Verified images: "
        << report.verified << "\n"
        << "Failed images: "
        << report.failed << "\n"
        << "FIFO messages: "
        << report.fifoMessages << "\n"
        << "Process time: "
        << report.processSeconds << " seconds\n"
        << "Thread Pool time: "
        << report.threadSeconds << " seconds\n"
        << "Batch time: "
        << report.batchSeconds << " seconds\n"
        << "Total time: "
        << report.totalSeconds << " seconds\n"
        << "Summary received: "
        << (report.summaryReceived ? "YES" : "NO")
        << "\n";

    std::cout << "\nFINAL OUTPUT FILES:\n";

    for (const auto &path : report.outputPaths)
        std::cout << path.toStdString() << "\n";

    if (!report.error.isEmpty())
    {
        std::cerr
            << "ERROR: "
            << report.error.toStdString()
            << std::endl;

        return 1;
    }

    if (report.failed != 0 ||
        !report.summaryReceived ||
        report.verified != report.submitted)
    {
        std::cerr
            << "DEMO COMPLETED WITH ERRORS"
            << std::endl;

        return 1;
    }

    std::cout
        << "\nGROUP PIPELINE DEMO SUCCESSFUL"
        << std::endl;

    return 0;
}
