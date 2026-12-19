#include "modules/integration/fifo_ring.h"
#include "modules/integration/fifo_channel.h"

#include <QCoreApplication>
#include <QTemporaryDir>
#include <QFile>
#include <QDir>

#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>

#include <iostream>
#include <stdexcept>
#include <chrono>

using namespace g9;

void require(bool condition, const QString &message)
{
    if (!condition)
        throw std::runtime_error(
            message.toStdString());
}

ipc::IpcMessage makeMessage(
    ipc::Module sender,
    ipc::Module recipient)
{
    ipc::IpcMessage message;

    message.type = ipc::MessageType::ModuleError;
    message.sender = sender;
    message.recipient = recipient;
    message.correlationId = "fifo-test-001";

    message.payload.insert(
        "error",
        "FIFO transport test message");

    return message;
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    try
    {
        QString error;

        integration::FifoRing ring;

        require(
            ring.initialize(&error),
            error);

        const QString directory =
            ring.directory();

        const QStringList names = {
            "process_to_thread.fifo",
            "thread_to_batch.fifo",
            "batch_to_process.fifo"
        };

        for (const auto &name : names)
        {
            const QByteArray path =
                QFile::encodeName(
                    QDir(directory).filePath(name));

            struct stat info {};

            require(
                lstat(path.constData(), &info) == 0 &&
                S_ISFIFO(info.st_mode),
                "Expected a real Linux FIFO.");

            std::cout
                << "PASS: Created "
                << name.toStdString()
                << std::endl;
        }

        using M = ipc::Module;

        auto checkRoute =
            [&](M sender, M recipient)
        {
            auto outgoing =
                makeMessage(sender, recipient);

            ipc::IpcMessage incoming;

            require(
                ring.send(outgoing, &error),
                error);

            require(
                ring.receive(
                    recipient, &incoming, &error),
                error);

            require(
                incoming.sender == sender &&
                incoming.recipient == recipient &&
                incoming.correlationId ==
                    outgoing.correlationId &&
                incoming.payload == outgoing.payload,
                "FIFO message mismatch.");

            std::cout
                << "PASS: "
                << ipc::moduleName(sender).toStdString()
                << " -> "
                << ipc::moduleName(recipient).toStdString()
                << std::endl;
        };

        checkRoute(
            M::ProcessEngine,
            M::ThreadPoolEngine);

        checkRoute(
            M::ThreadPoolEngine,
            M::BatchPipeline);

        checkRoute(
            M::BatchPipeline,
            M::ProcessEngine);

        auto invalid =
            makeMessage(
                M::ProcessEngine,
                M::BatchPipeline);

        require(
            !ring.send(invalid, &error),
            "Invalid route was accepted.");

        std::cout
            << "PASS: Invalid route rejected"
            << std::endl;

        ipc::IpcMessage incoming;

        require(
            !ring.receive(
                M::ProcessEngine,
                &incoming, &error, 150),
            "Empty FIFO should time out.");

        std::cout
            << "PASS: Receive timeout"
            << std::endl;

        ring.close();

        for (const auto &name : names)
        {
            require(
                !QFile::exists(
                    QDir(directory).filePath(name)),
                "FIFO cleanup failed.");
        }

        std::cout
            << "PASS: All three FIFOs removed"
            << std::endl;

        QTemporaryDir temporary;

        require(
            temporary.isValid(),
            "Temporary directory creation failed.");

        const QString path =
            temporary.filePath("test.fifo");

        integration::FifoChannel channel(path);

        require(
            channel.create(&error),
            error);

        auto outgoing =
            makeMessage(
                M::ProcessEngine,
                M::ThreadPoolEngine);

        require(
            !channel.send(
                outgoing, &error, 150),
            "Missing receiver was not detected.");

        std::cout
            << "PASS: Missing receiver handled"
            << std::endl;

        require(
            channel.openReceiver(&error),
            error);

        const QByteArray nativePath =
            QFile::encodeName(path);

        int fd = open(
            nativePath.constData(),
            O_WRONLY | O_NONBLOCK | O_CLOEXEC);

        require(
            fd >= 0,
            "Raw FIFO open failed.");

        const QByteArray malformed =
            "{invalid json}\n";

        ssize_t written = write(
            fd,
            malformed.constData(),
            malformed.size());

        ::close(fd);

        require(
            written == malformed.size(),
            "Malformed test write failed.");

        require(
            !channel.receive(
                &incoming, &error),
            "Malformed JSON was accepted.");

        std::cout
            << "PASS: Malformed JSON rejected"
            << std::endl;

        require(
            channel.send(outgoing, &error),
            error);

        require(
            channel.receive(&incoming, &error),
            error);

        require(
            incoming.correlationId ==
                outgoing.correlationId,
            "Recovery message mismatch.");

        std::cout
            << "PASS: Communication recovered"
            << std::endl;

        channel.close();

        require(
            !QFile::exists(path),
            "Single FIFO cleanup failed.");

        std::cout
            << "ALL GROUP FIFO TESTS PASSED"
            << std::endl;

        return 0;
    }
    catch (const std::exception &exception)
    {
        std::cerr
            << "FAIL: "
            << exception.what()
            << std::endl;

        return 1;
    }
}
