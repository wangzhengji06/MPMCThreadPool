#include <blocking_queue.hpp>

#include <gtest/gtest.h>

#include <atomic>
#include <chrono>
#include <future>
#include <optional>
#include <thread>
#include <vector>

using namespace std::chrono_literals;

TEST(BoundedQueue, ZeroCapacityThrows) {
    EXPECT_THROW(BlockingQueue<int> queue{0}, std::invalid_argument);
}

TEST(BoundedQueue, TryPushFailsWhenFull) {
    BlockingQueue<int> queue{2};
    queue.try_push(1);
    queue.try_push(2);
    EXPECT_EQ(queue.try_push(3), false);
}

TEST(BoundedQueue, PushWaitsWhileFull) {
    BlockingQueue<int> queue{1};
    queue.push(1);
    std::atomic<bool> pushed{false};
    std::jthread producer{[&queue, &pushed] {
        queue.push(2);
        pushed = true;
    }};
    std::this_thread::sleep_for(50ms);
    EXPECT_FALSE(pushed.load()); // still waiting: the queue is full
    EXPECT_EQ(queue.pop(), 1);   // makes room
    EXPECT_EQ(queue.pop(), 2);
    producer.join();
    EXPECT_TRUE(pushed.load()); // still waiting: the queue is full
}

TEST(BoundedQueue, CloseWakesWaitingProducer) {
    BlockingQueue<int> queue{1};
    queue.push(1);
    std::future<bool> result{std::async(std::launch::async, [&queue] { return queue.push(2); })};
    std::this_thread::sleep_for(50ms);
    queue.close();
    EXPECT_FALSE(result.get());
}

TEST(BoundedQueue, TryPopMakesRoom) {
    BlockingQueue<int> queue{1};
    queue.push(1);
    std::atomic<bool> pushed{false};
    std::jthread producer{[&queue, &pushed] {
        queue.push(2);
        pushed = true;
    }};
    std::this_thread::sleep_for(50ms);
    EXPECT_FALSE(pushed.load()); // still waiting: the queue is full
    queue.try_pop();
    producer.join();
    EXPECT_TRUE(pushed.load());
    queue.close();
}

TEST(BoundedQueue, ManyProducersManyConsumers) {
    constexpr int producer_count{4};
    constexpr int consumer_count{4};
    constexpr long items_per_producer{10'000};
    BlockingQueue<int> queue{4};

    // Each consumer adds up what it pops into its own slot: no data race.
    std::vector<long> sums(consumer_count, 0);
    {
        std::vector<std::jthread> consumers{};
        for (int c{0}; c < consumer_count; ++c) {
            // adding threads that makes sums[c] += *value, and value is popped from the queue
            consumers.emplace_back([&queue, &sums, c] {
                while (std::optional<int> value{queue.pop()}) {
                    sums[c] += *value;
                }
            });
        }
        {
            std::vector<std::jthread> producers{};
            for (int p{0}; p < producer_count; ++p) {
                producers.emplace_back([&queue] {
                    // just keeps adding 1 to items_per_producer
                    for (int i{1}; i <= items_per_producer; ++i) {
                        queue.push(i);
                    }
                });
            }
        } // all producers joined here
        // after the queue is closed, it will wake up all the consumers
        queue.close();
    } // all consumers joined here

    long total{0};
    for (const long sum : sums) {
        total += sum;
    }
    constexpr long expected{producer_count * items_per_producer * (items_per_producer + 1) / 2};
    EXPECT_EQ(total, expected);
}
