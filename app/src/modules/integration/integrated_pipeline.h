#pragma once

#include <QString>
#include <QStringList>
#include <cstddef>
#include <functional>
#include <atomic>
#include <mutex>
#include "modules/group_control/process_group.h"
#include "modules/group_control/execution_control.h" 

namespace g9::integration
{

struct IntegratedReport
{
    std::size_t submitted = 0;
    std::size_t processCompleted = 0;
    std::size_t threadCompleted = 0;
    std::size_t batchCompleted = 0;
    std::size_t verified = 0;
    std::size_t failed = 0;
    std::size_t fifoMessages = 0;

    double processSeconds = 0.0;
    double threadSeconds = 0.0;
    double batchSeconds = 0.0;
    double totalSeconds = 0.0;

    bool summaryReceived = false;
    bool cancelled = false;

    QStringList outputPaths;
    QString error;
};

class IntegratedPipeline
{
public:
    void requestStop();

    bool pause();
    bool resume();

    pid_t processGroupId() const;
    group::GroupState groupState() const;

    using Logger =
        std::function<void(const QString &)>;

    IntegratedReport run(
        const QStringList &images,
        const QString &outputDirectory,
        const QString &helperDirectory,
        const Logger &logger = {});

private:
    std::atomic<bool> stopRequested_{false};
    mutable std::mutex controlMutex_;

    group::ProcessGroup processGroup_;
    group::ExecutionControl executionControl_;
    std::function<void()> activeStop_;
};

} // namespace g9::integration
