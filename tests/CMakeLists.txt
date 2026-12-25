find_package(GTest REQUIRED) # tell CMAKE to find googleTest, add its include directories, link against it
find_package(Threads REQUIRED)

# Basic test
add_executable(test_database
    test_index_scan_executor.cpp
    test_b_plus_tree.cpp
    test_compound_predicate.cpp
    test_projection.cpp
    test_seq_scan_executor.cpp
    test_predicate.cpp
    test_schema.cpp
    test_tuple.cpp
    test_value.cpp
    test_buffer_pool.cpp
    test_disk_manager.cpp
    test_page.cpp
    test_lru_replacer.cpp
    test_table_page.cpp
    test_table_heap.cpp
    test_catalog.cpp
    test_command_processor.cpp
    test_tcp_server.cpp
)
target_link_libraries(test_database
    PRIVATE
    db_core
    GTest::gtest
    GTest::gtest_main
    Threads::Threads
)

include(GoogleTest)
gtest_discover_tests(test_database)
