#include "modules/integration/integrated_pipeline.h"
#include "modules/process/process_signals.h"

#include <QCoreApplication>
#include <QTemporaryDir>
#include <QImage>
#include <QDir>

#include <atomic>
#include <chrono>
#include <thread>
#include <iostream>
#include <fstream>
#include <cstdlib>
#include <cerrno>
#include <sys/wait.h>
#include <unistd.h>

using namespace g9;
using namespace std::chrono_literals;

void require(bool condition, const char *message)
{
    if (!condition)
    {
        std::cerr << "FAIL: " << message << '\n';
        std::exit(1);
    }

    std::cout << "PASS: " << message << std::endl;
}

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

    process::ProcessSignals::install(false);

    QTemporaryDir temporary;

    require(temporary.isValid(),
            "Temporary directory created");

    QStringList images;

    QImage image(800, 800, QImage::Format_RGB32);
    image.fill(qRgb(100, 120, 140));

    for (int i = 0; i < 40; ++i)
    {
        QString path = temporary.filePath(
            QString("input_%1.png").arg(i));

        if (!image.save(path))
            return 1;

        images.append(path);
    }

    const QStringList stages = {
        "MODULE 1:",
        "MODULE 2:",
        "MODULE 3:"
    };

    for (const QString &stage : stages)
    {
        std::cout << "\nTesting "
                  << stage.toStdString()
                  << std::endl;

        integration::IntegratedPipeline pipeline;
        integration::IntegratedReport report;

        std::atomic<bool> reached{false};
        std::atomic<bool> finished{false};

        std::thread worker([&]()
        {
            report = pipeline.run(
                images,
                temporary.path(),
                QCoreApplication::applicationDirPath(),
                [&](const QString &message)
                {
                    if (message.startsWith(stage))
                        reached.store(true);
                });

            finished.store(true);
        });

        for (int i = 0;
             i < 4500 && !reached.load()
             && !finished.load(); ++i)
        {
            std::this_thread::sleep_for(10ms);
        }

        bool stageReached = reached.load();
        pid_t pgid = pipeline.processGroupId();

        bool paused = stageReached && pipeline.pause();

        std::this_thread::sleep_for(150ms);

        bool stopped =
            pgid > 1 && processState(pgid) == 'T';

        bool remainedPaused =
            pipeline.groupState() ==
            group::GroupState::Paused &&
            !finished.load();

        bool resumed = pipeline.resume();

        std::this_thread::sleep_for(100ms);

        bool running =
            processState(pgid) != 'T';

        bool pausedAgain = pipeline.pause();

        pipeline.requestStop();

        worker.join();

        require(stageReached, "Target module reached");

        require(pgid > 1 && pgid != getpgrp(),
                "Dedicated process group created");

        require(paused, "Pause accepted");

        require(stopped, "Group leader stopped by SIGSTOP");

        require(remainedPaused, "Pipeline remains paused");

        require(resumed, "Resume accepted");

        require(running, "Group leader resumed");

        require(pausedAgain, "Second pause accepted");

        require(report.cancelled,
                "Cancellation while paused completed");

        require(!report.summaryReceived,
                "Cancelled pipeline did not report success");

        require(pipeline.processGroupId() <= 0,
                "Process group cleaned up");

        errno = 0;

        require(waitpid(pgid, nullptr, WNOHANG) == -1 &&
                errno == ECHILD,
                "Group leader reaped");
    }

    std::cout << "\nALL INTEGRATED GROUP TESTS PASSED\n";

    return 0;
}
