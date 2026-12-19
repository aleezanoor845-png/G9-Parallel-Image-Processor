#pragma once

#include "common/ipc_protocol.h"

#include <QString>
#include <QByteArray>

namespace g9::integration
{

class FifoChannel
{
public:
    explicit FifoChannel(const QString &path);

    ~FifoChannel();

    FifoChannel(const FifoChannel &) = delete;

    FifoChannel &operator=(const FifoChannel &) = delete;

    bool create(QString *error = nullptr);

    bool openReceiver(QString *error = nullptr);

    bool send(
        const ipc::IpcMessage &message,
        QString *error = nullptr,
        int timeoutMs = 2000);

    bool receive(
        ipc::IpcMessage *message,
        QString *error = nullptr,
        int timeoutMs = 2000);

    void close();

    QString path() const;

private:
    QString path_;

    int readFd_ = -1;

    bool ownsFifo_ = false;

    QByteArray pending_;
};

} // namespace g9::integration
