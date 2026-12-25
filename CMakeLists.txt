cmake_minimum_required(VERSION 3.10)
project(cpp_database LANGUAGES CXX)

option(ENABLE_TSAN  "Enable ThreadSanitizer" OFF)
option(ENABLE_ASAN  "Enable AddressSanitizer" OFF)
option(ENABLE_UBSAN "Enable UndefinedBehaviorSanitizer" OFF)
option(ENABLE_BENCHMARKS "Build standalone performance benchmarks" OFF)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_library(db_core
    src/buffer_pool.cpp
    src/disk_manager.cpp
    src/catalog.cpp
    src/command_processor.cpp
    src/tcp_server.cpp
    src/page.cpp
    src/lru_replacer.cpp
    src/table_page.cpp
    src/table_heap.cpp
    src/tuple.cpp
    src/predicate.cpp
    src/execution/seq_scan_executor.cpp
    src/projection.cpp
    src/compound_predicate.cpp
    src/execution/projection_executor.cpp
    src/execution/index_scan_executor.cpp
)

add_executable(databasecpp
    src/main.cpp
)

add_executable(database_server
    src/server_main.cpp
)

set(SANITIZER_FLAGS)

if (ENABLE_TSAN)
    message(STATUS "ThreadSanitizer enabled")
    list(APPEND SANITIZER_FLAGS
        -fsanitize=thread
        -g
        -O1
    )
endif()

if (ENABLE_ASAN)
    message(STATUS "AddressSanitizer enabled")
    list(APPEND SANITIZER_FLAGS
        -fsanitize=address
        -g
        -O1
    )
endif()

if (ENABLE_UBSAN)
    message(STATUS "UndefinedBehaviorSanitizer enabled")
    list(APPEND SANITIZER_FLAGS
        -fsanitize=undefined
    )
endif()

target_link_libraries(databasecpp PRIVATE db_core)
target_link_libraries(database_server PRIVATE db_core)
target_include_directories(db_core
    PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/index
    ${CMAKE_CURRENT_SOURCE_DIR}/src/execution
)

if (SANITIZER_FLAGS)
    target_compile_options(databasecpp PUBLIC ${SANITIZER_FLAGS})
    target_link_options(databasecpp PUBLIC ${SANITIZER_FLAGS})
    target_compile_options(database_server PUBLIC ${SANITIZER_FLAGS})
    target_link_options(database_server PUBLIC ${SANITIZER_FLAGS})
endif()

enable_testing()
add_subdirectory(tests)

if (ENABLE_BENCHMARKS)
    add_executable(index_scan_benchmark
        benchmarks/index_scan_benchmark.cpp
    )
    target_link_libraries(index_scan_benchmark PRIVATE db_core)
endif()
