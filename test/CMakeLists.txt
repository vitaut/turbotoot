add_executable(turbotoot_tests
  test_main.cpp
  test_api_backend.cpp
  test_async_runner.cpp
  test_compose.cpp
  test_connector.cpp
  test_emoji_catalog.cpp
  test_html.cpp
  test_http.cpp
  test_image.cpp
  test_kitty.cpp
  test_logo.cpp
  test_mastodon_json.cpp
  test_mock_backend.cpp
  test_oauth.cpp
  test_session.cpp
  test_storage.cpp
  test_text_layout.cpp
  test_time_format.cpp
  test_unicode.cpp)
target_link_libraries(turbotoot_tests PRIVATE
  turbotoot_core turbotoot_mock turbotoot_warnings doctest_header fmt::fmt)
target_compile_definitions(turbotoot_tests PRIVATE
  TURBOTOOT_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data")

add_test(NAME turbotoot_tests COMMAND turbotoot_tests)
