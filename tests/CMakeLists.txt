add_executable(turbotoot_tests
  test_main.cpp
  test_compose.cpp
  test_html.cpp
  test_text_layout.cpp
  test_time_format.cpp
  test_unicode.cpp)
target_link_libraries(turbotoot_tests PRIVATE
  turbotoot_core turbotoot_warnings doctest_header fmt::fmt)
target_compile_definitions(turbotoot_tests PRIVATE
  TURBOTOOT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")

add_test(NAME turbotoot_tests COMMAND turbotoot_tests)
