cmake_minimum_required(VERSION 3.25)
project(mpmc_thread LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(ENABLE_TSAN "Build with ThreadSanitizer" ON)

find_package(Threads REQUIRED)

add_executable(mailbox src/mailbox.cpp)
target_link_libraries(mailbox PRIVATE Threads::Threads)
#target_include_directories(mailbox PRIVATE include/)
target_compile_options(mailbox PRIVATE -Wall -Wextra -Wpedantic)

if(ENABLE_TSAN)
  target_compile_options(mailbox PRIVATE -fsanitize=thread -g)
  target_link_options(mailbox PRIVATE -fsanitize=thread)
endif()


#add_executable(prices src/prices.cpp)
#target_compile_options(prices PRIVATE -Wall -Wextra -Wpedantic)