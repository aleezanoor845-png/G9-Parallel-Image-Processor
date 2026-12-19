#pragma once

#include <QString>
#include <QJsonObject>

namespace g9::threadpool
{

struct MetadataResult
{
    bool started = false;
    bool reaped = false;
    bool success = false;

    qint64 workerPid = -1;
    int exitCode = -1;

    QJsonObject metadata;
    QString error;
};

MetadataResult inspectImage(
    const QString &helperExecutable,
    const QString &imagePath);

} // namespace g9::threadpool
