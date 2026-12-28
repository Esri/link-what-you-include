// Copyright (c) 2025 Environmental Systems Research Institute, Inc.
// SPDX-License-Identifier: Apache-2.0

#include <scanner/source_line.hpp>

#include <test_helper/test_helper.hpp>

#include <catch2/catch_test_macros.hpp>

#include <format>

TEST_CASE("scanner: Source_line formatting", "[scanner]")
{
  const auto path = "/some/path/to/a/file";
  const auto line = 42;
  scanner::Source_line sl{path, line};
  CHECK(std::format("{}", sl) == std::format("{}:{}", path, line));
}
