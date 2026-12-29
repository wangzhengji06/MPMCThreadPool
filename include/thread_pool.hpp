#pragma once

#include <blocking_queue.hpp>

#include <condition_variable>
#include <cstddef>
#include <functional>
#include <future>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <thread>
#include <type_traits>
#include <utility>
#include <vector>

class ThreadPool {
  public:
    using Task = std::move_only_function<void()>;
    explicit ThreadPool(std::size_t thread_count = std::thread::hardware_concurrency(),
                        std::size_t queue_capacity = std::numeric_limits<std::size_t>::max())
        : m_tasks{queue_capacity} {
        if (thread_count == 0) {
            thread_count = 1;
        }
        m_workers.reserve(thread_count);
        for (std::size_t i{0}; i < thread_count; ++i) {
            m_workers.emplace_back([this] { worker_loop(); });
        }
    }

    ThreadPool(const ThreadPool &) = delete;
    ThreadPool &operator=(const ThreadPool &) = delete;

    // Workers finish all queued tasks, then m_workers joins them.
    ~ThreadPool() {
        // TODO: close the queue, so the workers stop once it is empty
        shutdown();
    }

    template <class F, class R = std::invoke_result_t<std::decay_t<F>>>
    [[nodiscard]] std::future<R> submit(F &&func) {
        std::packaged_task<R()> task{std::forward<F>(func)};
        std::future<R> result{task.get_future()};
        {
            std::scoped_lock<std::mutex> lock{m_idle_mutex};
            ++m_pending;
        }
        if (!m_tasks.push(std::move(task))) {
            task_done();
            throw std::logic_error{"submit on a closed ThreadPool"};
        }
        return result;
    }

    template <
        class F, class Arg, class... Args,
        class R = std::invoke_result_t<std::decay_t<F>, std::decay_t<Arg>, std::decay_t<Args>...>>
    [[nodiscard]] std::future<R> submit(F &&func, Arg &&arg, Args &&...args) {
        return submit(std::bind_front(std::forward<F>(func), std::forward<Arg>(arg),
                                      std::forward<Args>(args)...));
    }

    // Blocks until every submitted task has finished. Never call from a task.
    void wait_idle() {
        std::unique_lock<std::mutex> lock{m_idle_mutex};
        m_idle_cv.wait(lock, [this] { return m_pending == 0; });
    }

    [[nodiscard]] std::size_t size() const noexcept { return m_workers.size(); }

    // Blocks until all the tasks in the queu is finished, submission not allowed. Never call from a
    // task.
    void shutdown() {
        m_tasks.close();
        std::call_once(m_joined_once, [this]() {
            for (auto &worker : m_workers) {
                worker.join();
            }
        });
    }

    [[nodiscard]] std::vector<Task> shutdown_now() {
        // lock and drain the queue, then close the queue.
        // also deduce the m_pending from it
        std::vector<Task> unfinished;
        {
            std::scoped_lock lock{m_idle_mutex};
            m_force_shutdown = true;
            unfinished = m_tasks.close_and_drain();
            m_pending -= unfinished.size();
            if (m_pending == 0) {
                m_idle_cv.notify_all();
            }
        }
        std::call_once(m_joined_once, [this]() {
            for (auto &worker : m_workers) {
                worker.join();
            }
        });
        return unfinished;
    }

  private:
    void worker_loop() {
        // TODO: pop tasks from m_tasks until pop() returns std::nullopt.
        //       Run each task, then call task_done().
        while (true) {
            // get the task
            auto task{m_tasks.pop()};
            // check whether to exit
            if (!task.has_value())
                break;
            // execute the task
            (*task)();
            task.reset(); // make sure task is cleaned up
            // update pending customer and notify the idle waiters
            task_done();
        }
    }

    void task_done() {
        std::scoped_lock<std::mutex> lock{m_idle_mutex};
        --m_pending;
        if (m_pending == 0) {
            m_idle_cv.notify_all();
        }
    }

    // Each strand has at most one task in the queue, so this is allowable.
    template <class F, class R = std::invoke_result_t<std::decay_t<F>>>
    [[nodiscard]] std::future<R> submit_ignoring_capacity(F &&task) {
        std::packaged_task<R()> p_task{std::forward<F>(task)};
        std::future<R> result{p_task.get_future()};
        {
            std::scoped_lock<std::mutex> lock{m_idle_mutex};
            ++m_pending;
        }
        if (!m_tasks.push_ignoring_capacity(std::move(p_task))) {
            task_done();
            throw std::logic_error{"submit on a closed ThreadPool"};
        }
        return result;
    }

    friend class Strand;
    // Queued plus running tasks.
    std::size_t m_pending{0};
    std::mutex m_idle_mutex{};
    std::condition_variable m_idle_cv{};
    BlockingQueue<Task> m_tasks{};
    std::once_flag m_joined_once{};
    std::atomic<bool> m_force_shutdown{false};
    // Declared last, so it is destroyed first: the workers are joined while
    // the queue and the counter still exist.
    std::vector<std::jthread> m_workers{};
};
