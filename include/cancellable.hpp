#pragma once

#include <stdexcept>
#include <thread_pool.hpp>

// The future of a task that was cancelled before it started throws this.
class TaskCancelled : public std::runtime_error { /* ... */
  public:
    TaskCancelled() : std::runtime_error{"task was cancelled before it started"} {}
};

template <class R> struct CancellableTask {
    std::future<R> result;
    std::stop_source stop;
};

// func is called as func(std::stop_token).
template <class F, class R = std::invoke_result_t<std::decay_t<F> &, std::stop_token>>
[[nodiscard]] CancellableTask<R> submit_cancellable(ThreadPool &pool, F &&func) {
    std::stop_source stop_source;
    auto result =
        pool.submit([func = std::forward<F>(func), token = stop_source.get_token()]() mutable -> R {
            if (!token.stop_requested())
                return func(token);
            else
                throw TaskCancelled{};
        });
    return {std::move(result), stop_source};
}

// This function does not work for void worker.
template <class R, class Rep, class Period>
[[nodiscard]] std::optional<R> get_or_cancel(CancellableTask<R> &task,
                                             std::chrono::duration<Rep, Period> timeout) {
    if (task.result.wait_for(timeout) == std::future_status::timeout) {
        task.stop.request_stop();
        return std::nullopt;
    }
    return task.result.get();
}