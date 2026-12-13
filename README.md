# MPMC Thread Pool -- Starting Point for Lesson 8

Copy these files into your `mpmc_thread_pool` repository from homework 8.

```text
CMakeLists.txt               The project; GoogleTest is downloaded in test/CMakeLists.txt
include/blocking_queue.hpp   BlockingQueue<T> with TODOs: we fill them in during the lesson
include/thread_pool.hpp      ThreadPool on top of the queue, with two TODOs
test/blocking_queue_test.cpp Tests for BlockingQueue<T>
test/thread_pool_test.cpp    Tests for ThreadPool (enabled later, see test/CMakeLists.txt)
apps/demo.cpp                Three threads submit to one pool (works once ThreadPool is done)
```

Build and test:

```bash
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

The first configure downloads GoogleTest, so you need internet access. At the start, some
`BlockingQueue` tests fail: that is expected. They turn green while we fill in the TODOs.
