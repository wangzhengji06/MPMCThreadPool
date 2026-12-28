#include <cancellable.hpp>
#include <thread_pool.hpp>

#include <gtest/gtest.h>

#include <future>
#include <latch>
#include <stdexcept>
#include <thread>

using namespace std::chrono_literals;

TEST(Cancellable, CancelOneLeavesOthersRunning) {
    std::latch started{2};
    std::latch release{1};
    ThreadPool pool{2};

    auto a{submit_cancellable(pool, [&started](std::stop_token token) {
        started.count_down();
        for (int i{0}; i < 500; ++i) {
            if (token.stop_requested())
                return true;
            std::this_thread::sleep_for(10ms);
        }
        return false;
    })};

    auto b{submit_cancellable(pool, [&started, &release](std::stop_token token) {
        started.count_down();
        release.wait();
        return token.stop_requested();
    })};

    started.wait();
    a.stop.request_stop();
    EXPECT_EQ(a.result.get(), true);
    release.count_down();
    EXPECT_EQ(b.result.get(), false);
}

TEST(Cancellable, RunningTaskStopsEarly) {
    std::latch started{1};
    ThreadPool pool{1};

    auto a{submit_cancellable(pool, [&started](std::stop_token token) {
        started.count_down();
        for (int i{0}; i < 500; ++i) {
            if (token.stop_requested())
                return true;
            std::this_thread::sleep_for(10ms);
        }
        return false;
    })};

    started.wait();
    a.stop.request_stop();
    EXPECT_EQ(a.result.get(), true);
}

TEST(Cancellable, CancelTaskBeforeStartThrows) {
    std::latch started{1};
    std::latch release{1};
    ThreadPool pool{1};
    bool ran{false};

    auto blocker{pool.submit([&started, &release] {
        started.count_down();
        release.wait();
    })};

    started.wait();
    auto victim{submit_cancellable(pool, [&ran](std::stop_token) { ran = true; })};
    victim.stop.request_stop();
    release.count_down();
    EXPECT_THROW(victim.result.get(), TaskCancelled);
    EXPECT_FALSE(ran);
}

TEST(Cancellable, CancelTaskAfterRunDoNothing) {
    ThreadPool pool{1};

    auto task{submit_cancellable(pool, [](std::stop_token) { return 42; })};

    task.result.wait();
    task.stop.request_stop();
    EXPECT_EQ(task.result.get(), 42);
}

TEST(Cancellable, ExceptionReachesFuture) {
    ThreadPool pool{1};
    auto task{submit_cancellable(
        pool, [](std::stop_token) -> int { throw std::invalid_argument{"boom"}; })};
    EXPECT_THROW(task.result.get(), std::invalid_argument);
}

TEST(GetOrCancel, ReturnsValueInTime) {
    ThreadPool pool{1};
    auto task{submit_cancellable(pool, [](std::stop_token) { return 42; })};
    EXPECT_EQ(get_or_cancel(task, 1s).value(), 42);
}

TEST(Cancellable, TimeoutReturnsWaitError) {
    std::latch started{1};
    ThreadPool pool{1};
    auto task{submit_cancellable(pool, [&started](std::stop_token token) {
        started.count_down();
        for (int i{0}; i < 200; ++i) {
            if (token.stop_requested()) {
                std::this_thread::sleep_for(500ms);
                return true;
            }
            std::this_thread::sleep_for(10ms);
        }
        return false;
    })};
    started.wait();
    const auto start{std::chrono::steady_clock::now()};
    EXPECT_EQ(get_or_cancel(task, 50ms).error(), WaitError::timed_out);
    EXPECT_LT(std::chrono::steady_clock::now() - start, 300ms);
    EXPECT_TRUE(task.result.get());
}