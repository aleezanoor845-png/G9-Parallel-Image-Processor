#include "modules/thread_pool/thread_pool.h"

#include <cerrno>
#include <cstring>

namespace g9::threadpool
{

namespace
{
constexpr std::size_t WorkerStackBytes = 2 * 1024 * 1024; // non-default pthread attribute
}

ThreadPool::ThreadPool(
    std::size_t workerCount,
    std::size_t queueCapacity,
    group::ExecutionControl *control)
    : control_(control),
      workerCount_(workerCount < 2 ? 2 : workerCount),
      queueCapacity_(queueCapacity < 1 ? 1 : queueCapacity)
{
    pthread_mutex_init(&mutex_, nullptr);
    pthread_cond_init(&workReady_, nullptr);
    pthread_cond_init(&allDone_, nullptr);
    sem_init(&slots_, 0, static_cast<unsigned int>(queueCapacity_));
    perWorker_.resize(workerCount_);
    completed_.assign(workerCount_, 0);
}

ThreadPool::~ThreadPool()
{
    shutdown();
    sem_destroy(&slots_);
    pthread_cond_destroy(&allDone_);
    pthread_cond_destroy(&workReady_);
    pthread_mutex_destroy(&mutex_);
}

bool ThreadPool::start(std::string *error)
{
    if (started_)
    {
        return true;
    }

    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_JOINABLE);
    pthread_attr_setstacksize(&attr, WorkerStackBytes);

    threads_.resize(workerCount_);
    args_.resize(workerCount_);
    std::size_t created = 0;
    for (std::size_t i = 0; i < workerCount_; ++i)
    {
        args_[i] = WorkerArg{this, i};
        int rc = pthread_create(&threads_[i], &attr, &ThreadPool::threadEntry, &args_[i]);
        if (rc != 0)
        {
            if (error)
            {
                *error = std::string("pthread_create failed: ") + std::strerror(rc);
            }
            break;
        }
        ++created;
    }
    pthread_attr_destroy(&attr);

    if (created != workerCount_)
    {
        pthread_mutex_lock(&mutex_);
        stopping_ = true;
        accepting_ = false;
        pthread_cond_broadcast(&workReady_);
        pthread_mutex_unlock(&mutex_);
        for (std::size_t i = 0; i < created; ++i)
        {
            pthread_join(threads_[i], nullptr);
        }
        joined_ = true;
        return false;
    }

    started_ = true;
    return true;
}

void *ThreadPool::threadEntry(void *arg)
{
    auto *workerArg = static_cast<WorkerArg *>(arg);
    workerArg->pool->workerLoop(workerArg->index);
    return nullptr;
}

bool ThreadPool::hasWorkFor(std::size_t index) const
{
    if (mode_ == SchedulingMode::Dynamic)
    {
        return !shared_.empty();
    }
    return !perWorker_[index].empty();
}

Task ThreadPool::takeFor(std::size_t index)
{
    Task task;
    if (mode_ == SchedulingMode::Dynamic)
    {
        task = std::move(shared_.front());
        shared_.pop_front();
    }
    else
    {
        task = std::move(perWorker_[index].front());
        perWorker_[index].pop_front();
    }
    return task;
}

void ThreadPool::workerLoop(std::size_t index)
{
    for (;;)
    {
        pthread_mutex_lock(&mutex_);
        while (!stopping_ && !hasWorkFor(index))
        {
            pthread_cond_wait(&workReady_, &mutex_);
        }
        if (!hasWorkFor(index))
        {
            pthread_mutex_unlock(&mutex_); // stopping and nothing left
            return;
        }
        Task task = takeFor(index); // each task is taken by exactly one worker
        pthread_mutex_unlock(&mutex_);

        const bool runnable =
            !control_ || control_->waitUntilRunnable();

        try
        {
            if (runnable)
                task();
        }
        catch (...)
        {
            // a failing task must never kill the worker thread
        }

        pthread_mutex_lock(&mutex_);
        if (runnable)
            ++completed_[index];
        --pending_;
        if (pending_ == 0)
        {
            pthread_cond_broadcast(&allDone_);
        }
        pthread_mutex_unlock(&mutex_);
        sem_post(&slots_); // free one place
    }
}

bool ThreadPool::enqueue(Task task, SchedulingMode mode, std::size_t workerIndex)
{
    while (sem_wait(&slots_) != 0)
    {
        if (errno != EINTR)
        {
            return false;
        }
    }

    pthread_mutex_lock(&mutex_);
    if (!accepting_ || (control_ && control_->isCancelled()))
    {
        pthread_mutex_unlock(&mutex_);
        sem_post(&slots_);
        return false;
    }
    mode_ = mode;
    if (mode == SchedulingMode::Dynamic)
    {
        shared_.push_back(std::move(task));
    }
    else
    {
        perWorker_[workerIndex].push_back(std::move(task));
    }
    ++pending_;
    pthread_cond_broadcast(&workReady_);
    pthread_mutex_unlock(&mutex_);
    return true;
}

bool ThreadPool::runBatch(std::vector<Task> tasks, SchedulingMode mode)
{
    if (!started_ || tasks.empty())
    {
        return started_;
    }

    // Wait until the previous batch is completely finished so modes never mix.
    pthread_mutex_lock(&mutex_);
    while (pending_ != 0)
    {
        pthread_cond_wait(&allDone_, &mutex_);
    }
    mode_ = mode;
    pthread_mutex_unlock(&mutex_);

    const std::size_t n = tasks.size();
    bool allAccepted = true;

    if (mode == SchedulingMode::Dynamic)
    {
        for (auto &task : tasks)
        {
            if (!enqueue(std::move(task), mode, 0))
            {
                allAccepted = false;
                break;
            }
        }
    }
    else
    {
        // Fixed contiguous chunks: chunk k = tasks [k*chunk, (k+1)*chunk). The last one may be shorter.
        const std::size_t chunk = (n + workerCount_ - 1) / workerCount_;
        // Submit round-robin across chunks so every worker has work right away.
        for (std::size_t r = 0; r < chunk && allAccepted; ++r)
        {
            for (std::size_t w = 0; w < workerCount_; ++w)
            {
                const std::size_t i = w * chunk + r;
                if (i >= n)
                {
                    continue;
                }
                if (!enqueue(std::move(tasks[i]), mode, w))
                {
                    allAccepted = false;
                    break;
                }
            }
        }
    }

    pthread_mutex_lock(&mutex_);
    while (pending_ != 0)
    {
        pthread_cond_wait(&allDone_, &mutex_);
    }
    pthread_mutex_unlock(&mutex_);
    return allAccepted &&
           (!control_ || !control_->isCancelled());
}

void ThreadPool::stopAccepting()
{
    pthread_mutex_lock(&mutex_);
    accepting_ = false;
    pthread_mutex_unlock(&mutex_);
}

void ThreadPool::shutdown()
{
    pthread_mutex_lock(&mutex_);
    accepting_ = false;
    stopping_ = true;
    const bool alreadyJoined = joined_;
    pthread_cond_broadcast(&workReady_);
    pthread_mutex_unlock(&mutex_);

    if (alreadyJoined || !started_)
    {
        return;
    }
    for (auto &thread : threads_)
    {
        pthread_join(thread, nullptr);
    }
    joined_ = true;
}

std::size_t ThreadPool::queuedCount()
{
    pthread_mutex_lock(&mutex_);
    std::size_t count = shared_.size();
    for (const auto &q : perWorker_)
    {
        count += q.size();
    }
    pthread_mutex_unlock(&mutex_);
    return count;
}

std::size_t ThreadPool::completedCount()
{
    pthread_mutex_lock(&mutex_);
    std::size_t total = 0;
    for (std::size_t c : completed_)
    {
        total += c;
    }
    pthread_mutex_unlock(&mutex_);
    return total;
}

std::vector<std::size_t> ThreadPool::completedPerWorker()
{
    pthread_mutex_lock(&mutex_);
    std::vector<std::size_t> copy = completed_;
    pthread_mutex_unlock(&mutex_);
    return copy;
}

} // namespace g9::threadpool
