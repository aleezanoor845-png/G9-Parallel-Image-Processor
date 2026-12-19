#include "process_job_runner.h"

#include <QByteArray>
#include <QJsonObject>

#include <cerrno>
#include <chrono>
#include <cstring>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

namespace g9::process
{
namespace
{

QString systemError(const QString &operation, int errorNumber)
{
    return QStringLiteral("%1: %2")
        .arg(operation, QString::fromLocal8Bit(std::strerror(errorNumber)));
}

bool setCloseOnExec(int descriptor)
{
    const int flags = fcntl(descriptor, F_GETFD);
    return flags >= 0 && fcntl(descriptor, F_SETFD, flags | FD_CLOEXEC) >= 0;
}

bool writeFrameWithoutSigpipe(int descriptor,
                              const QByteArray &frame,
                              QString *error)
{
    sigset_t sigpipeSet;
    sigset_t previousSet;
    sigset_t pendingSet;

    sigemptyset(&sigpipeSet);
    sigaddset(&sigpipeSet, SIGPIPE);

    const int maskError = pthread_sigmask(SIG_BLOCK, &sigpipeSet, &previousSet);
    if (maskError != 0)
    {
        if (error != nullptr)
            *error = systemError(QStringLiteral("Could not block SIGPIPE"), maskError);
        return false;
    }

    bool sigpipeWasPending = false;
    if (sigpending(&pendingSet) == 0)
        sigpipeWasPending = sigismember(&pendingSet, SIGPIPE) == 1;

    qsizetype written = 0;
    int writeError = 0;

    while (written < frame.size())
    {
        const ssize_t amount = ::write(
            descriptor,
            frame.constData() + written,
            static_cast<size_t>(frame.size() - written));

        if (amount > 0)
        {
            written += amount;
            continue;
        }

        if (amount < 0 && errno == EINTR)
            continue;

        writeError = amount == 0 ? EIO : errno;
        break;
    }

    if (writeError == EPIPE && !sigpipeWasPending)
    {
        const timespec noWait{0, 0};
        while (sigtimedwait(&sigpipeSet, nullptr, &noWait) < 0 && errno == EINTR)
        {
        }
    }

    const int restoreError =
        pthread_sigmask(SIG_SETMASK, &previousSet, nullptr);

    if (writeError != 0)
    {
        if (error != nullptr)
            *error = systemError(QStringLiteral("Could not send job to worker"), writeError);
        return false;
    }

    if (restoreError != 0)
    {
        if (error != nullptr)
            *error = systemError(QStringLiteral("Could not restore signal mask"), restoreError);
        return false;
    }

    return true;
}

bool drainFifo(int descriptor,
               QByteArray *pending,
               QVector<ipc::IpcMessage> *events,
               const QString &jobId,
               QString *error)
{
    char chunk[4096];

    while (true)
    {
        const ssize_t count = ::read(descriptor, chunk, sizeof(chunk));

        if (count > 0)
        {
            pending->append(chunk, static_cast<qsizetype>(count));

            while (true)
            {
                const qsizetype newline = pending->indexOf('\n');
                if (newline < 0)
                    break;

                const QByteArray frame = pending->left(newline + 1);
                pending->remove(0, newline + 1);

                const ipc::DecodeResult decoded = ipc::decodeMessage(frame);
                if (!decoded.ok())
                {
                    if (error != nullptr)
                        *error = decoded.error;
                    return false;
                }

                if (decoded.message.correlationId != jobId
                    || decoded.message.sender != ipc::Module::ProcessEngine
                    || decoded.message.recipient != ipc::Module::Coordinator
                    || (decoded.message.type != ipc::MessageType::JobProgress
                        && decoded.message.type != ipc::MessageType::JobResult))
                {
                    if (error != nullptr)
                    {
                        *error = QStringLiteral(
                            "FIFO contained an unexpected message for job '%1'.")
                                     .arg(jobId);
                    }
                    return false;
                }

                events->append(decoded.message);
            }

            if (pending->size() >= ipc::MaximumFrameBytes)
            {
                if (error != nullptr)
                    *error = QStringLiteral("FIFO message exceeded the frame limit.");
                return false;
            }

            continue;
        }

        if (count == 0)
            return true;
        if (errno == EINTR)
            continue;
        if (errno == EAGAIN || errno == EWOULDBLOCK)
            return true;

        if (error != nullptr)
            *error = systemError(QStringLiteral("Could not read process FIFO"), errno);
        return false;
    }
}

} // namespace

bool ExecutionResult::succeeded() const
{
    if (!started || !reaped || exitCode != 0 || terminatingSignal != 0
        || !error.isEmpty())
        return false;

    for (auto it = events.crbegin(); it != events.crend(); ++it)
    {
        if (it->type == ipc::MessageType::JobResult)
            return it->payload.value(QStringLiteral("success")).toBool();
    }

    return false;
}

ProcessJobRunner::ProcessJobRunner(
    QString workerExecutable,
    QString eventsFifoPath,
    pid_t processGroupId,
    group::ExecutionControl *control)
    : workerExecutable_(std::move(workerExecutable)),
      eventsFifoPath_(std::move(eventsFifoPath)),
      processGroupId_(processGroupId),
      control_(control)
{
}

ExecutionResult ProcessJobRunner::run(
    const ipc::JobDescriptor &job,
    const std::function<void(qint64)> &onStarted) const
{
    ExecutionResult result;

    QString validationError;
    if (!ipc::validateJobDescriptor(job, &validationError))
    {
        result.error = validationError;
        return result;
    }

    const QByteArray fifoPath = eventsFifoPath_.toLocal8Bit();
    struct stat fifoInfo {};
    if (fifoPath.isEmpty()
        || lstat(fifoPath.constData(), &fifoInfo) != 0
        || !S_ISFIFO(fifoInfo.st_mode))
    {
        result.error = QStringLiteral("The process events path is not an existing FIFO.");
        return result;
    }

    const int fifoDescriptor =
        open(fifoPath.constData(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fifoDescriptor < 0)
    {
        result.error = systemError(QStringLiteral("Could not open process FIFO"), errno);
        return result;
    }

    ipc::IpcMessage message;
    message.type = ipc::MessageType::JobSubmitted;
    message.sender = ipc::Module::Coordinator;
    message.recipient = ipc::Module::ProcessEngine;
    message.correlationId = job.jobId;
    message.payload.insert(QStringLiteral("job"), ipc::jobDescriptorToJson(job));
    message.payload.insert(QStringLiteral("event_fifo"), eventsFifoPath_);

    QString encodingError;
    const QByteArray frame = ipc::encodeMessage(message, &encodingError);
    if (frame.isEmpty())
    {
        close(fifoDescriptor);
        result.error = encodingError;
        return result;
    }

    const QByteArray workerPath = workerExecutable_.toLocal8Bit();
    if (workerPath.isEmpty())
    {
        close(fifoDescriptor);
        result.error = QStringLiteral("Worker executable path is empty.");
        return result;
    }

    int pipeDescriptors[2];
    if (pipe2(pipeDescriptors, O_CLOEXEC) != 0)
    {
        const int savedError = errno;
        close(fifoDescriptor);
        result.error = systemError(QStringLiteral("Could not create job pipe"), savedError);
        return result;
    }

    if (!setCloseOnExec(pipeDescriptors[0])
        || !setCloseOnExec(pipeDescriptors[1]))
    {
        const int savedError = errno;
        close(pipeDescriptors[0]);
        close(pipeDescriptors[1]);
        close(fifoDescriptor);
        result.error = systemError(QStringLiteral("Could not configure job pipe"), savedError);
        return result;
    }

    std::unique_lock<std::mutex> registrationLock;

    if (control_)
    {
        registrationLock = control_->acquireRunnable();

        if (!registrationLock.owns_lock())
        {
            close(pipeDescriptors[0]);
            close(pipeDescriptors[1]);
            close(fifoDescriptor);
            result.error = "Worker registration cancelled.";
            return result;
        }
    }

    if (processGroupId_ != 0 &&
        (processGroupId_ <= 1 ||
         processGroupId_ == getpgrp() ||
         getpgid(processGroupId_) != processGroupId_))
    {
        close(pipeDescriptors[0]);
        close(pipeDescriptors[1]);
        close(fifoDescriptor);
        result.error = "Invalid worker process group.";
        return result;
    }

    const auto startTime = std::chrono::steady_clock::now();
    const pid_t childPid = fork();

    if (childPid < 0)
    {
        const int savedError = errno;
        close(pipeDescriptors[0]);
        close(pipeDescriptors[1]);
        close(fifoDescriptor);
        result.error = systemError(QStringLiteral("Could not fork worker"), savedError);
        return result;
    }

    if (childPid == 0)
    {
        if (processGroupId_ > 0 &&
            setpgid(0, processGroupId_) != 0)
            _exit(125);

        close(pipeDescriptors[1]);

        if (dup2(pipeDescriptors[0], STDIN_FILENO) < 0)
            _exit(126);

        close(pipeDescriptors[0]);

        char *arguments[] = {
            const_cast<char *>(workerPath.constData()),
            nullptr
        };
        execv(workerPath.constData(), arguments);
        _exit(127);
    }

    if (processGroupId_ > 0)
    {
        if (setpgid(childPid, processGroupId_) != 0 &&
            getpgid(childPid) != processGroupId_)
        {
            kill(childPid, SIGKILL);

            pid_t reaped;
            do
            {
                reaped = waitpid(childPid, nullptr, 0);
            }
            while (reaped < 0 && errno == EINTR);

            close(pipeDescriptors[0]);
            close(pipeDescriptors[1]);
            close(fifoDescriptor);

            result.started = true;
            result.workerPid = childPid;
            result.reaped = reaped == childPid;
            result.error = "Worker could not join process group.";
            return result;
        }
    }

    result.started = true;
    result.workerPid = static_cast<qint64>(childPid);

    if (registrationLock.owns_lock())
        registrationLock.unlock();

    if (onStarted)
        onStarted(result.workerPid);

    close(pipeDescriptors[0]);

    QString writeError;
    if (!writeFrameWithoutSigpipe(pipeDescriptors[1], frame, &writeError))
    {
        result.error = writeError;
        kill(childPid, SIGTERM);
    }
    close(pipeDescriptors[1]);

    QByteArray pending;
    bool childFinished = false;
    int status = 0;

    while (!childFinished)
    {
        QString fifoError;
        if (!drainFifo(fifoDescriptor, &pending, &result.events,
                       job.jobId, &fifoError)
            && result.error.isEmpty())
        {
            result.error = fifoError;
        }

        const pid_t waitResult = waitpid(childPid, &status, WNOHANG);
        if (waitResult == childPid)
        {
            childFinished = true;
            break;
        }

        if (waitResult < 0 && errno != EINTR)
        {
            if (result.error.isEmpty())
                result.error = systemError(QStringLiteral("Could not wait for worker"), errno);
            kill(childPid, SIGTERM);

            while (true)
            {
                const pid_t reapResult = waitpid(childPid, &status, 0);
                if (reapResult == childPid)
                {
                    childFinished = true;
                    break;
                }
                if (reapResult < 0 && errno == EINTR)
                    continue;
                break;
            }
            break;
        }

        pollfd eventPoll{fifoDescriptor, POLLIN, 0};
        const int pollResult = poll(&eventPoll, 1, 25);
        if (pollResult < 0 && errno != EINTR && result.error.isEmpty())
            result.error = systemError(QStringLiteral("Could not poll process FIFO"), errno);

        if (pollResult > 0 && (eventPoll.revents & POLLIN) == 0)
        {
            const timespec shortPause{0, 10000000};
            nanosleep(&shortPause, nullptr);
        }
    }

    QString finalFifoError;
    if (!drainFifo(fifoDescriptor, &pending, &result.events,
                   job.jobId, &finalFifoError)
        && result.error.isEmpty())
    {
        result.error = finalFifoError;
    }

    close(fifoDescriptor);

    if (!pending.isEmpty() && result.error.isEmpty())
        result.error = QStringLiteral("Process FIFO ended with an incomplete message.");

    const auto endTime = std::chrono::steady_clock::now();
    result.elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(
                           endTime - startTime)
                           .count();

    if (!childFinished)
        return result;

    result.reaped = true;

    if (WIFEXITED(status))
    {
        result.exitCode = WEXITSTATUS(status);
        if (result.exitCode == 127 && result.error.isEmpty())
        {
            result.error = QStringLiteral(
                "Could not execute worker '%1'.").arg(workerExecutable_);
        }
        else if (result.exitCode != 0 && result.error.isEmpty())
        {
            result.error = QStringLiteral(
                "Worker exited with code %1.").arg(result.exitCode);
        }
    }
    else if (WIFSIGNALED(status))
    {
        result.terminatingSignal = WTERMSIG(status);
        if (result.error.isEmpty())
        {
            result.error = QStringLiteral("Worker was terminated by signal %1.")
                               .arg(result.terminatingSignal);
        }
    }

    bool receivedResult = false;
    for (const ipc::IpcMessage &event : result.events)
    {
        if (event.type == ipc::MessageType::JobResult)
            receivedResult = true;
    }

    if (result.exitCode == 0 && !receivedResult && result.error.isEmpty())
        result.error = QStringLiteral("Worker exited without a FIFO result message.");

    return result;
}

} // namespace g9::process
