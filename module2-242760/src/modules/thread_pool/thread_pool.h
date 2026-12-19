#pragma once

#include "modules/group_control/execution_control.h"

#include <pthread.h>
#include <semaphore.h>

#include <cstddef>
#include <deque>
#include <functional>
#include <string>
#include <vector>

namespace g9::threadpool
{

using Task = std::function<void()>;

// Dynamic: all workers take the next task from ONE shared queue.
// Static:  tasks are split into fixed chunks BEFORE running; worker k only runs chunk k.
enum class SchedulingMode
{
    Dynamic,
    Static
};

class ThreadPool
{
public:
    // workerCount >= 2 (course rule: at least two concurrent threads).
    // queueCapacity = most tasks allowed to wait/run at the same time (semaphore limit).
    ThreadPool(
        std::size_t workerCount,
        std::size_t queueCapacity,
        group::ExecutionControl *control = nullptr);
    ~ThreadPool();

    ThreadPool(const ThreadPool &) = delete;
    ThreadPool &operator=(const ThreadPool &) = delete;

    bool start(std::string *error = nullptr);

    // Runs all tasks with the chosen mode and BLOCKS until every task finished.
    // Never call this from the GUI thread.
    bool runBatch(std::vector<Task> tasks, SchedulingMode mode);

    // Stop accepting new work (used for SIGINT). Already queued tasks still finish.
    void stopAccepting();

    // stopAccepting() + wait for workers + join. Safe to call twice.
    void shutdown();

    std::size_t workerCount() const { return workerCount_; }
    std::size_t queuedCount();
    std::size_t completedCount();
    std::vector<std::size_t> completedPerWorker();

private:
    struct WorkerArg
    {
        ThreadPool *pool;
        std::size_t index;
    };

    static void *threadEntry(void *arg);
    void workerLoop(std::size_t index);
    bool enqueue(Task task, SchedulingMode mode, std::size_t workerIndex);
    bool hasWorkFor(std::size_t index) const; // caller holds mutex_
    Task takeFor(std::size_t index);          // caller holds mutex_

    group::ExecutionControl *control_ = nullptr;

    std::size_t workerCount_;
    std::size_t queueCapacity_;

    pthread_mutex_t mutex_;
    pthread_cond_t workReady_;
    pthread_cond_t allDone_;
    sem_t slots_; // counting semaphore: free places for tasks

    std::vector<pthread_t> threads_;
    std::vector<WorkerArg> args_;

    std::deque<Task> shared_;                 // used in Dynamic mode
    std::vector<std::deque<Task>> perWorker_; // used in Static mode
    std::vector<std::size_t> completed_;

    SchedulingMode mode_ = SchedulingMode::Dynamic;
    std::size_t pending_ = 0; // accepted but not yet finished
    bool accepting_ = true;
    bool stopping_ = false;
    bool started_ = false;
    bool joined_ = false;
};

} // namespace g9::threadpool
