# Mastodon client logic, text processing and image handling. Deliberately free
# of any UI dependency so it can be unit tested and reused.
add_library(turbotoot_core STATIC
  core/api_backend.cpp
  core/async_runner.cpp
  core/compose.cpp
  core/emoji_catalog.cpp
  core/error.cpp
  core/html.cpp
  core/http.cpp
  core/image.cpp
  core/mastodon_json.cpp
  core/model.cpp
  core/session.cpp
  core/text_layout.cpp
  core/time_format.cpp
  core/unicode.cpp
  core/vga.cpp)
target_include_directories(turbotoot_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(turbotoot_core
  PUBLIC Threads::Threads
  PRIVATE turbotoot_warnings fmt::fmt nlohmann_json::nlohmann_json stb_image)

# HTTP over libcurl, kept apart so that the core and the tests do not need it.
add_library(turbotoot_net STATIC
  net/curl_client.cpp)
target_link_libraries(turbotoot_net
  PUBLIC turbotoot_core
  PRIVATE turbotoot_warnings CURL::libcurl fmt::fmt)

# An offline Mastodon server built from the sample data, used by the demo and
# by the tests.
add_library(turbotoot_mock STATIC
  mock/mock_backend.cpp
  mock/resources.cpp)
target_link_libraries(turbotoot_mock
  PUBLIC turbotoot_core
  PRIVATE turbotoot_warnings fmt::fmt)
file(GLOB sample_data RELATIVE "${PROJECT_SOURCE_DIR}" CONFIGURE_DEPENDS
  "${PROJECT_SOURCE_DIR}/data/mock/*.json"
  "${PROJECT_SOURCE_DIR}/assets/avatars/*.png"
  "${PROJECT_SOURCE_DIR}/assets/emoji/*.png")
turbotoot_embed_resources(turbotoot_mock BASE_DIR "${PROJECT_SOURCE_DIR}" FILES ${sample_data})

# The Turbo Vision user interface.
add_executable(turbotoot
  main.cpp
  ui/app.cpp
  ui/art.cpp
  ui/composer.cpp
  ui/desktop.cpp
  ui/dialogs.cpp
  ui/emoji_dialog.cpp
  ui/navigator.cpp
  ui/source.cpp
  ui/theme.cpp
  ui/timeline_view.cpp)
target_compile_definitions(turbotoot PRIVATE TURBOTOOT_VERSION="${PROJECT_VERSION}")
target_link_libraries(turbotoot PRIVATE
  turbotoot_core turbotoot_mock turbotoot_net turbotoot_warnings tvision::tvision fmt::fmt)
install(TARGETS turbotoot)
