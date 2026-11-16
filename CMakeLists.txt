# Copyright (c) 2025 Environmental Systems Research Institute, Inc.
# SPDX-License-Identifier: Apache-2.0

cmake_minimum_required(VERSION 4.3.0)

project(
  lwyi
  DESCRIPTION "Link what you include"
  LANGUAGES CXX 
  )

################################################################################
## settings

include(CTest)
include(CMakeDependentOption)
include(GNUInstallDirs)

cmake_dependent_option(ENABLE_DOGFOODING "Enable support for running link-what-you-include on itself" ON BUILD_TESTING OFF)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
set(CMAKE_VERIFY_INTERFACE_HEADER_SETS ON)

if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
  add_compile_options(
    -Wall
    -Wextra
    -Wpedantic
    -Wimplicit-fallthrough
    )
endif()

option(ENABLE_CLANG_TIDY "Run clang-tidy while building" FALSE)
if(ENABLE_CLANG_TIDY)
  include(cmake/clang_tidy_support.cmake)
  clang_tidy_support()
endif()

################################################################################
## configure build tree to mirror install tree

if(IS_ABSOLUTE ${CMAKE_INSTALL_BINDIR})
  message(FATAL_ERROR "An absolute path for CMAKE_INSTALL_BINDIR is not supported")
endif()

get_property(is_multi_config GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
if(is_multi_config)
  set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/${CMAKE_INSTALL_BINDIR}_$<LOWER_CASE:$<CONFIG>>)
else()
  set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/${CMAKE_INSTALL_BINDIR})
endif()

################################################################################
## dependencies

enable_language(C) # needed for clang
find_package(Clang 18.1 REQUIRED)
target_include_directories(clangTooling SYSTEM INTERFACE ${CLANG_INCLUDE_DIRS})
if (MSVC)
  target_compile_options(clangTooling INTERFACE /GR-)
else()
  target_compile_options(clangTooling INTERFACE -fno-rtti)
endif()

# Find a compatible version of simdjson
set(lwyi_simdjson_version 5.4)      # what tools/build_simdjson.sh builds
set(lwyi_simdjson_min_version 4.2)  # oldest supported release
set(lwyi_simdjson_max_major 5)      # newest tested major version

find_package(simdjson ${lwyi_simdjson_version} QUIET CONFIG)
if(NOT simdjson_FOUND)
  set(lwyi_simdjson_unsupported "")
  foreach(config version IN ZIP_LISTS simdjson_CONSIDERED_CONFIGS simdjson_CONSIDERED_VERSIONS)
    if(version VERSION_GREATER_EQUAL lwyi_simdjson_min_version
       AND version MATCHES "^([0-9]+)\\.([0-9]+)"
       AND CMAKE_MATCH_1 LESS_EQUAL lwyi_simdjson_max_major)
      find_package(simdjson ${CMAKE_MATCH_1}.${CMAKE_MATCH_2} REQUIRED CONFIG)
      break()
    endif()
    string(APPEND lwyi_simdjson_unsupported "\n  ${version} (${config})")
  endforeach()
endif()

if(simdjson_FOUND)
  message(STATUS "Found simdjson: ${simdjson_VERSION}")
else()
  if(lwyi_simdjson_unsupported)
    string(PREPEND lwyi_simdjson_unsupported
      "The following versions were found but are not supported:")
  else()
    set(lwyi_simdjson_unsupported "No simdjson installation was found.")
  endif()
  message(FATAL_ERROR
    "Failed to find a supported simdjson. Versions from ${lwyi_simdjson_min_version} up to and "
    "including ${lwyi_simdjson_max_major}.x are supported.\n"
    "${lwyi_simdjson_unsupported}\n"
    "Set simdjson_ROOT to the prefix of a supported installation.")
endif()

find_package(xxHash 0.8 REQUIRED)

if(BUILD_TESTING)
  find_package(Catch2 3.7 REQUIRED)
  include(Catch)
endif()

if(ENABLE_DOGFOODING)
  set(link_what_you_include_DIR ${CMAKE_CURRENT_SOURCE_DIR}/cmake)
  find_package(link_what_you_include REQUIRED)

  # Teach CMake about headers for our imported targets
  # Note, this should ideally be done by the upstream package
  get_target_property(simdjson_include simdjson::simdjson INTERFACE_INCLUDE_DIRECTORIES)
  target_sources(simdjson::simdjson
    INTERFACE
    FILE_SET HEADERS
    BASE_DIRS ${simdjson_include}
    FILES ${simdjson_include}/simdjson.h
  )
  set_target_properties(simdjson::simdjson PROPERTIES SYSTEM TRUE)
  set_target_properties(clangTooling PROPERTIES SYSTEM TRUE)
  set_target_properties(Catch2::Catch2WithMain PROPERTIES SYSTEM TRUE)
endif()

################################################################################
## subdirectories

if(BUILD_TESTING)
  add_subdirectory(lib/test_helper)
endif()

add_subdirectory(lib/cli)
add_subdirectory(lib/json)
add_subdirectory(lib/message)
add_subdirectory(lib/lwyi)
add_subdirectory(lib/scanner)
add_subdirectory(lib/target_model)
add_subdirectory(lib/tidy)
add_subdirectory(lib/util)
add_subdirectory(app)

################################################################################
## install cmake support script

install(FILES cmake/link_what_you_include-config.cmake DESTINATION ${CMAKE_INSTALL_DATADIR}/lwyi)
