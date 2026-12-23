// Worker threads fed from one priority queue. Jobs must not block on each other.
#pragma once
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <queue>
#include <thread>
#include <vector>

namespace bc {

class JobSystem {
public:
    explicit JobSystem(int threads = 0);   // 0 = all cores but the main thread's
    ~JobSystem();
    JobSystem(const JobSystem&) = delete;
    JobSystem& operator=(const JobSystem&) = delete;

    void submit(float priority, std::function<void()> fn);   // lower runs first
    void clear();                                            // drops everything that has not started
    void waitIdle();
    int pending() const { return pending_.load(std::memory_order_relaxed); }
    int threadCount() const { return int(threads_.size()); }

private:
    struct Job {
        float priority;
        uint64_t order;
        std::function<void()> fn;
        bool operator<(const Job& o) const { return priority != o.priority ? priority > o.priority : order > o.order; }
    };
    void run();

    std::vector<std::thread> threads_;
    std::priority_queue<Job> queue_;
    std::mutex mutex_;
    std::condition_variable wake_, idle_;
    std::atomic<int> pending_{0};
    uint64_t order_ = 0;
    bool stop_ = false;
};

// Splits [0, count) over all cores and waits. For load-time work such as the planet simulation.
void parallelFor(int count, const std::function<void(int begin, int end)>& fn);

}  // namespace bc
