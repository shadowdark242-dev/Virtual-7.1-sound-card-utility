add_executable(v71_core_tests test_version.cpp)
target_link_libraries(v71_core_tests PRIVATE v71_core)
add_test(NAME v71_core_tests COMMAND v71_core_tests)
