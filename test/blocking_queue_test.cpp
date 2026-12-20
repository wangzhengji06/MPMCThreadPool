#include <blocking_queue.hpp>

#include <gtest/gtest.h>

#include <chrono>
#include <memory>
#include <optional>
#include <thread>
#include <vector>

using namespace std::chrono_literals;

TEST(BlockingQueue, PopsInFifoOrder) {
    BlockingQueue<int> queue{};
    queue.push(1);
    queue.push(2);
    queue.push(3);
    EXPECT_EQ(queue.pop(), 1);
    EXPECT_EQ(queue.pop(), 2);
    EXPECT_EQ(queue.pop(), 3);
}

TEST(BlockingQueue, TryPopOnEmptyQueueReturnsNullopt) {
    BlockingQueue<int> queue{};
    EXPECT_EQ(queue.try_pop(), std::nullopt);
}

TEST(BlockingQueue, PopWaitsForPush) {
    BlockingQueue<int> queue{};
    std::jthread producer{[&queue] {
        std::this_thread::sleep_for(50ms);
        queue.push(42);
    }};
    EXPECT_EQ(queue.pop(), 42);
}

TEST(BlockingQueue, CloseWakesWaitingConsumer) {
    BlockingQueue<int> queue{};
    std::jthread closer{[&queue] {
        std::this_thread::sleep_for(50ms);
        queue.close();
    }};
    EXPECT_EQ(queue.pop(), std::nullopt);
}

TEST(BlockingQueue, ItemsLeftAfterCloseAreStillPopped) {
    BlockingQueue<int> queue{};
    queue.push(1);
    queue.push(2);
    queue.close();
    EXPECT_EQ(queue.pop(), 1);
    EXPECT_EQ(queue.pop(), 2);
    EXPECT_EQ(queue.pop(), std::nullopt);
}

TEST(BlockingQueue, PushAfterCloseFails) {
    BlockingQueue<int> queue{};
    queue.close();
    EXPECT_FALSE(queue.push(1));
    EXPECT_EQ(queue.try_pop(), std::nullopt);
}

TEST(BlockingQueue, WorksWithMoveOnlyType) {
    BlockingQueue<std::unique_ptr<int>> queue{};
    queue.push(std::make_unique<int>(42));
    std::optional<std::unique_ptr<int>> value{queue.pop()};
    ASSERT_TRUE(value.has_value());
    EXPECT_EQ(**value, 42);
}

TEST(BlockingQueue, ManyProducersManyConsumers) {
    constexpr int producer_count{4};
    constexpr int consumer_count{4};
    constexpr long items_per_producer{10'000};
    BlockingQueue<int> queue{};

    // Each consumer adds up what it pops into its own slot: no data race.
    std::vector<long> sums(consumer_count, 0);
    {
        std::vector<std::jthread> consumers{};
        for (int c{0}; c < consumer_count; ++c) {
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
                    for (int i{1}; i <= items_per_producer; ++i) {
                        queue.push(i);
                    }
                });
            }
        } // all producers joined here
        queue.close();
    } // all consumers joined here

    long total{0};
    for (const long sum : sums) {
        total += sum;
    }
    constexpr long expected{producer_count * items_per_producer * (items_per_producer + 1) / 2};
    EXPECT_EQ(total, expected);
}

TEST(BlockingQueue, DrainReturnsItemsInFifoOrderAndLeavesQueueOpen) {
    BlockingQueue<int> queue{3};
    queue.push(3);
    queue.push(1);
    queue.push(2);

    EXPECT_EQ(queue.drain(), (std::vector<int>{3, 1, 2}));
    EXPECT_EQ(queue.try_pop(), std::nullopt);
    EXPECT_TRUE(queue.drain().empty());
}

TEST(BlockingQueue, DrainAfterCloseLeavesQueueClosed) {
    BlockingQueue<int> queue{};
    queue.push(10);
    queue.push(20);
    queue.close();

    EXPECT_EQ(queue.drain(), (std::vector<int>{10, 20}));
    EXPECT_FALSE(queue.push(30));
    EXPECT_EQ(queue.pop(), std::nullopt);
}

TEST(BlockingQueue, DrainWakesBlockedProducers) {
    BlockingQueue<int> queue{2};
    queue.push(10);
    queue.push(20);
    std::jthread producer{[&queue] { queue.push(42); }};
    std::jthread producer_2{[&queue] { queue.push(43); }};
    EXPECT_EQ(queue.drain(), (std::vector<int>{10, 20}));
    EXPECT_EQ(queue.pop(), 10);
    EXPECT_EQ(queue.pop(), 20);
}
