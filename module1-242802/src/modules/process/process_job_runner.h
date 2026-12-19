#pragma once

#include "common/ipc_protocol.h"
#include "modules/group_control/execution_control.h"

#include <QVector>
#include <QString>
#include <functional>
#include <sys/types.h>

namespace g9::process
{

struct ExecutionResult
{
    qint64 workerPid = 0;
    bool started = false;
    bool reaped = false;
    int exitCode = -1;
    int terminatingSignal = 0;
    qint64 elapsedMs = 0;
    QVector<ipc::IpcMessage> events;
    QString error;

    bool succeeded() const;
};

class ProcessJobRunner
{
public:
    ProcessJobRunner(
        QString workerExecutable,
        QString eventsFifoPath,
        pid_t processGroupId = 0,
        group::ExecutionControl *control = nullptr);

    ExecutionResult run(
        const ipc::JobDescriptor &job,
        const std::function<void(qint64)> &onStarted = {}
    ) const;

private:
    QString workerExecutable_;
    QString eventsFifoPath_;
    pid_t processGroupId_ = 0;
    group::ExecutionControl *control_ = nullptr;
};

} // namespace g9::process
