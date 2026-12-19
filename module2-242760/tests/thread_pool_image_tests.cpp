#include <QColor>
#include <QDir>
#include <QImage>
#include <QTemporaryDir>

#include <cstdio>
#include <vector>

#include "common/image_processing.h"
#include "modules/thread_pool/image_batch_runner.h"
#include "modules/thread_pool/thread_pool.h"

using namespace g9::threadpool;
using g9::ipc::ImageOperation;
using g9::ipc::JobDescriptor;

namespace
{
int failures = 0;

void check(bool condition, const char *what)
{
    std::printf("  [%s] %s\n",
                condition ? "PASS" : "FAIL", what);

    if (!condition)
    {
        ++failures;
    }
}

bool makeImage(const QString &path, int size)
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

std::vector<JobDescriptor> makeJobs(
    const QString &dir,
    const QString &tag,
    int count)
{
    std::vector<JobDescriptor> jobs;

    for (int i = 0; i < count; ++i)
    {
        JobDescriptor job;

        job.jobId =
            QStringLiteral("job-%1-%2").arg(tag).arg(i);

        job.inputPath =
            dir + QStringLiteral("/in_%1.png").arg(i);

        job.outputPath =
            dir + QStringLiteral("/out_%1_%2.png").arg(tag).arg(i);

        job.submittedOrder = static_cast<quint64>(i);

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

    return jobs;
}

void runMode(ThreadPool &pool,
             const QString &dir,
             SchedulingMode mode,
             const char *label)
{
    std::printf("Mode: %s\n", label);

    const QString tag = QString::fromLatin1(label);

    const std::vector<JobDescriptor> jobs =
        makeJobs(dir, tag, 12);

    const BatchReport report =
        runImageJobs(pool, jobs, mode);

    check(report.accepted,
          "pool accepted the batch");

    check(report.succeeded == 12 && report.failed == 0,
          "all 12 image jobs succeeded");

    std::printf("  total time: %.3f s\n",
                report.totalSeconds);

    bool outputsOk = true;

    for (std::size_t i = 0; i < jobs.size(); ++i)
    {
        QImage out(jobs[i].outputPath);
        QImage in(jobs[i].inputPath);

        if (out.isNull() || out.size() != in.size())
        {
            outputsOk = false;
            continue;
        }

        if (jobs[i].operation == ImageOperation::Grayscale)
        {
            const QColor c = out.pixelColor(
                out.width() / 2, out.height() / 2);

            if (c.red() != c.green() ||
                c.green() != c.blue())
            {
                outputsOk = false;
            }
        }
        else if (jobs[i].operation == ImageOperation::Brightness)
        {
            const QColor before = in.pixelColor(10, 10);
            const QColor after = out.pixelColor(10, 10);

            if (after.blue() != qMin(255, before.blue() + 40))
            {
                outputsOk = false;
            }
        }
    }

    check(outputsOk,
          "output files exist, same size, grayscale/brightness look correct");
}

} // namespace

int main()
{
    std::puts("Thread pool + real image tests");

    QTemporaryDir tempDir;

    check(tempDir.isValid(),
          "temporary folder created");

    const QString dir = tempDir.path();

    for (int i = 0; i < 12; ++i)
    {
        const int size = (i % 4 == 0) ? 600 : 120;

        check(makeImage(
                  dir + QStringLiteral("/in_%1.png").arg(i),
                  size),
              "test image written");
    }

    ThreadPool pool(4, 6);

    check(pool.start(), "pool starts");

    runMode(pool, dir,
            SchedulingMode::Dynamic, "dynamic");

    runMode(pool, dir,
            SchedulingMode::Static, "static");

    std::puts("Failure case: missing input file");

    {
        JobDescriptor job;

        job.jobId = QStringLiteral("bad-1");

        job.inputPath =
            dir + QStringLiteral("/does_not_exist.png");

        job.outputPath =
            dir + QStringLiteral("/bad_out.png");

        const BatchReport report =
            runImageJobs(pool, {job}, SchedulingMode::Dynamic);

        check(report.failed == 1 &&
              !report.results[0].error.isEmpty(),
              "missing file reported as failed");
    }

    pool.shutdown();

    if (failures == 0)
    {
        std::puts("ALL THREAD POOL IMAGE TESTS PASSED");
        return 0;
    }

    std::printf("%d CHECK(S) FAILED\n", failures);

    return 1;
}
