#include "modules/process/process_signals.h"

#include <iostream>
#include <atomic>
#include <thread>
#include <chrono>
#include <cerrno>
#include <signal.h>
#include <sys/wait.h>
#include <unistd.h>

using namespace g9::process;

int failures = 0;

void expect(bool condition, const char *message)
{
    if (condition)
    {
        std::cout << "PASS: "
                  << message << '\n';
    }
    else
    {
        std::cerr << "FAIL: "
                  << message << '\n';

        ++failures;
    }
}

int main()
{
    ProcessSignals::reset();

    if (!ProcessSignals::install())
    {
        std::cerr
            << "Could not install signal handlers\n";

        return 1;
    }

    expect(
        true,
        "Signal handlers installed");

    std::atomic<bool> monitoring{true};

    std::atomic<bool> notificationReceived{false};

    std::thread monitor([&]()
    {
        while (monitoring.load())
        {
            if (ProcessSignals::takeChildNotification())
            {
                notificationReceived.store(true);
            }

            std::this_thread::sleep_for(
                std::chrono::milliseconds(10));
        }
    });

    const pid_t child = fork();

    if (child == 0)
    {
        _exit(0);
    }

    expect(
        child > 0,
        "Child process created");

    if (child > 0)
    {
        int status = 0;

        pid_t result;

        do
        {
            result = waitpid(child, &status, 0);
        }
        while (result < 0 && errno == EINTR);

        expect(
            result == child,
            "Child process successfully reaped");

        expect(
            result == child &&
            WIFEXITED(status) &&
            WEXITSTATUS(status) == 0,
            "Child exited normally");
    }

    for (int i = 0;
         i < 200 &&
         !notificationReceived.load();
         ++i)
    {
        std::this_thread::sleep_for(
            std::chrono::milliseconds(10));
    }

    expect(
        notificationReceived.load(),
        "Monitoring thread received SIGCHLD");

    monitoring.store(false);

    monitor.join();

    expect(
        true,
        "Monitoring thread joined successfully");

    expect(
        !ProcessSignals::shutdownRequested(),
        "Shutdown initially not requested");

    kill(getpid(), SIGINT);

    for (int i = 0;
         i < 100 &&
         !ProcessSignals::shutdownRequested();
         ++i)
    {
        std::this_thread::sleep_for(
            std::chrono::milliseconds(10));
    }

    expect(
        ProcessSignals::shutdownRequested(),
        "SIGINT shutdown request detected");

    ProcessSignals::reset();

    expect(
        !ProcessSignals::shutdownRequested(),
        "Signal flags reset successfully");

    if (failures != 0)
    {
        std::cerr
            << failures
            << " signal tests failed\n";

        return 1;
    }

    std::cout
        << "\nAll process signal tests passed.\n";

    return 0;
}
