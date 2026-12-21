#pragma once

#include <queue>
#include <thread_pool.hpp>

// A strandis a line of tasks on top of the pool.

// different stand can run in parallel, same strand must work in order

//
class Strand {
  public:
    using Task = std::move_only_function<void()>;

    explicit Strand(ThreadPool &pool) : m_pool(pool){};

    Strand(const Strand &) = delete;

    Strand &operator=(const Strand &) = delete;

    template <class F, class R = std::invoke_result_t<std::decay_t<F>>>
    [[nodiscard]] std::future<R> post(F &&func) {
        // 1. If it is busy, then just push the task in the queue

        // 2. If it is not busy, mark it as busy, and submit to pool ("run next")
    }

  private:
    std::queue<Task> m_planned;
    bool m_running;
    std::mutex m_mutex;
    ThreadPool &m_pool;
};