cmake_minimum_required(VERSION 3.22)
project(DistantHorizonsAndroid LANGUAGES CXX)

if(NOT ANDROID)
  message(FATAL_ERROR "Configure this target with the Android NDK toolchain.")
endif()
if(NOT ANDROID_ABI STREQUAL "arm64-v8a")
  message(FATAL_ERROR "Only arm64-v8a is supported by this port.")
endif()
if(NOT EXISTS "${CMAKE_CURRENT_LIST_DIR}/../upstream/src/core/xmake.lua")
  message(FATAL_ERROR "Initialize the upstream submodule first: git submodule update --init --recursive")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# The engine-independent Distant Horizons LOD core.
file(GLOB_RECURSE DH_CORE_SOURCES CONFIGURE_DEPENDS
  "${CMAKE_CURRENT_LIST_DIR}/../upstream/src/core/dh/*.cpp")

add_library(dh_core STATIC ${DH_CORE_SOURCES})
target_include_directories(dh_core PUBLIC
  "${CMAKE_CURRENT_LIST_DIR}/../upstream/src/core"
  "${CMAKE_CURRENT_LIST_DIR}/../upstream/src/core/third_party")
target_compile_definitions(dh_core PUBLIC JSON_NOEXCEPTION)
target_compile_options(dh_core PRIVATE
  -ffp-contract=off
  -fvisibility=hidden
  -Wall
  -Wextra)

# LeviLauncher Android Preloader is the native .levipack runtime. Its API is
# used directly; this is not the incomplete LeviLamina compatibility adapter.
set(PRELOADER_ANDROID_ROOT
  "${CMAKE_CURRENT_LIST_DIR}/../third_party/preloader-android"
  CACHE PATH "Pinned LeviLauncher Android Preloader source")
if(NOT EXISTS "${PRELOADER_ANDROID_ROOT}/include/pl/Mod.hpp")
  message(FATAL_ERROR "Pinned third_party/preloader-android submodule is missing.")
endif()
if(NOT TARGET preloader)
  add_subdirectory("${PRELOADER_ANDROID_ROOT}" "${CMAKE_BINARY_DIR}/_preloader_android")
endif()

find_library(DH_LOG_LIB log REQUIRED)
find_library(DH_EGL_LIB EGL REQUIRED)
find_library(DH_GLES_LIB GLESv3 REQUIRED)
find_library(DH_ANDROID_LIB android REQUIRED)
find_library(DH_DL_LIB dl REQUIRED)

set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/out/${ANDROID_ABI}")
add_library(distant_horizons_android SHARED
  src/DistantHorizonsMod.cpp
  src/platform/EglSwapHook.cpp
  src/platform/GlCameraProbe.cpp
  src/platform/GlesVertexSink.cpp)
target_include_directories(distant_horizons_android PRIVATE
  "${CMAKE_CURRENT_LIST_DIR}/src"
  "${PRELOADER_ANDROID_ROOT}/include")
target_compile_options(distant_horizons_android PRIVATE
  -fvisibility=hidden
  -fvisibility-inlines-hidden
  -Wall
  -Wextra
  -Wpedantic)
target_link_libraries(distant_horizons_android PRIVATE
  dh_core
  preloader
  ${DH_LOG_LIB}
  ${DH_EGL_LIB}
  ${DH_GLES_LIB}
  ${DH_ANDROID_LIB}
  ${DH_DL_LIB})
set_target_properties(distant_horizons_android PROPERTIES
  OUTPUT_NAME "distant_horizons_android"
  CXX_VISIBILITY_PRESET hidden
  VISIBILITY_INLINES_HIDDEN YES)
