// Copyright (c) 2025 Environmental Systems Research Institute, Inc.
// SPDX-License-Identifier: Apache-2.0

#include <util/key_value_store.hpp>

#include <util/hash.hpp>
#include <util/scope.hpp>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <filesystem>
#include <source_location>

namespace
{
std::filesystem::path unique_tmp_dir(
  const std::source_location location = std::source_location::current())
{
  return std::filesystem::temp_directory_path() /
         std::format("key_value_store_test_{}", location.line());
}
} // namespace

TEST_CASE("util: key_value_store read/write test", "[util]")
{
  const auto cache_dir = unique_tmp_dir();
  const auto cache_max_size = 0.1;
  util::scope_exit on_exit(
    [&cache_dir]()
    {
      std::filesystem::remove_all(cache_dir);
    });

  auto store = util::single_layer_key_value_store(cache_dir, cache_max_size);

  // Can read and write key/value pairs
  const util::Hash_value key1 = util::hash("key1");
  auto content1 = std::as_bytes(std::span("This is some content."));
  auto write_result1 = store->write(key1, content1);
  REQUIRE(write_result1);
  const auto read_result1 = store->read(key1);
  REQUIRE(read_result1);
  CHECK(std::ranges::equal(*read_result1, content1));

  // Can read and write empty values
  const util::Hash_value key2 = util::hash("key2");
  auto content2 = std::vector<std::byte>{};
  auto write_result2 = store->write(key2, content2);
  REQUIRE(write_result2);
  const auto read_result2 = store->read(key2);
  REQUIRE(read_result2);
  CHECK(std::ranges::equal(*read_result2, content2));

  // Reading a non-existent key/value pair returns nullopt
  const util::Hash_value key3 = util::hash("key3");
  const auto read_result3 = store->read(key3);
  CHECK(!read_result3);
}
