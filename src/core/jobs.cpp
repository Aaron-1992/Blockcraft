#include "core/jobs.h"

#include <algorithm>

#ifdef _WIN32
#include <windows.h>
#elif defined(__linux__)
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif

namespace bc {
namespace {

// The thread that draws goes first when there are more threads than cores.
void yieldToOthers() {
#ifdef _WIN32
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
#elif defined(__linux__)
    setpriority(PRIO_PROCESS, id_t(syscall(SYS_gettid)), 5);
#endif
}

}  // namespace

JobSystem::JobSystem(int threads) {
    if (threads <= 0) threads = std::max(1, int(std::thread::hardware_concurrency()) - 1);
    for (int i = 0; i < threads; ++i) threads_.emplace_back([this] { run(); });
}

JobSystem::~JobSystem() {
    {
        std::lock_guard lock(mutex_);
        stop_ = true;
        queue_ = {};
    }
    wake_.notify_all();
    for (auto& t : threads_) t.join();
}

void JobSystem::submit(float priority, std::function<void()> fn) {
    {
        std::lock_guard lock(mutex_);
        queue_.push({priority, order_++, std::move(fn)});
        ++pending_;
    }
    wake_.notify_one();
}

void JobSystem::clear() {
    std::lock_guard lock(mutex_);
    pending_ -= int(queue_.size());
    queue_ = {};
    if (pending_ == 0) idle_.notify_all();
}

void JobSystem::waitIdle() {
    std::unique_lock lock(mutex_);
    idle_.wait(lock, [this] { return pending_ == 0; });
}

void JobSystem::run() {
    yieldToOthers();
    for (;;) {
        std::function<void()> fn;
        {
            std::unique_lock lock(mutex_);
            wake_.wait(lock, [this] { return stop_ || !queue_.empty(); });
            if (stop_) return;
            fn = std::move(const_cast<Job&>(queue_.top()).fn);
            queue_.pop();
        }
        fn();
        {
            std::lock_guard lock(mutex_);
            if (--pending_ == 0) idle_.notify_all();
        }
    }
}

void parallelFor(int count, const std::function<void(int, int)>& fn) {
    const int n = std::clamp(int(std::thread::hardware_concurrency()), 1, 32);
    if (n == 1 || count < n * 2) { fn(0, count); return; }
    std::vector<std::thread> threads;
    for (int i = 1; i < n; ++i)
        threads.emplace_back([&, i] { fn(int(int64_t(count) * i / n), int(int64_t(count) * (i + 1) / n)); });
    fn(0, count / n);
    for (auto& t : threads) t.join();
}

}  // namespace bc
