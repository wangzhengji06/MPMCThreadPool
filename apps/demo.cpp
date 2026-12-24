#include <chrono>
#include <format>
#include <future>
#include <iostream>
#include <thread>
#include <thread_pool.hpp>
// Stands for a long calculation: about 3 seconds.
int slow_answer() {
    for (int step{0}; step < 300; ++step) {
        std::this_thread::sleep_for(std::chrono::milliseconds{10});
    }
    return 42;
}
int main() {
    const std::chrono::steady_clock::time_point start{std::chrono::steady_clock::now()};
    {
        ThreadPool pool{2};
        std::future<int> answer{pool.submit(slow_answer)};
        if (answer.wait_for(std::chrono::milliseconds{100}) == std::future_status::timeout) {
            std::cout << "I give up.\n";
        }
    }
    const std::chrono::duration<double> elapsed{std::chrono::steady_clock::now() - start};
    std::cout << std::format("the program took {:.1f} s\n", elapsed.count());
}
