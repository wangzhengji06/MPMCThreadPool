#include <thread_pool.hpp>

#include <chrono>
#include <cmath>
#include <cstddef>
#include <future>
#include <print>
#include <vector>

// Busy work that takes about the same time on every call.
double work(int seed) {
    double sum{0.0};
    for (int i{0}; i < 200'000'000; ++i) {
        sum += std::sqrt(static_cast<double>(i + seed));
    }
    return sum;
}

// Runs 8 tasks on a pool with the given number of threads.
void measure(std::size_t thread_count) {
    const std::chrono::steady_clock::time_point start{std::chrono::steady_clock::now()};

    ThreadPool pool{thread_count};
    std::vector<std::future<double>> results{};
    for (int task{0}; task < 8; ++task) {
        results.push_back(pool.submit(work, task));
    }
    double total{0.0};
    for (std::future<double> &result : results) {
        total += result.get();
    }

    const std::chrono::duration<double> elapsed{std::chrono::steady_clock::now() - start};
    // Printing total keeps the compiler from skipping the work.
    std::println("{} threads: {:.2f} s  (total {:.3e})", thread_count, elapsed.count(), total);
}

int main() {
    for (const std::size_t threads : {1, 2, 4, 8}) {
        measure(threads);
    }
}