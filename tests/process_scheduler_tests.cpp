#include "modules/process/process_signals.h"
#include "modules/process/process_scheduler.h"

#include <QCoreApplication>
#include <QTemporaryDir>
#include <QImage>
#include <QFile>

#include <iostream>
#include <vector>
#include <cerrno>
#include <sys/wait.h>

using namespace g9::process;

int failures = 0;

void expect(bool condition, const char *message)
{
    if (condition)
    {
        std::cout << "PASS: " << message << '\n';
    }
    else
    {
        std::cerr << "FAIL: " << message << '\n';
        ++failures;
    }
}

int main(int argc, char *argv[])
{
    if (!g9::process::ProcessSignals::install())
        return 1;

    QCoreApplication app(argc, argv);

    QTemporaryDir directory;

    if (!directory.isValid())
        return 1;

    const QString workerPath =
        QCoreApplication::applicationDirPath()
        + "/image_worker";

    std::vector<g9::ipc::JobDescriptor> jobs;

    const int sizes[] = {
        800, 100, 600, 200, 400, 300
    };

    for (int i = 0; i < 6; ++i)
    {
        const QString input =
            directory.filePath(
                QString("input_%1.png").arg(i));

        QImage image(
            sizes[i],
            sizes[i],
            QImage::Format_RGBA8888);

        image.fill(QColor(180, 90, 40));

        expect(
            image.save(input),
            "Input image created");

        jobs.push_back({
            QString("job_%1").arg(i),
            input,
            directory.filePath(
                QString("fcfs_%1.png").arg(i)),
            g9::ipc::ImageOperation::Grayscale,
            0,
            1
        });
    }

    const auto fcfsOrder =
        orderJobs(jobs, SchedulingMode::FCFS);

    expect(
        fcfsOrder.front().job.jobId == "job_0",
        "FCFS preserves submission order");

    const auto sjfOrder =
        orderJobs(jobs, SchedulingMode::SJF);

    expect(
        sjfOrder.front().job.jobId == "job_1",
        "SJF selects shortest estimated job");

    bool sorted = true;

    for (std::size_t i = 1;
         i < sjfOrder.size(); ++i)
    {
        if (sjfOrder[i - 1].estimatedCost >
            sjfOrder[i].estimatedCost)
        {
            sorted = false;
        }
    }

    expect(sorted, "SJF workload order is correct");

    ProcessScheduler scheduler(workerPath, 3);

    const auto fcfs =
        scheduler.runBatch(
            jobs, SchedulingMode::FCFS);

    expect(
        fcfs.error.isEmpty(),
        "FCFS scheduler reports no error");

    expect(
        fcfs.succeeded == 6,
        "FCFS processes all six images");

    expect(
        fcfs.failed == 0,
        "FCFS has no failed jobs");

    expect(
        fcfs.peakActiveWorkers >= 2 &&
        fcfs.peakActiveWorkers <= 3,
        "Concurrent worker limit respected");

    bool fcfsDispatchCorrect =
        fcfs.dispatchOrder.size() == jobs.size();

    if (fcfsDispatchCorrect)
    {
        for (std::size_t i = 0;
             i < jobs.size(); ++i)
        {
            if (fcfs.dispatchOrder[i] != jobs[i].jobId)
                fcfsDispatchCorrect = false;
        }
    }

    expect(
        fcfsDispatchCorrect,
        "FCFS dispatch order is correct");

    for (const auto &result : fcfs.results)
    {
        expect(
            result.execution.started &&
            result.execution.reaped,
            "Child process started and reaped");

        expect(
            QFile::exists(result.outputPath),
            "Output image exists");

        int status = 0;
        errno = 0;

        const auto pid = waitpid(
            static_cast<pid_t>(
                result.execution.workerPid),
            &status,
            WNOHANG);

        expect(
            pid == -1 && errno == ECHILD,
            "No unreaped child process");
    }

    for (int i = 0; i < 6; ++i)
    {
        jobs[i].outputPath =
            directory.filePath(
                QString("sjf_%1.png").arg(i));
    }

    const auto sjf =
        scheduler.runBatch(
            jobs, SchedulingMode::SJF);

    expect(
        sjf.error.isEmpty(),
        "SJF scheduler reports no error");

    expect(
        sjf.succeeded == 6,
        "SJF processes all six images");

    expect(
        sjf.failed == 0,
        "SJF has no failed jobs");

    expect(
        !sjf.dispatchOrder.empty() &&
        sjf.dispatchOrder.front() == "job_1",
        "SJF dispatches shortest job first");

    const auto state = scheduler.snapshot();

    expect(
        state.active == 0 &&
        state.queued == 0 &&
        state.completed == 6,
        "Final scheduler statistics are correct");

    std::cout << "\nFCFS batch time: "
              << fcfs.totalSeconds
              << " seconds\n";

    std::cout << "SJF batch time: "
              << sjf.totalSeconds
              << " seconds\n";

    std::cout << "FCFS total completion time: "
              << fcfs.totalCompletionSeconds
              << " seconds\n";

    std::cout << "SJF total completion time: "
              << sjf.totalCompletionSeconds
              << " seconds\n";

    std::cout << "Peak active workers: "
              << sjf.peakActiveWorkers
              << '\n';

    auto badJob = jobs.front();

    badJob.inputPath =
        directory.filePath("missing.png");

    badJob.outputPath =
        directory.filePath("failed.png");

    const auto failed =
        scheduler.runBatch(
            {badJob}, SchedulingMode::FCFS);

    expect(
        failed.failed == 1 &&
        failed.succeeded == 0,
        "Missing input failure handled");

    if (failures != 0)
    {
        std::cerr << failures
                  << " scheduler tests failed.\n";

        return 1;
    }

    std::cout
        << "\nAll process scheduler tests passed.\n";

    return 0;
}
