# Third-party dependencies, each pinned to an exact release or commit and
# verified by SHA-256. To build offline, point FETCHCONTENT_SOURCE_DIR_<NAME>
# (e.g. FETCHCONTENT_SOURCE_DIR_TVISION) at a local copy of the same version.

include(FetchContent)

# Turbo Vision has no tagged releases; this is the 2026-11-14 master commit.
FetchContent_Declare(tvision
  URL https://github.com/magiblot/tvision/archive/af3a4295a88502aef39fc7e2b238c7d078d34688.tar.gz
  URL_HASH SHA256=68dba053c56d9269456a3b8c7f625d27083f7d313aa402040ac374508a7a304e
  SYSTEM)

FetchContent_Declare(nlohmann_json
  URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz
  URL_HASH SHA256=42f6e95cad6ec532fd372391373363b62a14af6d771056dbfc86160e6dfff7aa
  SYSTEM)

FetchContent_Declare(fmt
  URL https://github.com/fmtlib/fmt/releases/download/12.2.1/fmt-12.2.1.zip
  URL_HASH SHA256=870a49acec5bcdab236aeea834ebd7f0b8548a7d8cea33c996b6873a37f2d50c
  SYSTEM)

# stb_image v2.34 and stb_image_write v1.19, from the same commit.
FetchContent_Declare(stb
  URL https://raw.githubusercontent.com/nothings/stb/6b5799bae8a1fe3792691ef4b72ae26434c3e799/stb_image.h
  URL_HASH SHA256=dfc2aadda6295f67f677587773f25e5bf8c8ad427ed0db7c518525c91e72e020
  DOWNLOAD_NO_EXTRACT TRUE)
FetchContent_Declare(stb_write
  URL https://raw.githubusercontent.com/nothings/stb/6b5799bae8a1fe3792691ef4b72ae26434c3e799/stb_image_write.h
  URL_HASH SHA256=5d89edc8bffd848f3e138b2a1dbec67aadbed591894bde16ade7c83dc233af9b
  DOWNLOAD_NO_EXTRACT TRUE)

FetchContent_MakeAvailable(tvision nlohmann_json fmt stb stb_write)

add_library(stb_image INTERFACE)
target_include_directories(stb_image SYSTEM INTERFACE "${stb_SOURCE_DIR}" "${stb_write_SOURCE_DIR}")

if (TURBOTOOT_BUILD_TESTS)
  FetchContent_Declare(doctest
    URL https://raw.githubusercontent.com/doctest/doctest/v2.5.3/doctest/doctest.h
    URL_HASH SHA256=cfd518a3ef90f67e1f3ba514df23fb3627437de1a2feeba78cf5062a40021421
    DOWNLOAD_NO_EXTRACT TRUE)
  FetchContent_MakeAvailable(doctest)

  add_library(doctest_header INTERFACE)
  target_include_directories(doctest_header SYSTEM INTERFACE "${doctest_SOURCE_DIR}")
endif ()

find_package(Threads REQUIRED)

# libcurl comes from the system, which also provides the TLS library and its
# certificate store and keeps both updated.
find_package(CURL 7.68 REQUIRED)

# On Linux and the BSDs, access tokens go to the Secret Service (GNOME Keyring,
# KWallet) through libsecret if it is installed, and to a private file if not.
set(TURBOTOOT_LIBSECRET_FOUND OFF)
if (UNIX AND NOT APPLE)
  option(TURBOTOOT_USE_LIBSECRET "Keep access tokens in the Secret Service" ON)
  if (TURBOTOOT_USE_LIBSECRET)
    find_package(PkgConfig QUIET)
    if (PkgConfig_FOUND)
      pkg_check_modules(LIBSECRET QUIET IMPORTED_TARGET libsecret-1)
      set(TURBOTOOT_LIBSECRET_FOUND ${LIBSECRET_FOUND})
    endif ()
    if (NOT TURBOTOOT_LIBSECRET_FOUND)
      message(STATUS "libsecret not found: access tokens will be kept in a private file")
    endif ()
  endif ()
endif ()
