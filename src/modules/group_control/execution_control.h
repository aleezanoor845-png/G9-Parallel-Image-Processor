#pragma once

#include <mutex>
#include <condition_variable>

namespace g9::group
{

enum class ExecutionState
{
    Running,
    Paused,
    Cancelled
};

class ExecutionControl
{
public:
    bool pause();
    bool resume();
    void cancel();

    bool waitUntilRunnable();
    std::unique_lock<std::mutex> acquireRunnable();

    bool isCancelled() const;
    bool isPaused() const;

    ExecutionState state() const;

private:
    mutable std::mutex mutex_;
    std::condition_variable condition_;

    ExecutionState state_ =
        ExecutionState::Running;
};

} // namespace g9::group
