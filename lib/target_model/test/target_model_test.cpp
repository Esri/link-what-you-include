// Copyright (c) 2025 Environmental Systems Research Institute, Inc.
// SPDX-License-Identifier: Apache-2.0

#include <target_model/target_model.hpp>

#include <target_model/target.hpp>
#include <target_model/target_data.hpp>

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <filesystem>
#include <map>
#include <tuple>
#include <utility>
#include <vector>

namespace
{
std::filesystem::path root()
{
#ifdef _WIN32
  return "C:/test";
#else
  return "/test";
#endif
}
} // namespace

TEST_CASE("target_model: map_header_to_targets", "[target_model]")
{
  // Given various targets with the same interface include directory
  std::map<target_model::Target, target_model::Target_data> target_to_target_data;

  auto& liba_target_data = target_to_target_data[{"liba"}];
  liba_target_data.interface_headers = {root() / "some/include/liba/a.hpp",
                                        root() / "some/include/liba/b.hpp"};
  liba_target_data.interface_include_directories = {root() / "some/include"};

  auto& libb_target_data = target_to_target_data[{"libb"}];
  libb_target_data.interface_headers = {};
  libb_target_data.interface_include_directories = {root() / "some/include"};
  libb_target_data.interface_include_prefixes = {"libb"};

  auto& libc_target_data = target_to_target_data[{"libc"}];
  libc_target_data.interface_headers = {};
  libc_target_data.interface_include_directories = {root() / "some/include"};
  libc_target_data.interface_include_prefixes = {};

  auto& libd_target_data = target_to_target_data[{"libd"}];
  libd_target_data.interface_headers = {};
  libd_target_data.interface_include_directories = {root() / "some/include"};
  libd_target_data.interface_include_prefixes = {};

  target_model::Target_model model(std::move(target_to_target_data));

  // Call map_header_to_targets in various ways
  const auto test_data = std::to_array<
    std::tuple<std::filesystem::path, std::filesystem::path, std::vector<target_model::Target>>>({

    // Can find a liba interface_header
    {root() / "some/include", "liba/a.hpp", {{"liba"}}},

    // Can find a liba interface_header when included with an absolute path
    {"", root() / "some/include/liba/a.hpp", {{"liba"}}},

    // Can find a header in libb's prefixed include_directory
    {root() / "some/include", "libb/b.hpp", {{"libb"}}},

    // Can find a header in libb's prefixed include_directory when included with an absolute path
    {"", root() / "some/include/libb/b.hpp", {{"libb"}}},

    // A header found in a subdirectory of /some/include does not map to any of the targets
    {root() / "some/include/subdirectory", "thing.hpp", {}},

    // Except when included via a full path
    {"", root() / "some/include/subdirectory/thing.hpp", {{"libc"}, {"libd"}}},

    // All other headers in /some/include will be mapped to libc and libd
    {root() / "some/include", "c.hpp", {{"libc"}, {"libd"}}},
    {"", root() / "some/include/c.hpp", {{"libc"}, {"libd"}}},
    {root() / "some/include", "some/deep/subdirectory/c.hpp", {{"libc"}, {"libd"}}},
    {"", root() / "some/include/some/deep/subdirectory/c.hpp", {{"libc"}, {"libd"}}},
    {root() / "some/include", "liba/not_a_liba_interface_header.hpp", {{"libc"}, {"libd"}}},
    {"", root() / "some/include/liba/not_a_liba_interface_header.hpp", {{"libc"}, {"libd"}}},
  });
  for (const auto& [dir, path, expected] : test_data)
  {
    CHECK(model.map_header_to_targets(dir, path) == expected);
  }
}
