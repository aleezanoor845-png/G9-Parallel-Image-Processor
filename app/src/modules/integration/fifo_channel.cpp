#include "modules/integration/fifo_channel.h"

#include <QFile>

#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>

#include <cerrno>
#include <cstring>
#include <chrono>
#include <thread>
#include <algorithm>

namespace g9::integration
{

namespace
{

using Clock = std::chrono::steady_clock;

bool fail(QString *error, const QString &message)
{
    if (error)
        *error = message;

    return false;
}

QString systemError()
{
    return QString::fromLocal8Bit(strerror(errno));
}

int remainingMs(Clock::time_point deadline)
{
    auto remaining =
        std::chrono::duration_cast<
            std::chrono::milliseconds>(
                deadline - Clock::now()).count();

    return static_cast<int>(
        std::max<long long>(0, remaining));
}

} // namespace

FifoChannel::FifoChannel(const QString &path)
    : path_(path)
{
}

FifoChannel::~FifoChannel()
{
    close();
}

QString FifoChannel::path() const
{
    return path_;
}

bool FifoChannel::create(QString *error)
{
    if (ownsFifo_)
        return true;

    const QByteArray nativePath =
        QFile::encodeName(path_);

    if (mkfifo(nativePath.constData(), 0600) != 0)
        return fail(
            error,
            "FIFO creation failed: " + systemError());

    ownsFifo_ = true;

    if (error)
        error->clear();

    return true;
}

bool FifoChannel::openReceiver(QString *error)
{
    if (readFd_ >= 0)
        return true;

    const QByteArray nativePath =
        QFile::encodeName(path_);

    readFd_ = ::open(
        nativePath.constData(),
        O_RDONLY | O_NONBLOCK | O_CLOEXEC | O_NOFOLLOW);

    if (readFd_ < 0)
        return fail(
            error,
            "FIFO receiver open failed: " + systemError());

    struct stat info {};

    if (fstat(readFd_, &info) != 0 ||
        !S_ISFIFO(info.st_mode))
    {
        ::close(readFd_);
        readFd_ = -1;

        return fail(error, "Receiver is not a FIFO.");
    }

    if (error)
        error->clear();

    return true;
}

bool FifoChannel::send(
    const ipc::IpcMessage &message,
    QString *error,
    int timeoutMs)
{
    const QByteArray frame =
        ipc::encodeMessage(message, error);

    if (frame.isEmpty())
        return false;

    const auto deadline =
        Clock::now() +
        std::chrono::milliseconds(timeoutMs);

    const QByteArray nativePath =
        QFile::encodeName(path_);

    int fd = -1;

    while (Clock::now() < deadline)
    {
        fd = ::open(
            nativePath.constData(),
            O_WRONLY | O_NONBLOCK |
            O_CLOEXEC | O_NOFOLLOW);

        if (fd >= 0)
            break;

        if (errno != ENXIO &&
            errno != ENOENT &&
            errno != EINTR)
        {
            return fail(
                error,
                "FIFO sender open failed: " +
                systemError());
        }

        std::this_thread::sleep_for(
            std::chrono::milliseconds(10));
    }

    if (fd < 0)
        return fail(
            error,
            "FIFO receiver unavailable or timed out.");

    struct stat info {};

    if (fstat(fd, &info) != 0 ||
        !S_ISFIFO(info.st_mode))
    {
        ::close(fd);
        return fail(error, "Sender is not a FIFO.");
    }

    const long atomicLimit =
        fpathconf(fd, _PC_PIPE_BUF);

    if (atomicLimit < frame.size())
    {
        ::close(fd);
        return fail(error, "Frame exceeds atomic FIFO limit.");
    }

    sigset_t blocked;
    sigset_t previous;
    sigset_t pendingSignals;

    sigemptyset(&blocked);
    sigaddset(&blocked, SIGPIPE);

    if (pthread_sigmask(
            SIG_BLOCK, &blocked, &previous) != 0)
    {
        ::close(fd);
        return fail(error, "Unable to block SIGPIPE.");
    }

    sigpending(&pendingSignals);

    const bool alreadyPending =
        sigismember(&pendingSignals, SIGPIPE) == 1;

    bool success = false;
    QString writeError = "FIFO write timed out.";

    while (Clock::now() < deadline)
    {
        ssize_t written = ::write(
            fd,
            frame.constData(),
            static_cast<size_t>(frame.size()));

        if (written == frame.size())
        {
            success = true;
            break;
        }

        if (written < 0 && errno == EINTR)
            continue;

        if (written < 0 && errno == EAGAIN)
        {
            struct pollfd descriptor
            {
                fd, POLLOUT, 0
            };

            ::poll(
                &descriptor,
                1,
                remainingMs(deadline));

            continue;
        }

        writeError = written < 0
            ? "FIFO write failed: " + systemError()
            : QString("Incomplete FIFO frame.");

        break;
    }

    if (!alreadyPending)
    {
        struct timespec zeroTimeout {};
        sigtimedwait(
            &blocked, nullptr, &zeroTimeout);
    }

    pthread_sigmask(
        SIG_SETMASK, &previous, nullptr);

    ::close(fd);

    if (!success)
        return fail(error, writeError);

    if (error)
        error->clear();

    return true;
}

bool FifoChannel::receive(
    ipc::IpcMessage *message,
    QString *error,
    int timeoutMs)
{
    if (!message)
        return fail(error, "Missing message destination.");

    if (readFd_ < 0)
        return fail(error, "FIFO receiver is not open.");

    const auto deadline =
        Clock::now() +
        std::chrono::milliseconds(timeoutMs);

    while (Clock::now() < deadline)
    {
        const auto newline = pending_.indexOf('\n');

        if (newline >= 0)
        {
            QByteArray frame =
                pending_.left(newline + 1);

            pending_.remove(0, newline + 1);

            const auto decoded =
                ipc::decodeMessage(frame);

            if (!decoded.ok())
                return fail(error, decoded.error);

            *message = decoded.message;

            if (error)
                error->clear();

            return true;
        }

        if (pending_.size() >= ipc::MaximumFrameBytes)
        {
            pending_.clear();

            return fail(
                error,
                "Malformed or oversized FIFO frame.");
        }

        struct pollfd descriptor
        {
            readFd_, POLLIN, 0
        };

        const int ready = ::poll(
            &descriptor,
            1,
            std::min(50, remainingMs(deadline)));

        if (ready < 0)
        {
            if (errno == EINTR)
                continue;

            return fail(
                error,
                "FIFO poll failed: " + systemError());
        }

        if (ready == 0)
            continue;

        if (descriptor.revents & (POLLERR | POLLNVAL))
            return fail(error, "FIFO receiver error.");

        char buffer[4096];

        const ssize_t count =
            ::read(readFd_, buffer, sizeof(buffer));

        if (count > 0)
        {
            pending_.append(
                buffer, static_cast<int>(count));

            continue;
        }

        if (count < 0 &&
            errno != EAGAIN &&
            errno != EINTR)
        {
            return fail(
                error,
                "FIFO read failed: " + systemError());
        }

        std::this_thread::sleep_for(
            std::chrono::milliseconds(10));
    }

    return fail(error, "FIFO receive timed out.");
}

void FifoChannel::close()
{
    if (readFd_ >= 0)
    {
        ::close(readFd_);
        readFd_ = -1;
    }

    pending_.clear();

    if (ownsFifo_)
    {
        const QByteArray nativePath =
            QFile::encodeName(path_);

        ::unlink(nativePath.constData());

        ownsFifo_ = false;
    }
}

} // namespace g9::integration
