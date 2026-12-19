#include "modules/group_control/process_group.h"
#include "modules/group_control/execution_control.h"
#include "modules/process/process_scheduler.h"
#include "modules/process/process_signals.h"

#include <QCoreApplication>
#include <QTemporaryDir>
#include <QImage>
#include <QColor>

#include <iostream>
#include <fstream>
#include <thread>
#include <chrono>
#include <atomic>
#include <vector>
#include <iomanip>
#include <unistd.h>

using namespace g9::group;
using namespace g9::process;
using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;

char processState(pid_t pid)
{
    std::ifstream file(
        "/proc/" + std::to_string(pid) + "/status");

    std::string line;

    while (std::getline(file, line))
    {
        if (line.rfind("State:", 0) == 0)
        {
            auto pos = line.find_first_not_of(" \t", 6);

            if (pos != std::string::npos)
                return line[pos];
        }
    }

    return '?';
}

bool waitForState(
    const std::vector<pid_t> &workers,
    bool paused)
{
    auto deadline = Clock::now() + 2s;

    while (Clock::now() < deadline)
    {
        bool ready = true;

        for (pid_t pid : workers)
        {
            char state = processState(pid);

            if (paused)
            {
                if (state != 'T')
                    ready = false;
            }
            else
            {
                if (state == 'T')
                    ready = false;
            }
        }

        if (ready)
            return true;

        std::this_thread::sleep_for(100us);
    }

    return false;
}

double elapsedMs(Clock::time_point start)
{
    return std::chrono::duration<
        double, std::milli>(
        Clock::now() - start).count();
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    if (!ProcessSignals::install(false))
        return 1;

    QTemporaryDir directory;

    if (!directory.isValid())
        return 1;

    QImage image(
        1600, 1600,
        QImage::Format_RGBA8888);

    image.fill(QColor(180, 90, 40));

    QString input = directory.filePath("input.png");

    if (!image.save(input))
        return 1;

    std::ofstream csv(
        "results/group_control_benchmark.csv");

    if (!csv)
        return 1;

    csv << "active_workers,pause_ms,resume_ms\n";
    csv << std::fixed << std::setprecision(6);

    for (int count : {1, 2, 3, 4, 6, 8})
    {
        double pauseTotal = 0;
        double resumeTotal = 0;

        const int repetitions = 5;

        for (int rep = 0; rep < repetitions; ++rep)
        {
            ProcessGroup group;
            ExecutionControl control;

            if (!group.start())
                return 1;

            ProcessScheduler scheduler(
                QCoreApplication::applicationDirPath()
                    + "/image_worker",
                count,
                group.pgid(),
                &control);

            std::vector<g9::ipc::JobDescriptor> jobs;

            for (int i = 0; i < count * 5; ++i)
            {
                jobs.push_back({
                    QString("job_%1").arg(i),
                    input,
                    directory.filePath(
                        QString("out_%1_%2_%3.png")
                            .arg(count)
                            .arg(rep)
                            .arg(i)),
                    g9::ipc::ImageOperation::Blur,
                    5,
                    static_cast<quint64>(i)
                });
            }

            std::atomic<bool> finished{false};
            ProcessBatchReport report;

            std::thread background([&]()
            {
                report = scheduler.runBatch(
                    jobs, SchedulingMode::FCFS);

                finished.store(true);
            });

            std::vector<pid_t> workers;

            auto deadline = Clock::now() + 5s;

            while (Clock::now() < deadline &&
                   !finished.load())
            {
                workers.clear();

                for (const auto &active :
                     scheduler.activeResults())
                {
                    pid_t pid =
                        active.execution.workerPid;

                    char state = processState(pid);

                    if (pid > 1 &&
                        getpgid(pid) == group.pgid() &&
                        state != '?' &&
                        state != 'Z' &&
                        state != 'X')
                    {
                        workers.push_back(pid);
                    }
                }

                if (workers.size() ==
                    static_cast<size_t>(count))
                    break;

                std::this_thread::sleep_for(1ms);
            }

            bool ok = workers.size() ==
                static_cast<size_t>(count);

            double pauseMs = 0;
            double resumeMs = 0;

            if (ok)
            {
                auto start = Clock::now();

                ok = control.pause() &&
                     group.pause() &&
                     waitForState(workers, true);

                pauseMs = elapsedMs(start);
            }

            if (ok)
            {
                std::this_thread::sleep_for(50ms);

                auto start = Clock::now();

                ok = group.resume() &&
                     control.resume() &&
                     waitForState(workers, false);

                resumeMs = elapsedMs(start);
            }

            scheduler.requestStop();
            control.cancel();
            group.cancel();

            background.join();
            group.cleanup();

            for (const auto &result : report.results)
            {
                if (result.execution.started &&
                    !result.execution.reaped)
                    ok = false;
            }

            if (!ok)
            {
                std::cerr
                    << "Measurement failed for "
                    << count << " workers\n";

                return 1;
            }

            pauseTotal += pauseMs;
            resumeTotal += resumeMs;

            std::cout
                << "Workers: " << count
                << " | Run: " << rep + 1
                << " | Pause: " << pauseMs << " ms"
                << " | Resume: " << resumeMs << " ms"
                << std::endl;
        }

        csv << count << ","
            << pauseTotal / repetitions << ","
            << resumeTotal / repetitions << "\n";

        csv.flush();
    }

    std::cout
        << "\nGROUP CONTROL BENCHMARK COMPLETED\n";

    return 0;
}
