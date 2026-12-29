#pragma once

#include <queue>
#include <thread_pool.hpp>

// A strandis a line of tasks on top of the pool.

// different stand can run in parallel, same strand must work in order

//
class Strand {
  public:
    using Task = std::move_only_function<void()>;

    explicit Strand(ThreadPool &pool) : m_running(false), m_pool(pool) {};

    Strand(const Strand &) = delete;

    Strand &operator=(const Strand &) = delete;

    template <class F, class R = std::invoke_result_t<std::decay_t<F>>>
    [[nodiscard]] std::future<R> post(F &&func) {
        std::packaged_task<R()> task{std::forward<F>(func)};
        std::future<R> result{task.get_future()};
        bool should_submit = false;
        {
            std::scoped_lock lock{m_mutex};
            m_planned.push(std::move(task));
            //  If it is not busy, mark it as busy, and submit to pool ("run next")
            if (!m_running) {
                m_running = true;
                should_submit = true;
            }
        }
        if (should_submit) {
            try {
                (void)m_pool.submit_ignoring_capacity(NextRun{this});
            } catch (const std::logic_error &) {
                drop_all();
                throw;
            }
        }
        return result;
    }

    template <
        class F, class Arg, class... Args,
        class R = std::invoke_result_t<std::decay_t<F>, std::decay_t<Arg>, std::decay_t<Args>...>>
    [[nodiscard]] std::future<R> post(F &&func, Arg &&arg, Args &&...args) {
        return post(std::bind_front(std::forward<F>(func), std::forward<Arg>(arg),
                                    std::forward<Args>(args)...));
    }

  private:
    class NextRun {
      public:
        explicit NextRun(Strand *strand) : m_strand{strand} {}

        void operator()() {
            m_used = true;
            m_strand->run_next();
        }

        ~NextRun() {
            if (!m_used && m_strand->m_pool.m_force_shutdown) {
                m_strand->drop_all();
            }
        }

        NextRun(NextRun &&other) noexcept : m_strand{other.m_strand}, m_used{other.m_used} {
            other.m_used = true;
        }

      private:
        Strand *m_strand;
        bool m_used{false};
    };

    void run_next() {
        while (true) {
            std::unique_lock lock{m_mutex};
            auto task = std::move(m_planned.front());
            m_planned.pop();
            lock.unlock();
            (void)task();
            task = nullptr; // destroy captures now: unlocked, and before the next task can start
            lock.lock();
            if (m_planned.empty()) {
                m_running = false;
                return;
            } else {
                lock.unlock();
                try {
                    (void)m_pool.submit_ignoring_capacity(NextRun{this});
                    return;
                } catch (const std::logic_error &) {
                    // the pool is closed
                    if (m_pool.m_force_shutdown) {
                        drop_all();
                        return;
                    }
                }
            }
        }
    }

    void drop_all() {
        std::queue<Task> dropped;
        std::scoped_lock lock{m_mutex};
        dropped.swap(m_planned);
        m_running = false;
    }

    std::queue<Task> m_planned;
    bool m_running;
    std::mutex m_mutex;
    ThreadPool &m_pool;
};
