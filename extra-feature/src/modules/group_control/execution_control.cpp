#include "modules/group_control/execution_control.h"

namespace g9::group
{

bool ExecutionControl::pause()
{
    std::lock_guard<std::mutex> lock(mutex_);

    if (state_ != ExecutionState::Running)
        return false;

    state_ = ExecutionState::Paused;

    return true;
}

bool ExecutionControl::resume()
{
    {
        std::lock_guard<std::mutex> lock(mutex_);

        if (state_ != ExecutionState::Paused)
            return false;

        state_ = ExecutionState::Running;
    }

    condition_.notify_all();

    return true;
}

void ExecutionControl::cancel()
{
    {
        std::lock_guard<std::mutex> lock(mutex_);

        state_ = ExecutionState::Cancelled;
    }

    condition_.notify_all();
}

bool ExecutionControl::waitUntilRunnable()
{
    std::unique_lock<std::mutex> lock(mutex_);

    condition_.wait(lock, [this]()
    {
        return state_ != ExecutionState::Paused;
    });

    return state_ == ExecutionState::Running;
}

bool ExecutionControl::isCancelled() const
{
    std::lock_guard<std::mutex> lock(mutex_);

    return state_ == ExecutionState::Cancelled;
}

bool ExecutionControl::isPaused() const
{
    std::lock_guard<std::mutex> lock(mutex_);

    return state_ == ExecutionState::Paused;
}

ExecutionState ExecutionControl::state() const
{
    std::lock_guard<std::mutex> lock(mutex_);

    return state_;
}

} // namespace g9::group

namespace g9::group
{

std::unique_lock<std::mutex>
ExecutionControl::acquireRunnable()
{
    std::unique_lock<std::mutex> lock(mutex_);

    condition_.wait(lock, [this]()
    {
        return state_ != ExecutionState::Paused;
    });

    if (state_ == ExecutionState::Cancelled)
        return {};

    return lock;
}

}
