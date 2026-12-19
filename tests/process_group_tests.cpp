#include "modules/group_control/process_group.h"

#include <iostream>
#include <stdexcept>
#include <chrono>
#include <thread>
#include <fstream>
#include <string>

#include <unistd.h>
#include <signal.h>
#include <sys/wait.h>
#include <cerrno>

using namespace g9::group;

void require(bool condition, const std::string &message)
{
    if (!condition)
        throw std::runtime_error(message);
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

bool waitForState(pid_t pid, char expected)
{
    for (int i = 0; i < 200; ++i)
    {
        if (processState(pid) == expected)
            return true;

        std::this_thread::sleep_for(
            std::chrono::milliseconds(10));
    }

    return false;
}

int main()
{
    try
    {
        ProcessGroup group;

        std::string error;

        require(group.start(&error),
                "Group creation failed: " + error);

        pid_t pgid = group.pgid();

        require(pgid > 1, "Invalid PGID");

        require(pgid != getpgrp(),
                "Controller is inside worker group");

        require(getpgid(pgid) == pgid,
                "Incorrect process group");

        require(waitForState(pgid, 'S'),
                "Group leader did not become ready");

        std::cout
            << "PASS: Dedicated process group created"
            << std::endl;

        std::cout
            << "Controller PGID: " << getpgrp()
            << std::endl;

        std::cout
            << "Worker PGID: " << pgid
            << std::endl;

        require(group.pause(&error),
                "Pause failed");

        require(waitForState(pgid, 'T'),
                "Process was not actually stopped");

        require(group.state() == GroupState::Paused,
                "Incorrect paused state");

        std::cout
            << "PASS: SIGSTOP verified using /proc"
            << std::endl;

        require(group.resume(&error),
                "Resume failed");

        require(waitForState(pgid, 'S'),
                "Process did not resume");

        require(group.state() == GroupState::Running,
                "Incorrect running state");

        std::cout
            << "PASS: SIGCONT verified using /proc"
            << std::endl;

        require(group.pause(&error),
                "Second pause failed");

        require(waitForState(pgid, 'T'),
                "Second pause not confirmed");

        require(group.cancel(&error),
                "Cancellation failed");

        require(waitForState(pgid, 'Z'),
                "SIGTERM did not terminate leader");

        require(group.state() == GroupState::Cancelled,
                "Incorrect cancellation state");

        std::cout
            << "PASS: Paused group terminated with SIGTERM"
            << std::endl;

        group.cleanup();

        require(group.pgid() == -1,
                "PGID was not reset");

        errno = 0;

        require(waitpid(pgid, nullptr, WNOHANG) == -1 &&
                errno == ECHILD,
                "Group leader was not reaped");

        std::cout
            << "PASS: Group leader reaped successfully"
            << std::endl;

        std::cout
            << "ALL PROCESS GROUP TESTS PASSED"
            << std::endl;

        return 0;
    }
    catch (const std::exception &exception)
    {
        std::cerr
            << "FAIL: " << exception.what()
            << std::endl;

        return 1;
    }
}
