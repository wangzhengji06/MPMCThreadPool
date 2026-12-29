#include <strand.hpp>
#include <thread_pool.hpp>

#include <gtest/gtest.h>

#include <algorithm>
#include <future>
#include <latch>
#include <stdexcept>
#include <thread>
#include <vector>

using namespace std::chrono_literals;

TEST(Strand, RunTasksInOrder) {
    ThreadPool pool{4, 4};
    Strand strand{pool};
    std::vector<int> ticks{};
    std::mutex mutex;

    for (int i{0}; i < 10'000; ++i) {
        (void)strand.post([&mutex, &ticks, i] {
            std::scoped_lock lock{mutex};
            ticks.push_back(i);
        });
    }
    pool.wait_idle();
    ASSERT_EQ(ticks.size(), 10'000);
    EXPECT_TRUE(std::ranges::is_sorted(ticks));
}

TEST(Strand, RunTaskOnceATime) {
    const int num_threads{4};
    ThreadPool pool{num_threads};
    Strand strand{pool};
    std::latch start_gate(num_threads);
    int observee{0};
    {
        std::vector<std::jthread> threads{};
        for (int i = 0; i < num_threads; ++i) {
            threads.emplace_back([&start_gate, &strand, &observee] {
                start_gate.arrive_and_wait();
                for (int j{0}; j < 10'000; ++j) {
                    (void)strand.post([&observee] { ++observee; });
                }
            });
        }
    }
    pool.wait_idle();
    EXPECT_EQ(observee, num_threads * 10'000);
}

TEST(Strand, TwoStrandsRunInParallel) {
    ThreadPool pool{2, 2};
    Strand strand_a{pool};
    Strand strand_b{pool};
    // I need to create a scenario where strand a and strand b both blocks.
    // Then I can in the main thread and send a signal to let them both finish.
    std::promise<void> started_a;
    std::promise<void> release_a;

    auto started_future_a = started_a.get_future();
    auto release_future_a = release_a.get_future();

    std::promise<void> started_b;
    std::promise<void> release_b;

    auto started_future_b = started_b.get_future();
    auto release_future_b = release_b.get_future();

    (void)strand_a.post([&started_a, &release_future_a] {
        started_a.set_value();
        release_future_a.wait();
    });

    (void)strand_b.post([&started_b, &release_future_b] {
        started_b.set_value();
        release_future_b.wait();
    });
    started_future_a.wait();
    started_future_b.wait();

    release_a.set_value();
    release_b.set_value();
    pool.wait_idle();
}

TEST(Strand, ExceptionStillRunsNext) {
    ThreadPool pool{2};
    Strand strand{pool};
    std::promise<void> release;
    std::future<void> release_future{release.get_future()};

    std::future<void> first{strand.post([&release_future] {
        release_future.wait();
        throw std::runtime_error{"boom"};
    })};
    std::future<int> second{strand.post([] { return 42; })};
    release.set_value();

    EXPECT_THROW(first.get(), std::runtime_error);
    EXPECT_EQ(second.get(), 42);
    pool.wait_idle();
}

TEST(Strand, NestedStrand) {
    ThreadPool pool{4, 1};
    Strand strand{pool};
    auto result{strand.post([&strand] { return strand.post([] { return 1; }); })};
    EXPECT_EQ(result.get().get(), 1);
    std::latch start_gate(4);
    int observee{0};
    {
        std::vector<std::jthread> threads{};
        for (int i = 0; i < 4; ++i) {
            threads.emplace_back([&start_gate, &strand, &observee] {
                start_gate.arrive_and_wait();
                for (int j{0}; j < 10'000; ++j) {
                    (void)strand.post([&observee] { ++observee; });
                }
            });
        }
    }
    pool.wait_idle();
    EXPECT_EQ(observee, 4 * 10'000);
}

TEST(Strand, StrandNeverWaitForRoom) {
    ThreadPool pool{1, 1}; // one worker, room for one task
    Strand strand{pool};
    std::latch running{1};
    std::latch go{1};
    (void)strand.post([&running, &go] {
        running.count_down();
        go.wait();
    });
    running.wait();
    (void)strand.post([] {}); // waits inside the strand
    (void)pool.submit([] {}); // now the queue is full
    go.count_down();
    pool.wait_idle();
}

TEST(Strand, TaskCallStrandPostWhenPoolIsFull) {
    ThreadPool pool{1, 1}; // one worker, room for one task
    Strand strand{pool};
    std::latch go{1};
    std::latch started{1};
    bool ran{false};
    (void)pool.submit([&started, &go, &strand, &ran] {
        started.count_down();
        go.wait();
        (void)strand.post([&ran] { ran = true; });
    });
    started.wait();
    (void)pool.submit([] {});
    go.count_down();
    pool.wait_idle();
    EXPECT_TRUE(ran);
}

TEST(Strand, ShutDownStillRunsStrandTasks) {
    ThreadPool pool{2};
    Strand strand{pool};
    std::latch started{1};

    std::vector<int> ticks;
    (void)strand.post([&started] { started.wait(); });
    for (int i{0}; i < 1000; ++i) {
        (void)strand.post([&ticks, i] { ticks.push_back(i); });
    }
    auto shutdown = std::async(std::launch::async, [&pool] { return pool.shutdown(); });
    while (true) {
        try {
            (void)pool.submit([] {});
            std::this_thread::sleep_for(100ms);
        } catch (const std::logic_error &e) {
            break;
        }
    }
    // here the pool is really marked as close.
    // Now start the task.
    started.count_down();
    shutdown.get();
    ASSERT_EQ(ticks.size(), 1000u);
    EXPECT_TRUE(std::ranges::is_sorted(ticks));
}

TEST(Strand, ShutDownNowMakeFutureThrow) {
    ThreadPool pool{2};
    Strand strand{pool};
    std::latch started{1};

    std::vector<int> ticks;
    std::vector<std::future<void>> results;
    (void)strand.post([&started] { started.wait(); });
    for (int i{0}; i < 1000; ++i) {
        results.push_back(strand.post([&ticks, i] { ticks.push_back(i); }));
    }
    auto shutdown = std::async(std::launch::async, [&pool] { return pool.shutdown_now(); });
    while (true) {
        try {
            (void)pool.submit([] {});
            std::this_thread::sleep_for(100ms);
        } catch (const std::logic_error &e) {
            break;
        }
    }
    // here the pool is really marked as close.
    // Now start the task.
    started.count_down();
    (void)shutdown.get();

    EXPECT_TRUE(ticks.empty());
    for (auto &result : results) {
        ASSERT_EQ(result.wait_for(0ms), std::future_status::ready);
        EXPECT_THROW(result.get(), std::future_error);
    }
}

TEST(Strand, ShutDownNowMakeFutureThrowWhenStrandIsWaitingInQueue) {
    ThreadPool pool{1, 1};
    Strand strand{pool};
    std::latch started{1};

    std::vector<int> ticks;
    std::vector<std::future<void>> results;
    (void)pool.submit([&started] { started.wait(); });
    for (int i{0}; i < 1000; ++i) {
        results.push_back(strand.post([&ticks, i] { ticks.push_back(i); }));
    }
    auto shutdown = std::async(std::launch::async, [&pool] { return pool.shutdown_now(); });
    while (true) {
        try {
            (void)pool.submit([] {});
            std::this_thread::sleep_for(100ms);
        } catch (const std::logic_error &e) {
            break;
        }
    }
    // here the pool is really marked as close.
    // Now start the task.
    started.count_down();
    (void)shutdown.get();

    EXPECT_TRUE(ticks.empty());
    for (auto &result : results) {
        ASSERT_EQ(result.wait_for(0ms), std::future_status::ready);
        EXPECT_THROW(result.get(), std::future_error);
    }
}