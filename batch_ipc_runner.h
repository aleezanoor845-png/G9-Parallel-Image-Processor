#pragma once

#include <QString>
#include <QJsonObject>

namespace g9::batch
{

struct BatchVerificationResult
{
    bool started = false;
    bool reaped = false;
    bool success = false;

    qint64 workerPid = -1;
    int exitCode = -1;

    QJsonObject verification;

    QString error;
};

BatchVerificationResult verifyOutput(
    const QString &helperExecutable,
    const QString &outputPath);

} // namespace g9::batch
