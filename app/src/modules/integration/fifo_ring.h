#pragma once

#include "modules/integration/fifo_channel.h"

#include <QTemporaryDir>
#include <memory>

namespace g9::integration
{

class FifoRing
{
public:
    FifoRing();

    ~FifoRing();

    FifoRing(const FifoRing &) = delete;

    FifoRing &operator=(const FifoRing &) = delete;

    bool initialize(QString *error = nullptr);

    bool send(
        const ipc::IpcMessage &message,
        QString *error = nullptr,
        int timeoutMs = 2000);

    bool receive(
        ipc::Module recipient,
        ipc::IpcMessage *message,
        QString *error = nullptr,
        int timeoutMs = 2000);

    QString directory() const;

    void close();

private:
    FifoChannel *channelFor(ipc::Module recipient);

    QTemporaryDir directory_;

    std::unique_ptr<FifoChannel> processToThread_;
    std::unique_ptr<FifoChannel> threadToBatch_;
    std::unique_ptr<FifoChannel> batchToProcess_;

    bool initialized_ = false;
};

} // namespace g9::integration
