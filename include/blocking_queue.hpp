#pragma once

#include <condition_variable>
#include <cstddef>
#include <limits>
#include <mutex>
#include <optional>
#include <queue>
#include <stdexcept>
#include <utility>
#include <vector>

// A queue that many threads can push to and pop from at the same time
// (multiple producers, multiple consumers). pop() waits for an item.
template <class T> class BlockingQueue {
  public:
    explicit BlockingQueue(std::size_t capacity = std::numeric_limits<std::size_t>::max())
        : m_capacity{capacity} {
        // TODO: throw std::invalid_argument if capacity is 0. Why is 0 useless?
        if (m_capacity == 0) {
            throw std::invalid_argument("0 capacity is not allowed");
        }
    }

    [[nodiscard]] std::size_t capacity() const noexcept { return m_capacity; }

    // Returns false, and drops the value, if the queue is closed.
    bool push(T value) {
        {
            std::unique_lock lock{m_mutex};
            m_not_full.wait(lock, [this]() { return m_items.size() < m_capacity || m_closed; });
            if (m_closed) {
                return false;
            }
            m_items.push(std::move(value));
        }
        m_not_empty.notify_one();
        return true;
    }

    bool push_ignoring_capacity(T value) {
        {
            std::scoped_lock lock{m_mutex};
            if (m_closed) {
                return false;
            }
            m_items.push(std::move(value));
        }
        m_not_empty.notify_one();
        return true;
    }

    bool try_push(T value) {
        std::unique_lock lock{m_mutex};
        if (m_closed || m_items.size() >= m_capacity) {
            return false;
        }
        m_items.push(std::move(value));
        lock.unlock();
        m_not_empty.notify_one();
        return true;
    }

    // Waits for an item. Returns std::nullopt only when the queue is closed
    // and empty, so the items that are left are still handed out.
    std::optional<T> pop() {
        // TODO 1: lock m_mutex with a std::unique_lock
        std::unique_lock lock{m_mutex};
        // TODO 2: wait on m_not_empty until there is an item OR m_closed
        m_not_empty.wait(lock, [this]() { return !m_items.empty() || m_closed; });
        // TODO 3: return take_front()
        auto result = take_front();
        lock.unlock();
        m_not_full.notify_one();
        return result;
    }

    // Never waits. Returns std::nullopt if the queue is empty.
    std::optional<T> try_pop() {
        // TODO: lock m_mutex, return take_front()
        std::unique_lock lock{m_mutex};
        auto result = take_front();
        lock.unlock();
        if (result.has_value()) {
            m_not_full.notify_one();
        }
        return result;
    }

    // No more pushes. Wakes every waiting consumer.
    void close() {
        // TODO 1: lock m_mutex, set m_closed to true
        {
            std::scoped_lock lock{m_mutex};
            m_closed = true;
        }
        // TODO 2: unlock (end the block), then wake ALL waiting consumers
        m_not_empty.notify_all();
        m_not_full.notify_all();
    }

    // remove everything that is queued and return it, oldest first.
    std::vector<T> drain() {
        std::vector<T> unfinished;
        {
            std::scoped_lock lock{m_mutex};
            while (!m_items.empty()) {
                unfinished.push_back(std::move(m_items.front()));
                m_items.pop();
            }
        }
        m_not_full.notify_all();
        return unfinished;
    }

    std::vector<T> close_and_drain() {
        std::vector<T> unfinished;
        {
            std::scoped_lock lock{m_mutex};
            m_closed = true;
            while (!m_items.empty()) {
                unfinished.push_back(std::move(m_items.front()));
                m_items.pop();
            }
        }
        // TODO 2: unlock (end the block), then wake ALL waiting consumers
        m_not_empty.notify_all();
        m_not_full.notify_all();
        return unfinished;
    }

  private:
    // Only call with m_mutex locked.
    std::optional<T> take_front() {
        if (m_items.empty()) {
            return std::nullopt;
        }
        std::optional<T> value{std::move(m_items.front())};
        m_items.pop();
        return value;
    }

    std::mutex m_mutex{};
    std::condition_variable m_not_empty{};
    std::queue<T> m_items{};
    bool m_closed{false};
    std::condition_variable m_not_full{};
    std::size_t m_capacity;
};
