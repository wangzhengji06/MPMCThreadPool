cmake_minimum_required(VERSION 3.25)
project(mpmc_thread_pool LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)


option(ENABLE_TSAN "Build with ThreadSanitizer" OFF)
if(ENABLE_TSAN)
  add_compile_options(-fsanitize=thread -g)
  add_link_options(-fsanitize=thread)
endif()

find_package(Threads REQUIRED)

add_library(mpmc_thread_pool INTERFACE)
target_include_directories(mpmc_thread_pool INTERFACE include)
target_link_libraries(mpmc_thread_pool INTERFACE Threads::Threads)

add_library(project_warnings INTERFACE)
target_compile_options(project_warnings INTERFACE -Wall -Wextra -Wpedantic)

# Works once ThreadPool is finished (lesson, Section 7).
add_executable(speedup apps/speedup.cpp)
target_link_libraries(speedup PRIVATE mpmc_thread_pool project_warnings)
add_executable(demo apps/demo.cpp)
target_link_libraries(demo PRIVATE mpmc_thread_pool project_warnings)
add_executable(give_up apps/give_up.cpp)
target_link_libraries(give_up PRIVATE mpmc_thread_pool project_warnings)

include(CTest)
if(BUILD_TESTING)
  add_subdirectory(test)
endif()
