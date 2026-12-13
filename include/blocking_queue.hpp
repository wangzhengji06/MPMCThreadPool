#pragma once

#include <condition_variable>
#include <mutex>
#include <optional>
#include <queue>
#include <utility>

// A queue that many threads can push to and pop from at the same time
// (multiple producers, multiple consumers). pop() waits for an item.
template<class T>
class BlockingQueue {
public:
  // Returns false, and drops the value, if the queue is closed.
  bool push(T value)
  {
    // TODO 1: lock m_mutex with a std::scoped_lock; if m_closed, return false
    // TODO 2: m_items.push(std::move(value))
    // TODO 3: unlock (end the block), then wake ONE waiting consumer
    (void)value;
    return false;
  }

  // Waits for an item. Returns std::nullopt only when the queue is closed
  // and empty, so the items that are left are still handed out.
  std::optional<T> pop()
  {
    // TODO 1: lock m_mutex with a std::unique_lock
    // TODO 2: wait on m_not_empty until there is an item OR m_closed
    // TODO 3: return take_front()
    return std::nullopt;
  }

  // Never waits. Returns std::nullopt if the queue is empty.
  std::optional<T> try_pop()
  {
    // TODO: lock m_mutex, return take_front()
    return std::nullopt;
  }

  // No more pushes. Wakes every waiting consumer.
  void close()
  {
    // TODO 1: lock m_mutex, set m_closed to true
    // TODO 2: unlock (end the block), then wake ALL waiting consumers
  }

private:
  // Only call with m_mutex locked.
  std::optional<T> take_front()
  {
    if (m_items.empty()) {
      return std::nullopt;
    }
    std::optional<T> value{std::move(m_items.front())};
    m_items.pop();
    return value;
  }

  std::mutex              m_mutex{};
  std::condition_variable m_not_empty{};
  std::queue<T>           m_items{};
  bool                    m_closed{false};
};
