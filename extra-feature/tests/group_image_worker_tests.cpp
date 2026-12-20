#include "modules/group_control/process_group.h"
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
#include <cerrno>
#include <unistd.h>
#include <sys/wait.h>

using namespace g9::group;
using namespace g9::process;
using namespace std::chrono_literals;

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

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    if (!ProcessSignals::install(false))
        return 1;

    QTemporaryDir directory;

    if (!directory.isValid())
        return 1;

    QString input = directory.filePath("input.png");

    QImage image(1600, 1600, QImage::Format_RGBA8888);
    image.fill(QColor(180, 90, 40));

    if (!image.save(input))
        return 1;

    std::vector<g9::ipc::JobDescriptor> jobs;

    for (int i = 0; i < 30; ++i)
    {
        jobs.push_back({
            QString("job_%1").arg(i),
            input,
            directory.filePath(
                QString("output_%1.png").arg(i)),
            g9::ipc::ImageOperation::Blur,
            5,
            static_cast<quint64>(i)
        });
    }

    ProcessGroup group;
    std::string error;

    if (!group.start(&error))
    {
        std::cerr << error << std::endl;
        return 1;
    }

    const pid_t pgid = group.pgid();

    ProcessScheduler scheduler(
        QCoreApplication::applicationDirPath()
            + "/image_worker",
        3,
        pgid);

    ProcessBatchReport report;
    std::atomic<bool> finished{false};

    std::thread background([&]()
    {
        report = scheduler.runBatch(
            jobs, SchedulingMode::FCFS);

        finished.store(true);
    });

    bool passed = true;

    auto check = [&](bool condition, const char *message)
    {
        std::cout << (condition ? "PASS: " : "FAIL: ")
                  << message << std::endl;

        if (!condition)
            passed = false;
    };

    std::vector<pid_t> workers;

    for (int i = 0; i < 1000 && !finished.load(); ++i)
    {
        workers.clear();

        for (const auto &active : scheduler.activeResults())
        {
            pid_t pid = active.execution.workerPid;

            if (pid > 1 && getpgid(pid) == pgid)
                workers.push_back(pid);
        }

        if (workers.size() >= 2)
            break;

        std::this_thread::sleep_for(5ms);
    }

    std::cout << "Worker group PGID: "
              << pgid << std::endl;

    for (pid_t pid : workers)
    {
        std::cout << "Image worker PID: "
                  << pid << std::endl;
    }

    check(workers.size() >= 2,
          "Multiple image workers joined same group");

    if (passed)
    {
        check(group.pause(&error),
              "Group pause signal sent");

        std::this_thread::sleep_for(100ms);

        int stopped = 0;

        for (pid_t pid : workers)
        {
            if (processState(pid) == 'T')
                ++stopped;
        }

        check(stopped >= 2,
              "Multiple actual image workers stopped");

        check(group.resume(&error),
              "Group resume signal sent");

        std::this_thread::sleep_for(100ms);

        bool resumed = true;

        for (pid_t pid : workers)
        {
            if (processState(pid) == 'T')
                resumed = false;
        }

        check(resumed,
              "Image workers resumed or completed");
    }

    scheduler.requestStop();

    check(group.cancel(&error),
          "Group cancellation signal sent");

    background.join();

    bool allReaped = true;
    int started = 0;

    for (const auto &result : report.results)
    {
        if (!result.execution.started)
            continue;

        ++started;

        if (!result.execution.reaped)
            allReaped = false;

        errno = 0;

        if (waitpid(result.execution.workerPid,
                    nullptr, WNOHANG) != -1 ||
            errno != ECHILD)
        {
            allReaped = false;
        }
    }

    group.cleanup();

    check(started >= 2 && allReaped,
          "All started image workers reaped");

    check(scheduler.snapshot().active == 0,
          "No active scheduler workers remaining");

    std::cout << "Submitted jobs: "
              << jobs.size() << std::endl;

    std::cout << "Successful jobs: "
              << report.succeeded << std::endl;

    std::cout << "Started workers: "
              << started << std::endl;

    if (passed)
    {
        std::cout
            << "ALL GROUP IMAGE WORKER TESTS PASSED"
            << std::endl;
    }

    return passed ? 0 : 1;
}
