# Mastodon client logic, text processing and image handling. Deliberately free
# of any UI dependency so it can be unit tested and reused.
add_library(turbotoot_core STATIC
  core/compose.cpp
  core/html.cpp
  core/text_layout.cpp
  core/time_format.cpp
  core/unicode.cpp)
target_include_directories(turbotoot_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(turbotoot_core
  PUBLIC Threads::Threads
  PRIVATE turbotoot_warnings fmt::fmt nlohmann_json::nlohmann_json stb_image)
