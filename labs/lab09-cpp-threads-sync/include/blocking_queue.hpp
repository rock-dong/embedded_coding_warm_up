#pragma once
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <mutex>
#include <utility>

namespace lab09 {

// Bounded blocking queue (multi-producer, multi-consumer).
// - One mutex guards all state; two condition variables avoid waking the wrong side.
// - Every wait uses a predicate, so spurious wakeups and "notify before wait" are harmless.
// - close() makes shutdown clean: producers get false, consumers drain what is left, then get false.
template <class T>
class BlockingQueue {
public:
    explicit BlockingQueue(std::size_t capacity) : cap_(capacity) {}

    // Blocks while full. Returns false if the queue was closed (item is not stored).
    bool push(T v) {
        std::unique_lock<std::mutex> lk(m_);
        not_full_.wait(lk, [this] { return closed_ || q_.size() < cap_; });
        if (closed_) return false;
        q_.push_back(std::move(v));
        lk.unlock();  // notify after unlocking: the woken thread does not immediately block on the mutex
        not_empty_.notify_one();
        return true;
    }

    // Blocks while empty. Returns false only when closed AND drained.
    bool pop(T& out) {
        std::unique_lock<std::mutex> lk(m_);
        not_empty_.wait(lk, [this] { return closed_ || !q_.empty(); });
        return take(lk, out);
    }

    // Like pop() but gives up after a timeout, so a consumer can never hang forever.
    bool pop_for(T& out, std::chrono::milliseconds timeout) {
        std::unique_lock<std::mutex> lk(m_);
        if (!not_empty_.wait_for(lk, timeout, [this] { return closed_ || !q_.empty(); })) return false;
        return take(lk, out);
    }

    void close() {
        {
            std::lock_guard<std::mutex> lk(m_);
            closed_ = true;
        }
        not_empty_.notify_all();  // wake everybody: each waiter re-checks its predicate
        not_full_.notify_all();
    }

    std::size_t size() const {
        std::lock_guard<std::mutex> lk(m_);
        return q_.size();
    }

private:
    bool take(std::unique_lock<std::mutex>& lk, T& out) {
        if (q_.empty()) return false;  // closed and drained
        out = std::move(q_.front());
        q_.pop_front();
        lk.unlock();
        not_full_.notify_one();
        return true;
    }

    mutable std::mutex m_;
    std::condition_variable not_empty_, not_full_;
    std::deque<T> q_;  // heap-backed for brevity; a ring buffer of cap_ slots avoids allocation
    const std::size_t cap_;
    bool closed_ = false;
};

}  // namespace lab09
