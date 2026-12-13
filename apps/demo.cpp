#include <thread_pool.hpp>

#include <cstddef>
#include <future>
#include <mutex>
#include <print>
#include <thread>
#include <utility>
#include <vector>

// Several producer threads submit to one pool at the same time:
// multiple producers, multiple consumers (the workers).
int main()
{
  ThreadPool pool{4};
  std::println("pool with {} workers", pool.size());

  std::mutex                     results_mutex{};
  std::vector<std::future<long>> results{};
  {
    std::vector<std::jthread> producers{};
    for (int producer{0}; producer < 3; ++producer) {
      producers.emplace_back([&pool, &results_mutex, &results, producer] {
        for (long n{1}; n <= 4; ++n) {
          std::future<long> result{
            pool.submit([producer, n] { return (producer + 1) * 100 + n; })};
          std::scoped_lock<std::mutex> lock{results_mutex};
          results.push_back(std::move(result));
        }
      });
    }
  } // producers joined

  long total{0};
  for (std::future<long>& result : results) {
    total += result.get();
  }
  std::println("{} tasks from 3 producers, total {}", results.size(), total);
}
