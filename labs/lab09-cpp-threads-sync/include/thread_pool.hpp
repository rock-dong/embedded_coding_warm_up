#pragma once
#include <condition_variable>
#include <cstddef>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

#include "blocking_queue.hpp"

namespace lab09 {

// Fixed number of worker threads fed by a bounded queue (back-pressure: submit() blocks when full).
// Do not call submit() from inside a task on a full queue: that can deadlock the pool.
class ThreadPool {
public:
    using Task = std::function<void()>;

    explicit ThreadPool(unsigned workers, std::size_t queue_capacity = 64) : tasks_(queue_capacity) {
        workers_.reserve(workers);
        for (unsigned i = 0; i < workers; ++i)
            workers_.emplace_back([this, i] {
                index_ref() = static_cast<int>(i);
                run();
            });
    }
    ~ThreadPool() { shutdown(); }
    ThreadPool(const ThreadPool&) = delete;
    ThreadPool& operator=(const ThreadPool&) = delete;

    bool submit(Task t) {
        {
            std::lock_guard<std::mutex> lk(idle_m_);
            ++pending_;
        }
        if (!tasks_.push(std::move(t))) {  // pool already shut down
            finish_one();
            return false;
        }
        return true;
    }

    // Returns when every submitted task has finished running.
    void wait_idle() {
        std::unique_lock<std::mutex> lk(idle_m_);
        idle_cv_.wait(lk, [this] { return pending_ == 0; });
    }

    // Drains queued tasks, then joins. Safe to call more than once.
    void shutdown() {
        tasks_.close();
        for (std::thread& t : workers_)
            if (t.joinable()) t.join();
    }

    static int current_worker() { return index_ref(); }  // -1 outside the pool

private:
    static int& index_ref() {
        static thread_local int idx = -1;
        return idx;
    }
    void run() {
        Task t;
        while (tasks_.pop(t)) {
            t();
            t = nullptr;  // release captured state before reporting completion
            finish_one();
        }
    }
    void finish_one() {
        std::lock_guard<std::mutex> lk(idle_m_);
        if (--pending_ == 0) idle_cv_.notify_all();  // notify under the lock: no lost wakeup vs. wait_idle
    }

    BlockingQueue<Task> tasks_;
    std::vector<std::thread> workers_;
    std::mutex idle_m_;
    std::condition_variable idle_cv_;
    std::size_t pending_ = 0;
};

}  // namespace lab09
