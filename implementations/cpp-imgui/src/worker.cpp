#include "worker.h"

Worker::Worker(std::function<void()> wake)
    : wake_(std::move(wake))
{
    thread_ = std::thread([this] { run(); });
}

Worker::~Worker()
{
    if (thread_.joinable())
        thread_.detach();
}

void Worker::post(Command command)
{
    {
        std::lock_guard lock(queueLock_);
        if (stopping_)
            return;
        queue_.push_back(std::move(command));
    }
    queueCv_.notify_one();
}

std::vector<CmdResult> Worker::drain()
{
    std::lock_guard lock(resultLock_);
    std::vector<CmdResult> out;
    out.swap(results_);
    return out;
}

void Worker::run()
{
    while (true)
    {
        Command command;
        {
            std::unique_lock lock(queueLock_);
            queueCv_.wait(lock, [this] { return stopping_ || !queue_.empty(); });
            if (stopping_)
                break;
            command = std::move(queue_.front());
            queue_.pop_front();
        }
        CmdResult result = std::move(command.seed);
        result.cmd = command.cmd;
        result.busyKey = command.busyKey;
        {
            std::lock_guard instance(instanceLock_);
            try
            {
                command.run(result);
            }
            catch (const std::exception& e)
            {
                result.ok = false;
                result.error = sdk::errorText(e);
            }
            command.run = nullptr;
        }
        {
            std::lock_guard lock(resultLock_);
            results_.push_back(std::move(result));
        }
        wake_();
    }
    std::lock_guard lock(doneLock_);
    done_ = true;
    doneCv_.notify_all();
}

bool Worker::stop(std::chrono::milliseconds bound)
{
    {
        std::lock_guard lock(queueLock_);
        stopping_ = true;
        queue_.clear();
    }
    queueCv_.notify_all();
    std::unique_lock lock(doneLock_);
    if (!doneCv_.wait_for(lock, bound, [this] { return done_; }))
        return false;
    lock.unlock();
    thread_.join();
    {
        std::lock_guard results(resultLock_);
        results_.clear();
    }
    return true;
}
