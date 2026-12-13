#include <condition_variable>
#include <mutex>
#include <optional>
#include <print>
#include <string>
#include <thread>
#include <utility>

template <class T> class Mailbox {
  public:
    void put(T value); // waits while the box is full
    T take();          // waits while the box is empty
  private:
    std::mutex m_mutex{};
    std::condition_variable m_changed{};
    std::optional<T> m_value{}; // empty box: std::nullopt
};

template <class T> void Mailbox<T>::put(T value) {
    std::unique_lock lock{m_mutex};
    m_changed.wait(lock, [this] { return !m_value.has_value(); });
    m_value = std::move(value);
    lock.unlock();
    m_changed.notify_all();
}

template <class T> T Mailbox<T>::take() {
    std::unique_lock lock{m_mutex};
    m_changed.wait(lock, [this] { return m_value.has_value(); });
    T value = std::move(m_value.value());
    m_value.reset();
    lock.unlock();
    m_changed.notify_all();
    return value;
}

int main() {
    Mailbox<std::string> to_pong{};
    Mailbox<std::string> to_ping{};
    // This thread asks to_pong to take value, print pong get, the put value to to_ping
    std::jthread pong{[&to_pong, &to_ping] {
        for (int round{1}; round <= 3; ++round) {
            const std::string ball{to_pong.take()};
            std::println("pong got: {}", ball);
            to_ping.put("pong " + std::to_string(round));
        }
    }};
    // My thread should put value in to_pong, take value from to_ping, print ping got
    for (int round{1}; round <= 3; ++round) {
        to_pong.put("pong " + std::to_string(round));
        const std::string ball{to_ping.take()};
        std::println("ping got: {}", ball);
    }
}