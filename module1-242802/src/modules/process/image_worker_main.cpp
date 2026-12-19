#include "common/image_processing.h"
#include "common/ipc_protocol.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QImage>
#include <QJsonValue>

#include <cerrno>
#include <csignal>
#include <fcntl.h>
#include <iostream>
#include <poll.h>
#include <string>
#include <unistd.h>

namespace
{

bool sendMessage(int descriptor, const g9::ipc::IpcMessage &message)
{
    QString error;
    const QByteArray frame = g9::ipc::encodeMessage(message, &error);
    if (frame.isEmpty())
        return false;

    while (true)
    {
        const ssize_t written =
            ::write(descriptor, frame.constData(), static_cast<size_t>(frame.size()));

        if (written == static_cast<ssize_t>(frame.size()))
            return true;
        if (written < 0 && errno == EINTR)
            continue;

        if (written < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
        {
            pollfd writable{descriptor, POLLOUT, 0};
            if (poll(&writable, 1, 1000) > 0)
                continue;
        }

        return false;
    }
}

bool sendProgress(int descriptor, const QString &jobId, int progress)
{
    g9::ipc::IpcMessage event;
    event.type = g9::ipc::MessageType::JobProgress;
    event.sender = g9::ipc::Module::ProcessEngine;
    event.recipient = g9::ipc::Module::Coordinator;
    event.correlationId = jobId;
    event.payload.insert(QStringLiteral("progress"), progress);
    return sendMessage(descriptor, event);
}

bool sendResult(int descriptor,
                const QString &jobId,
                bool success,
                qint64 elapsedMs,
                const QString &error,
                const QImage *image,
                const QString &outputPath)
{
    g9::ipc::IpcMessage event;
    event.type = g9::ipc::MessageType::JobResult;
    event.sender = g9::ipc::Module::ProcessEngine;
    event.recipient = g9::ipc::Module::Coordinator;
    event.correlationId = jobId;

    event.payload.insert(QStringLiteral("success"), success);
    event.payload.insert(QStringLiteral("processing_ms"),
                         static_cast<double>(elapsedMs));

    if (success && image != nullptr)
    {
        const QFileInfo outputInfo(outputPath);
        g9::ipc::ImageMetadata metadata;
        metadata.path = outputPath;
        metadata.width = image->width();
        metadata.height = image->height();
        metadata.format = outputInfo.suffix().toUpper();
        metadata.fileSizeBytes = outputInfo.size();

        event.payload.insert(
            QStringLiteral("image"),
            g9::ipc::imageMetadataToJson(metadata));
    }
    else
    {
        event.payload.insert(QStringLiteral("error"), error);
    }

    return sendMessage(descriptor, event);
}

int reportError(const QString &message, int exitCode)
{
    std::cerr << message.toStdString() << '\n';
    return exitCode;
}

} // namespace

int main(int argc, char *argv[])
{
    QCoreApplication application(argc, argv);

    ::signal(SIGPIPE, SIG_IGN);

    std::string inputLine;
    if (!std::getline(std::cin, inputLine))
        return reportError(QStringLiteral("Worker received no job message."), 2);

    if (inputLine.size() + 1 > static_cast<size_t>(g9::ipc::MaximumFrameBytes))
        return reportError(QStringLiteral("Worker job message exceeds frame limit."), 2);

    if (std::cin.peek() != std::char_traits<char>::eof())
        return reportError(QStringLiteral("Worker accepts exactly one job message."), 2);

    QByteArray frame(inputLine.data(), static_cast<qsizetype>(inputLine.size()));
    frame.append('\n');

    const g9::ipc::DecodeResult decoded = g9::ipc::decodeMessage(frame);
    if (!decoded.ok())
        return reportError(decoded.error, 2);

    if (decoded.message.type != g9::ipc::MessageType::JobSubmitted
        || decoded.message.recipient != g9::ipc::Module::ProcessEngine)
    {
        return reportError(
            QStringLiteral("Worker received an unexpected message type or recipient."),
            2);
    }

    g9::ipc::JobDescriptor job;
    QString error;
    if (!g9::ipc::jobDescriptorFromJson(
            decoded.message.payload.value(QStringLiteral("job")).toObject(),
            &job,
            &error))
    {
        return reportError(error, 2);
    }

    const QJsonValue fifoValue =
        decoded.message.payload.value(QStringLiteral("event_fifo"));
    if (!fifoValue.isString() || fifoValue.toString().trimmed().isEmpty())
        return reportError(QStringLiteral("Job message is missing its event FIFO path."), 2);

    const QByteArray fifoPath = fifoValue.toString().toLocal8Bit();
    const int fifoDescriptor =
        open(fifoPath.constData(), O_WRONLY | O_NONBLOCK | O_CLOEXEC);
    if (fifoDescriptor < 0)
        return reportError(QStringLiteral("Worker could not open its event FIFO."), 5);

    QElapsedTimer timer;
    timer.start();

    if (!sendProgress(fifoDescriptor, job.jobId, 0))
    {
        close(fifoDescriptor);
        return reportError(QStringLiteral("Worker could not send FIFO progress."), 5);
    }

    const g9::image_processing::ImageResult loaded =
        g9::image_processing::loadImage(job.inputPath);

    if (!loaded.ok())
    {
        sendResult(fifoDescriptor, job.jobId, false, timer.elapsed(),
                   loaded.error, nullptr, job.outputPath);
        close(fifoDescriptor);
        return reportError(loaded.error, 3);
    }

    if (!sendProgress(fifoDescriptor, job.jobId, 25))
    {
        close(fifoDescriptor);
        return reportError(QStringLiteral("Worker could not send FIFO progress."), 5);
    }

    g9::image_processing::ImageResult processed;

    switch (job.operation)
    {
    case g9::ipc::ImageOperation::Grayscale:
        processed = g9::image_processing::grayscale(loaded.image);
        break;
    case g9::ipc::ImageOperation::Brightness:
        processed = g9::image_processing::adjustBrightness(
            loaded.image, job.parameter);
        break;
    case g9::ipc::ImageOperation::Blur:
        processed = g9::image_processing::boxBlur(
            loaded.image, job.parameter);
        break;
    }

    if (!processed.ok())
    {
        sendResult(fifoDescriptor, job.jobId, false, timer.elapsed(),
                   processed.error, nullptr, job.outputPath);
        close(fifoDescriptor);
        return reportError(processed.error, 3);
    }

    if (!sendProgress(fifoDescriptor, job.jobId, 75))
    {
        close(fifoDescriptor);
        return reportError(QStringLiteral("Worker could not send FIFO progress."), 5);
    }

    if (!g9::image_processing::saveImage(
            processed.image, job.outputPath, &error))
    {
        sendResult(fifoDescriptor, job.jobId, false, timer.elapsed(),
                   error, nullptr, job.outputPath);
        close(fifoDescriptor);
        return reportError(error, 4);
    }

    const qint64 elapsedMs = timer.elapsed();
    const bool progressSent = sendProgress(fifoDescriptor, job.jobId, 100);
    const bool resultSent = sendResult(
        fifoDescriptor, job.jobId, true, elapsedMs, {}, &processed.image,
        job.outputPath);

    close(fifoDescriptor);

    if (!progressSent || !resultSent)
        return reportError(QStringLiteral("Worker could not send its FIFO result."), 5);

    return 0;
}
