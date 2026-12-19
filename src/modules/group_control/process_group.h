#pragma once

#include <sys/types.h>
#include <mutex>
#include <string>

namespace g9::group
{

enum class GroupState
{
    Idle,
    Running,
    Paused,
    Cancelled
};

class ProcessGroup
{
public:
    ProcessGroup() = default;
    ~ProcessGroup();

    ProcessGroup(const ProcessGroup &) = delete;
    ProcessGroup &operator=(const ProcessGroup &) = delete;

    bool start(std::string *error = nullptr);
    bool pause(std::string *error = nullptr);
    bool resume(std::string *error = nullptr);
    bool cancel(std::string *error = nullptr);

    void cleanup();

    pid_t pgid() const;
    GroupState state() const;

private:
    mutable std::mutex mutex_;

    pid_t leader_ = -1;
    GroupState state_ = GroupState::Idle;
};

} // namespace g9::group
