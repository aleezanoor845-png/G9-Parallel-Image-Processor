#include "modules/batch/batch_ipc_runner.h"

#include <QByteArray>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QFileInfo>

#include <unistd.h>
#include <fcntl.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <poll.h>
#include <signal.h>
#include <errno.h>

#include <chrono>

namespace g9::batch
{

BatchVerificationResult verifyOutput(
    const QString &helperExecutable,
    const QString &outputPath)
{
    BatchVerificationResult result;

    if (!QFileInfo(helperExecutable).isExecutable())
    {
        result.error = "Helper is not executable";
        return result;
    }

    QByteArray input = outputPath.toUtf8();

    if (input.isEmpty() || input.contains('\n') ||
        input.contains('\0') || input.size() > 4095)
    {
        result.error = "Invalid image path";
        return result;
    }

    input.append('\n');

    QTemporaryDir tempDir;

    if (!tempDir.isValid())
    {
        result.error = "Cannot create temporary directory";
        return result;
    }

    QByteArray fifoPath =
        (tempDir.path() + "/batch_verification.fifo").toLocal8Bit();

    if (mkfifo(fifoPath.constData(), 0600) == -1)
    {
        result.error = "Cannot create named FIFO";
        return result;
    }

    int fifoFd = open(
        fifoPath.constData(),
        O_RDONLY | O_NONBLOCK | O_CLOEXEC);

    if (fifoFd == -1)
    {
        unlink(fifoPath.constData());
        result.error = "Cannot open FIFO";
        return result;
    }

    int requestPipe[2];

    if (pipe2(requestPipe, O_CLOEXEC) == -1)
    {
        close(fifoFd);
        unlink(fifoPath.constData());

        result.error = "Cannot create unnamed pipe";
        return result;
    }

    // Write the request before forking.
    // The read end is still open in the parent.
    ssize_t written;

    do
    {
        written = write(
            requestPipe[1],
            input.constData(),
            input.size());
    }
    while (written == -1 && errno == EINTR);

    close(requestPipe[1]);

    if (written != input.size())
    {
        close(requestPipe[0]);
        close(fifoFd);
        unlink(fifoPath.constData());

        result.error = "Cannot write image request";
        return result;
    }

    QByteArray executable =
        QFileInfo(helperExecutable)
        .absoluteFilePath().toLocal8Bit();

    pid_t pid = fork();

    if (pid == -1)
    {
        close(requestPipe[0]);
        close(fifoFd);
        unlink(fifoPath.constData());

        result.error = "fork failed";
        return result;
    }

    if (pid == 0)
    {
        int outputFd = open(
            fifoPath.constData(), O_WRONLY);

        if (outputFd == -1)
            _exit(126);

        if (dup2(requestPipe[0], STDIN_FILENO) == -1)
            _exit(126);

        if (dup2(outputFd, STDOUT_FILENO) == -1)
            _exit(126);

        close(requestPipe[0]);
        close(fifoFd);
        close(outputFd);

        execl(executable.constData(),
              executable.constData(),
              static_cast<char *>(nullptr));

        _exit(127);
    }

    result.started = true;
    result.workerPid = pid;

    close(requestPipe[0]);

    QByteArray response;

    int status = 0;

    using Clock = std::chrono::steady_clock;

    const auto deadline =
        Clock::now() + std::chrono::seconds(10);

    auto readResponse = [&]()
    {
        char buffer[4096];

        while (true)
        {
            ssize_t count =
                read(fifoFd, buffer, sizeof(buffer));

            if (count > 0)
            {
                response.append(
                    buffer, static_cast<int>(count));

                if (response.size() > 65536)
                {
                    result.error = "FIFO response too large";
                    break;
                }
            }
            else if (count == -1 && errno == EINTR)
            {
                continue;
            }
            else
            {
                break;
            }
        }
    };

    while (Clock::now() < deadline)
    {
        readResponse();

        pid_t waited = waitpid(pid, &status, WNOHANG);

        if (waited == pid)
        {
            result.reaped = true;
            readResponse();
            break;
        }

        if (waited == -1 && errno != EINTR)
        {
            result.error = "waitpid failed";
            break;
        }

        if (!result.error.isEmpty())
            break;

        poll(nullptr, 0, 20);
    }

    if (!result.reaped)
    {
        if (result.error.isEmpty())
            result.error = "Batch verification helper timed out";

        if (result.error != "waitpid failed")
        {
            kill(pid, SIGKILL);

            pid_t waited;

            do
            {
                waited = waitpid(pid, &status, 0);
            }
            while (waited == -1 && errno == EINTR);

            result.reaped = (waited == pid);
        }
    }

    close(fifoFd);
    unlink(fifoPath.constData());

    if (result.reaped && WIFEXITED(status))
        result.exitCode = WEXITSTATUS(status);

    if (!result.error.isEmpty())
        return result;

    QJsonParseError parseError;

    QJsonDocument document =
        QJsonDocument::fromJson(response, &parseError);

    if (parseError.error != QJsonParseError::NoError ||
        !document.isObject())
    {
        result.error = "Invalid FIFO response";
        return result;
    }

    result.verification = document.object();

    result.success =
        result.exitCode == 0 &&
        result.verification.value("success").toBool() &&
        result.verification.value("worker_type").toString()
            == "batch_verification" &&
        result.verification.value("checksum")
            .toString().size() == 64;

    if (!result.success)
    {
        result.error =
            result.verification.value("error").toString();

        if (result.error.isEmpty())
            result.error = "Batch verification helper failed";
    }

    return result;
}

} // namespace g9::batch
