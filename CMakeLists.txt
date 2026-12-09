cmake_minimum_required(VERSION 3.25)

project(turbotoot
  VERSION 0.1.0
  DESCRIPTION "The fediverse in glorious 16 colors"
  LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

if (NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE RelWithDebInfo CACHE STRING "Build type" FORCE)
endif ()

option(TURBOTOOT_BUILD_TESTS "Build the unit tests" ${PROJECT_IS_TOP_LEVEL})

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(Dependencies)
include(EmbedResources)

add_library(turbotoot_warnings INTERFACE)
if (MSVC)
  target_compile_options(turbotoot_warnings INTERFACE /W4 /permissive- /utf-8)
else ()
  target_compile_options(turbotoot_warnings INTERFACE
    -Wall -Wextra -Wpedantic -Wshadow -Wnon-virtual-dtor)
endif ()
if (APPLE)
  # Static libraries repeated for link order make Apple's linker complain.
  include(CheckLinkerFlag)
  check_linker_flag(CXX "LINKER:-no_warn_duplicate_libraries" TURBOTOOT_HAVE_NO_WARN_DUPLICATES)
  if (TURBOTOOT_HAVE_NO_WARN_DUPLICATES)
    target_link_options(turbotoot_warnings INTERFACE "LINKER:-no_warn_duplicate_libraries")
  endif ()
endif ()

add_subdirectory(src)

if (TURBOTOOT_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif ()
