#include <cancellable.hpp>
#include <chrono>
#include <format>
#include <iostream>
#include <thread>
#include <thread_pool.hpp>

using namespace std::chrono_literals;

int slow_answer(std::stop_token token) {
    for (int step{0}; step < 300; ++step) {
        std::this_thread::sleep_for(std::chrono::milliseconds{10});
        if (token.stop_requested()) {
            return 0;
        }
    }
    return 42;
}
int main() {
    const std::chrono::steady_clock::time_point start{std::chrono::steady_clock::now()};
    {
        ThreadPool pool{2};
        auto answer{submit_cancellable(pool, slow_answer)};
        if (const auto result{get_or_cancel(answer, 100ms)}) {
            std::cout << *result << '\n';
        } else {
            std::cout << "I give up.\n";
        }
    }
    const std::chrono::duration<double> elapsed{std::chrono::steady_clock::now() - start};
    std::cout << std::format("the program took {:.1f} s\n", elapsed.count());
}
