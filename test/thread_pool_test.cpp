#include <thread_pool.hpp>

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <future>
#include <latch>
#include <memory>
#include <stdexcept>
#include <thread>
#include <vector>

using namespace std::chrono_literals;

TEST(ThreadPool, ZeroThreadsMeansOne) {
    ThreadPool pool{0};
    EXPECT_EQ(pool.size(), 1u);
}

TEST(ThreadPool, SubmitReturnsValue) {
    ThreadPool pool{2};
    std::future<int> result{pool.submit([] { return 6 * 7; })};
    EXPECT_EQ(result.get(), 42);
}

TEST(ThreadPool, SubmitVoidTask) {
    ThreadPool pool{2};
    bool ran{false};
    std::future<void> result{pool.submit([&ran] { ran = true; })};
    result.get();
    EXPECT_TRUE(ran);
}

TEST(ThreadPool, SubmitWithArguments) {
    ThreadPool pool{2};
    std::future<int> result{pool.submit([](int a, int b) { return a * b; }, 6, 7)};
    EXPECT_EQ(result.get(), 42);
}

TEST(ThreadPool, AcceptsMoveOnlyCapture) {
    ThreadPool pool{2};
    std::unique_ptr<int> value{std::make_unique<int>(21)};
    std::future<int> result{pool.submit([p = std::move(value)] { return *p * 2; })};
    EXPECT_EQ(result.get(), 42);
}

TEST(ThreadPool, ExceptionReachesFuture) {
    ThreadPool pool{2};
    std::future<int> result{pool.submit([]() -> int { throw std::runtime_error{"boom"}; })};
    EXPECT_THROW(result.get(), std::runtime_error);
}

TEST(ThreadPool, RunsEveryTask) {
    ThreadPool pool{4};
    std::atomic<int> counter{0};
    std::vector<std::future<void>> results{};
    for (int i{0}; i < 1000; ++i) {
        results.push_back(pool.submit([&counter] { ++counter; }));
    }
    for (std::future<void> &result : results) {
        result.get();
    }
    EXPECT_EQ(counter.load(), 1000);
}

TEST(ThreadPool, DestructorFinishesQueuedTasks) {
    std::atomic<int> counter{0};
    {
        ThreadPool pool{1};
        for (int i{0}; i < 100; ++i) {
            (void)pool.submit([&counter] {
                std::this_thread::sleep_for(100us);
                ++counter;
            });
        }
    }
    EXPECT_EQ(counter.load(), 100);
}

TEST(ThreadPool, TasksRunInParallel) {
    constexpr int thread_count{4};
    ThreadPool pool{thread_count};
    std::latch all_started{thread_count};
    std::vector<std::future<bool>> results{};
    for (int i{0}; i < thread_count; ++i) {
        results.push_back(pool.submit([&all_started] {
            all_started.count_down();
            // Only true if all tasks run at the same time; gives up after 5s.
            const std::chrono::steady_clock::time_point deadline{std::chrono::steady_clock::now() +
                                                                 5s};
            while (!all_started.try_wait()) {
                if (std::chrono::steady_clock::now() > deadline) {
                    return false;
                }
                std::this_thread::yield();
            }
            return true;
        }));
    }
    for (std::future<bool> &result : results) {
        EXPECT_TRUE(result.get());
    }
}

TEST(ThreadPool, WaitIdleOnEmptyPoolReturns) {
    ThreadPool pool{2};
    pool.wait_idle();
    SUCCEED();
}

TEST(ThreadPool, WaitIdleWaitsForAllTasks) {
    ThreadPool pool{4};
    std::atomic<int> counter{0};
    for (int i{0}; i < 200; ++i) {
        (void)pool.submit([&counter] {
            std::this_thread::sleep_for(1ms);
            ++counter;
        });
    }
    pool.wait_idle();
    EXPECT_EQ(counter.load(), 200);
}

TEST(ThreadPool, WaitIdleCanBeCalledRepeatedly) {
    ThreadPool pool{2};
    std::atomic<int> counter{0};
    for (int round{1}; round <= 3; ++round) {
        for (int i{0}; i < 10; ++i) {
            (void)pool.submit([&counter] { ++counter; });
        }
        pool.wait_idle();
        EXPECT_EQ(counter.load(), round * 10);
    }
}

TEST(ThreadPool, ManyThreadsSubmitAtOnce) {
    ThreadPool pool{4};
    std::atomic<int> counter{0};
    std::vector<std::jthread> producers{};
    for (int p{0}; p < 4; ++p) {
        producers.emplace_back([&pool, &counter] {
            for (int i{0}; i < 250; ++i) {
                (void)pool.submit([&counter] { ++counter; });
            }
        });
    }
    producers.clear(); // joins the producers
    pool.wait_idle();
    EXPECT_EQ(counter.load(), 1000);
}

TEST(ThreadPool, PoolWithSmallQueueRunsEveryTask) {
    ThreadPool pool{2, 3};
    std::atomic<int> counter{0};
    std::vector<std::jthread> producers{};
    for (int p{0}; p < 125; ++p) {
        producers.emplace_back([&pool, &counter] {
            for (int i = 0; i < 4; ++i)
                (void)pool.submit([&counter] { ++counter; });
        });
    }
    producers.clear(); // joins the producers
    pool.wait_idle();
    EXPECT_EQ(counter.load(), 500);
}

TEST(ThreadPool, SubmitAfterShutdownThrows) {
    ThreadPool pool{2};
    pool.shutdown();
    EXPECT_THROW((void)pool.submit([] {}), std::logic_error);
}

TEST(ThreadPool, ShutdownFinishesAllSubmittedTasksBeforeReturning) {
    ThreadPool pool{2};
    std::vector<std::future<int>> results{};
    for (int i{0}; i < 100; ++i) {
        results.push_back(pool.submit([i] { return i; }));
    }
    pool.shutdown();
    for (int i{0}; i < 100; ++i) {
        ASSERT_EQ(results[i].wait_for(0ms), std::future_status::ready);
        EXPECT_EQ(results[i].get(), i);
    }
}

TEST(ThreadPool, ShutdownCanBeCalledTwice) {
    ThreadPool pool{2};
    pool.shutdown();
    EXPECT_NO_THROW(pool.shutdown());
    EXPECT_THROW((void)pool.submit([] {}), std::logic_error);
}

TEST(ThreadPool, ConcurrentShutdownIsSafe) {
    ThreadPool pool{2};

    std::vector<std::future<int>> results{};
    for (int i{0}; i < 100; ++i) {
        results.push_back(pool.submit([i] { return i; }));
    }
    std::latch gate{2};
    {
        std::jthread shutdown_1{[&] {
            gate.arrive_and_wait();
            pool.shutdown();
        }};
        std::jthread shutdown_2{[&] {
            gate.arrive_and_wait();
            pool.shutdown();
        }};
    }
    for (int i{0}; i < 100; ++i) {
        ASSERT_EQ(results[i].wait_for(0ms), std::future_status::ready);
        EXPECT_EQ(results[i].get(), i);
    }
}

TEST(ThreadPool, ShutdownNowOnEmptyPoolReturnsNoTasks) {
    ThreadPool pool{2};
    EXPECT_TRUE(pool.shutdown_now().empty());
    EXPECT_THROW((void)pool.submit([] {}), std::logic_error);
    pool.wait_idle();
}

TEST(ThreadPool, ShutdownNowReturnsQueuedTasks) {
    std::promise<void> started;
    std::promise<void> release;

    auto started_future = started.get_future();
    auto release_future = release.get_future();

    ThreadPool pool{1, 5};
    auto running = pool.submit([&] {
        started.set_value();
        release_future.wait();
    });
    started_future.wait();
    // Now I am sure that it is running
    std::vector<int> result(5, -1);
    for (int i = 0; i < 5; ++i) {
        (void)pool.submit([&result, i] { result[i] = i; });
    }
    // The 5 tasks above are surely in the queue;
    auto shutdown = std::async(std::launch::async, [&pool] { return pool.shutdown_now(); });

    EXPECT_THROW((void)pool.submit([] {}), std::logic_error);
    EXPECT_EQ(shutdown.wait_for(0ms), std::future_status::timeout);
    release.set_value();

    auto queued = shutdown.get();
    running.get();

    ASSERT_EQ(queued.size(), 5);

    // None of the queued tasks should have run.
    EXPECT_EQ(result, (std::vector<int>{-1, -1, -1, -1, -1}));

    pool.wait_idle();
}