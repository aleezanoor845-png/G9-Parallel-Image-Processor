#include "modules/integration/fifo_ring.h"
#include <QDir>

namespace g9::integration
{

namespace
{

bool fail(QString *error, const QString &text)
{
    if (error)
        *error = text;

    return false;
}

bool validRoute(
    ipc::Module sender,
    ipc::Module recipient)
{
    using M = ipc::Module;

    return
        (sender == M::ProcessEngine &&
         recipient == M::ThreadPoolEngine)

        ||

        (sender == M::ThreadPoolEngine &&
         recipient == M::BatchPipeline)

        ||

        (sender == M::BatchPipeline &&
         recipient == M::ProcessEngine);
}

} // namespace

FifoRing::FifoRing()
    : directory_(
        QDir::tempPath() +
        "/g9_fifo_ring_XXXXXX")
{
}

FifoRing::~FifoRing()
{
    close();
}

bool FifoRing::initialize(QString *error)
{
    if (initialized_)
        return true;

    if (!directory_.isValid())
        return fail(
            error,
            "Unable to create private FIFO directory.");

    processToThread_ =
        std::make_unique<FifoChannel>(
            directory_.filePath(
                "process_to_thread.fifo"));

    threadToBatch_ =
        std::make_unique<FifoChannel>(
            directory_.filePath(
                "thread_to_batch.fifo"));

    batchToProcess_ =
        std::make_unique<FifoChannel>(
            directory_.filePath(
                "batch_to_process.fifo"));

    FifoChannel *channels[] = {
        processToThread_.get(),
        threadToBatch_.get(),
        batchToProcess_.get()
    };

    for (auto *channel : channels)
    {
        if (!channel->create(error) ||
            !channel->openReceiver(error))
        {
            close();
            return false;
        }
    }

    initialized_ = true;

    if (error)
        error->clear();

    return true;
}

FifoChannel *FifoRing::channelFor(
    ipc::Module recipient)
{
    using M = ipc::Module;

    switch (recipient)
    {
        case M::ThreadPoolEngine:
            return processToThread_.get();

        case M::BatchPipeline:
            return threadToBatch_.get();

        case M::ProcessEngine:
            return batchToProcess_.get();

        default:
            return nullptr;
    }
}

bool FifoRing::send(
    const ipc::IpcMessage &message,
    QString *error,
    int timeoutMs)
{
    if (!initialized_)
        return fail(error, "FIFO ring is not initialized.");

    if (!validRoute(
            message.sender,
            message.recipient))
        return fail(error, "Invalid FIFO ring route.");

    auto *channel =
        channelFor(message.recipient);

    if (!channel)
        return fail(error, "Unknown FIFO recipient.");

    return channel->send(
        message, error, timeoutMs);
}

bool FifoRing::receive(
    ipc::Module recipient,
    ipc::IpcMessage *message,
    QString *error,
    int timeoutMs)
{
    if (!initialized_)
        return fail(error, "FIFO ring is not initialized.");

    auto *channel = channelFor(recipient);

    if (!channel)
        return fail(error, "Unknown FIFO recipient.");

    if (!channel->receive(
            message, error, timeoutMs))
        return false;

    if (message->recipient != recipient ||
        !validRoute(
            message->sender,
            message->recipient))
        return fail(error, "Unexpected FIFO message route.");

    return true;
}

QString FifoRing::directory() const
{
    return directory_.path();
}

void FifoRing::close()
{
    processToThread_.reset();
    threadToBatch_.reset();
    batchToProcess_.reset();

    initialized_ = false;
}

} // namespace g9::integration
