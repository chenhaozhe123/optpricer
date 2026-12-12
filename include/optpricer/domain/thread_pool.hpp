#pragma once
#include <condition_variable>
#include <cstddef>
#include <functional>
#include <future>
#include <mutex>
#include <queue>
#include <thread>
#include <vector>

namespace optpricer::domain {

// Lightweight fixed-size thread pool using only the C++20 standard library.
// Reusing worker threads eliminates per-call OS thread creation overhead in Monte Carlo pricing.
class ThreadPool {
public:
    explicit ThreadPool(std::size_t num_threads);
    ~ThreadPool();

    ThreadPool(const ThreadPool&) = delete;
    ThreadPool& operator=(const ThreadPool&) = delete;

    std::size_t size() const noexcept { return workers_.size(); }

    // Submit a callable returning void and obtain a future to synchronize completion.
    std::future<void> submit(std::function<void()> task);

private:
    std::vector<std::thread> workers_;
    std::queue<std::packaged_task<void()>> tasks_;
    std::mutex mutex_;
    std::condition_variable cv_;
    bool stop_{false};
};

}  // namespace optpricer::domain
