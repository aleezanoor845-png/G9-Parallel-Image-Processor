#include "modules/group_control/process_group.h"

#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/wait.h>
#include <cerrno>
#include <cstring>

namespace g9::group
{

namespace
{

bool fail(std::string *error, const std::string &message)
{
    if (error)
        *error = message;

    return false;
}

bool safeGroup(pid_t pid)
{
    return pid > 1 &&
           pid != getpgrp() &&
           getpgid(pid) == pid;
}

}

ProcessGroup::~ProcessGroup()
{
    cleanup();
}

bool ProcessGroup::start(std::string *error)
{
    std::lock_guard<std::mutex> lock(mutex_);

    if (leader_ > 0)
        return fail(error, "Group already exists");

    int readyPipe[2];

    if (pipe2(readyPipe, O_CLOEXEC) != 0)
        return fail(error, strerror(errno));

    pid_t child = fork();

    if (child < 0)
    {
        const int savedError = errno;
        close(readyPipe[0]);
        close(readyPipe[1]);
        return fail(error, strerror(savedError));
    }

    if (child == 0)
    {
        close(readyPipe[0]);

        if (setpgid(0, 0) != 0)
            _exit(120);

        struct sigaction action {};
        action.sa_handler = SIG_DFL;
        sigemptyset(&action.sa_mask);

        sigaction(SIGTERM, &action, nullptr);
        sigaction(SIGINT, &action, nullptr);

        sigset_t signals;
        sigemptyset(&signals);
        sigaddset(&signals, SIGTERM);
        sigaddset(&signals, SIGINT);
        sigprocmask(SIG_UNBLOCK, &signals, nullptr);

        const char ready = 'R';
        ssize_t written;

        do
        {
            written = write(readyPipe[1], &ready, 1);
        }
        while (written < 0 && errno == EINTR);

        close(readyPipe[1]);

        if (written != 1)
            _exit(121);

        while (true)
            ::pause();
    }

    close(readyPipe[1]);

    char ready = 0;
    ssize_t received;

    do
    {
        received = read(readyPipe[0], &ready, 1);
    }
    while (received < 0 && errno == EINTR);

    close(readyPipe[0]);

    if (received != 1 || ready != 'R')
    {
        kill(child, SIGKILL);

        while (waitpid(child, nullptr, 0) < 0 &&
               errno == EINTR)
        {
        }

        return fail(error, "Group startup handshake failed");
    }

    if (setpgid(child, child) != 0 &&
        getpgid(child) != child)
    {
        kill(child, SIGKILL);

        while (waitpid(child, nullptr, 0) < 0 &&
               errno == EINTR)
        {
        }

        return fail(error, "Cannot create process group");
    }

    if (!safeGroup(child))
    {
        kill(child, SIGKILL);

        while (waitpid(child, nullptr, 0) < 0 &&
               errno == EINTR)
        {
        }

        return fail(error, "Unsafe process group");
    }

    leader_ = child;
    state_ = GroupState::Running;

    return true;
}

bool ProcessGroup::pause(std::string *error)
{
    std::lock_guard<std::mutex> lock(mutex_);

    if (state_ != GroupState::Running ||
        !safeGroup(leader_))
        return fail(error, "No running group");

    if (killpg(leader_, SIGSTOP) != 0)
        return fail(error, strerror(errno));

    state_ = GroupState::Paused;

    return true;
}

bool ProcessGroup::resume(std::string *error)
{
    std::lock_guard<std::mutex> lock(mutex_);

    if (state_ != GroupState::Paused ||
        !safeGroup(leader_))
        return fail(error, "No paused group");

    if (killpg(leader_, SIGCONT) != 0)
        return fail(error, strerror(errno));

    state_ = GroupState::Running;

    return true;
}

bool ProcessGroup::cancel(std::string *error)
{
    std::lock_guard<std::mutex> lock(mutex_);

    if (state_ == GroupState::Cancelled)
        return true;

    if (!safeGroup(leader_))
        return fail(error, "No safe process group");

    if (killpg(leader_, SIGTERM) != 0)
        return fail(error, strerror(errno));

    if (state_ == GroupState::Paused)
    {
        if (killpg(leader_, SIGCONT) != 0 &&
            errno != ESRCH)
            return fail(error, strerror(errno));
    }

    state_ = GroupState::Cancelled;

    return true;
}

void ProcessGroup::cleanup()
{
    std::lock_guard<std::mutex> lock(mutex_);

    if (leader_ <= 0)
        return;

    if (safeGroup(leader_))
    {
        killpg(leader_, SIGTERM);
        killpg(leader_, SIGCONT);
    }

    kill(leader_, SIGKILL);

    while (waitpid(leader_, nullptr, 0) < 0 &&
           errno == EINTR)
    {
    }

    leader_ = -1;
    state_ = GroupState::Idle;
}

pid_t ProcessGroup::pgid() const
{
    std::lock_guard<std::mutex> lock(mutex_);

    return leader_;
}

GroupState ProcessGroup::state() const
{
    std::lock_guard<std::mutex> lock(mutex_);

    return state_;
}

} // namespace g9::group
