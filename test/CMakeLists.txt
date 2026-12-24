include(FetchContent)

# The newest commit of GoogleTest's main branch, downloaded when configuring.
FetchContent_Declare(
  googletest
  GIT_REPOSITORY https://github.com/google/googletest.git
  GIT_TAG main
  GIT_SHALLOW TRUE)
set(INSTALL_GTEST OFF)
set(BUILD_GMOCK OFF)
FetchContent_MakeAvailable(googletest)

# Add thread_pool_test.cpp here once ThreadPool is finished (Section 7).
add_executable(unit_tests blocking_queue_test.cpp thread_pool_test.cpp bounded_queue_test.cpp strand_test.cpp cancellable_test.cpp)
target_link_libraries(unit_tests PRIVATE mpmc_thread_pool project_warnings
                                         GTest::gtest_main)

include(GoogleTest)
# A test that waits forever fails after 10 seconds instead of hanging.
gtest_discover_tests(
  unit_tests
  PROPERTIES
  TIMEOUT 10)
