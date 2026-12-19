#include <QCoreApplication>
#include <QImage>
#include <QString>
#include <QTemporaryDir>

#include <iostream>
#include <fstream>
#include <iomanip>
#include <vector>

#include "modules/thread_pool/thread_pool.h"
#include "modules/thread_pool/image_batch_runner.h"

using namespace g9::threadpool;
using namespace g9::ipc;

bool createImage(const QString &path, int size)
{
    QImage image(size, size, QImage::Format_ARGB32);

    for (int y = 0; y < size; ++y)
    {
        for (int x = 0; x < size; ++x)
        {
            image.setPixel(x, y,
                qRgba(x * 255 / size,
                      y * 255 / size, 100, 255));
        }
    }

    return image.save(path);
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    QTemporaryDir tempDir;

    if (!tempDir.isValid())
    {
        std::cerr << "Cannot create temporary directory\n";
        return 1;
    }

    QString dir = tempDir.path();

    std::vector<int> jobCounts = {10, 20, 40, 80, 100};

    const int repetitions = 3;

    std::ofstream csv("results/thread_pool_benchmark.csv");

    if (!csv)
    {
        std::cerr << "Cannot open CSV file\n";
        return 1;
    }

    csv << "jobs,static_seconds,dynamic_seconds\n";
    csv << std::fixed << std::setprecision(6);

    ThreadPool pool(4, 6);

    if (!pool.start())
    {
        std::cerr << "Cannot start thread pool\n";
        return 1;
    }

    std::cout << "Creating benchmark images...\n";

    for (int i = 0; i < 100; ++i)
    {
        int size = (i % 5 < 2) ? 600 : 150;

        QString path =
            dir + QString("/input_%1.png").arg(i);

        if (!createImage(path, size))
        {
            std::cerr << "Image creation failed\n";
            pool.shutdown();
            return 1;
        }
    }

    std::cout << "\nTHREAD POOL PERFORMANCE BENCHMARK\n";
    std::cout << "Workers: 4\n";
    std::cout << "Repetitions: 3\n\n";

    for (int count : jobCounts)
    {
        double staticTotal = 0.0;
        double dynamicTotal = 0.0;

        for (int rep = 0; rep < repetitions; ++rep)
        {
            for (int pass = 0; pass < 2; ++pass)
            {
                bool isStatic = ((rep + pass) % 2 == 0);

                SchedulingMode mode =
                    isStatic ? SchedulingMode::Static
                             : SchedulingMode::Dynamic;

                QString label =
                    isStatic ? "static" : "dynamic";

                std::vector<JobDescriptor> jobs;

                for (int i = 0; i < count; ++i)
                {
                    JobDescriptor job;

                    job.jobId =
                        QString("job-%1-%2-%3-%4")
                        .arg(count).arg(rep)
                        .arg(label).arg(i);

                    job.inputPath =
                        dir + QString("/input_%1.png").arg(i);

                    job.outputPath =
                        dir + QString("/out_%1_%2_%3_%4.png")
                        .arg(count).arg(rep)
                        .arg(label).arg(i);

                    job.submittedOrder =
                        static_cast<quint64>(i);

                    switch (i % 3)
                    {
                    case 0:
                        job.operation = ImageOperation::Grayscale;
                        job.parameter = 0;
                        break;

                    case 1:
                        job.operation = ImageOperation::Brightness;
                        job.parameter = 40;
                        break;

                    default:
                        job.operation = ImageOperation::Blur;
                        job.parameter = 2;
                        break;
                    }

                    jobs.push_back(job);
                }

                BatchReport report =
                    runImageJobs(pool, jobs, mode);

                if (!report.accepted ||
                    report.failed != 0 ||
                    report.succeeded != jobs.size())
                {
                    std::cerr << "Benchmark failed\n";
                    pool.shutdown();
                    return 1;
                }

                if (isStatic)
                    staticTotal += report.totalSeconds;
                else
                    dynamicTotal += report.totalSeconds;
            }
        }

        double staticAverage = staticTotal / repetitions;
        double dynamicAverage = dynamicTotal / repetitions;

        csv << count << ","
            << staticAverage << ","
            << dynamicAverage << "\n";

        std::cout << std::fixed << std::setprecision(6);

        std::cout << "Jobs: " << count
                  << " | Static: " << staticAverage << " s"
                  << " | Dynamic: " << dynamicAverage << " s"
                  << std::endl;
    }

    pool.shutdown();

    csv.close();

    std::cout << "\nBENCHMARK COMPLETED SUCCESSFULLY\n";

    std::cout << "Results saved to:\n";
    std::cout << "results/thread_pool_benchmark.csv\n";

    return 0;
}
