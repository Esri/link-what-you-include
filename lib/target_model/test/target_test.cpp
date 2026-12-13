// Copyright (c) 2025 Environmental Systems Research Institute, Inc.
// SPDX-License-Identifier: Apache-2.0

#include <target_model/target.hpp>

#include <test_helper/test_helper.hpp>

#include <catch2/catch_test_macros.hpp>

#include <format>

TEST_CASE("target_model: Target formatting", "[scanner]")
{
  const auto name = "sometarget";
  target_model::Target t{name};
  CHECK(std::format("{}", t) == name);
}
