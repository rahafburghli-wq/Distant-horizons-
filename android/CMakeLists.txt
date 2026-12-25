cmake_minimum_required(VERSION 3.22)
project(DistantHorizonsAndroidCore LANGUAGES CXX)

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
