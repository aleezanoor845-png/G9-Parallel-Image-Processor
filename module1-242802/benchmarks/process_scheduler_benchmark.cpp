#include "modules/process/process_scheduler.h"
#include "modules/process/process_signals.h"

#include <QCoreApplication>
#include <QImage>
#include <QColor>
#include <QTemporaryDir>
#include <QFileInfo>
#include <QFile>

#include <iostream>
#include <fstream>
#include <vector>

using namespace g9::process;

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    if (!ProcessSignals::install())
    {
        std::cerr << "Signal installation failed\n";
        return 1;
    }

    const QString workerPath =
        QCoreApplication::applicationDirPath()
        + "/image_worker";

    if (!QFileInfo(workerPath).isExecutable())
    {
        std::cerr << "Image worker not found\n";
        return 1;
    }

    QTemporaryDir directory;

    if (!directory.isValid())
        return 1;

    std::vector<QString> inputs;

    std::cout << "Generating 100 benchmark images...\n";

    for (int i = 0; i < 100; ++i)
    {
        const int size =
            (i % 5 < 2) ? 800 : 150;

        QImage image(
            size,
            size,
            QImage::Format_RGB32);

        for (int y = 0; y < size; ++y)
        {
            for (int x = 0; x < size; ++x)
            {
                image.setPixel(
                    x, y,
                    qRgb(
                        (x + i * 13) % 256,
                        (y + i * 7) % 256,
                        (x + y) % 256));
            }
        }

        QString path = directory.filePath(
            QString("input_%1.png").arg(i));

        if (!image.save(path))
        {
            std::cerr << "Image creation failed\n";
            return 1;
        }

        inputs.push_back(path);
    }

    std::ofstream csv(
        "results/process_scheduler_benchmark.csv");

    if (!csv)
    {
        std::cerr << "Could not open CSV file\n";
        return 1;
    }

    csv << "jobs,fcfs_seconds,sjf_seconds\n";

    const std::vector<int> jobCounts =
        {10, 20, 40, 80, 100};

    const int repetitions = 3;

    ProcessScheduler scheduler(workerPath, 3);

    for (int count : jobCounts)
    {
        double fcfsTotal = 0.0;
        double sjfTotal = 0.0;

        std::cout << "\nBenchmarking "
                  << count << " jobs\n";

        for (int rep = 0; rep < repetitions; ++rep)
        {
            for (int pass = 0; pass < 2; ++pass)
            {
                bool fcfs = ((rep + pass) % 2 == 0);

                SchedulingMode mode =
                    fcfs ? SchedulingMode::FCFS
                         : SchedulingMode::SJF;

                std::vector<g9::ipc::JobDescriptor> jobs;

                for (int i = 0; i < count; ++i)
                {
                    g9::ipc::JobDescriptor job;

                    job.jobId =
                        QString("job_%1").arg(i);

                    job.inputPath = inputs[i];

                    job.outputPath =
                        directory.filePath(
                            QString("out_%1_%2_%3_%4.png")
                            .arg(count)
                            .arg(rep)
                            .arg(pass)
                            .arg(i));

                    job.operation =
                        g9::ipc::ImageOperation::Grayscale;

                    jobs.push_back(job);
                }

                const auto report =
                    scheduler.runBatch(jobs, mode);

                if (!report.error.isEmpty() ||
                    report.failed != 0 ||
                    report.succeeded !=
                        static_cast<std::size_t>(count))
                {
                    std::cerr << "Benchmark failed\n";
                    return 1;
                }

                const auto snapshot =
                    scheduler.snapshot();

                if (snapshot.childNotifications == 0)
                {
                    std::cerr
                        << "No SIGCHLD notification observed\n";
                    return 1;
                }

                double elapsed =
                    report.totalCompletionSeconds;

                if (fcfs)
                    fcfsTotal += elapsed;
                else
                    sjfTotal += elapsed;

                std::cout
                    << (fcfs ? "FCFS" : "SJF")
                    << " | Run " << rep + 1
                    << " | Completion time: "
                    << elapsed << " seconds"
                    << " | Successful: "
                    << report.succeeded
                    << " | SIGCHLD notifications: "
                    << snapshot.childNotifications
                    << std::endl;

                for (const auto &job : jobs)
                    QFile::remove(job.outputPath);
            }
        }

        double fcfsAverage =
            fcfsTotal / repetitions;

        double sjfAverage =
            sjfTotal / repetitions;

        csv << count << ","
            << fcfsAverage << ","
            << sjfAverage << "\n";

        csv.flush();

        std::cout
            << "Average FCFS: "
            << fcfsAverage << " seconds\n"
            << "Average SJF: "
            << sjfAverage << " seconds\n";
    }

    std::cout
        << "\nBenchmark completed successfully.\n"
        << "Results saved to:\n"
        << "results/process_scheduler_benchmark.csv\n";

    return 0;
}
