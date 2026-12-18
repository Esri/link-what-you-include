# Copyright (c) 2025 Environmental Systems Research Institute, Inc.
# SPDX-License-Identifier: Apache-2.0

add_library(lib_test_helper INTERFACE)
target_sources(lib_test_helper
  INTERFACE FILE_SET HEADERS BASE_DIRS include FILES
    include/test_helper/test_helper.hpp
  )
target_link_libraries(lib_test_helper
  INTERFACE Catch2::Catch2
  )
