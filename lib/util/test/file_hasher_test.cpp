// Copyright (c) 2025 Environmental Systems Research Institute, Inc.
// SPDX-License-Identifier: Apache-2.0

#include <util/file_hasher.hpp>

#include <util/hash.hpp>
#include <util/scope.hpp>

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <source_location>
#include <string_view>
#include <system_error>

namespace
{
std::filesystem::path unique_tmp_dir(
  const std::source_location location = std::source_location::current())
{
  return std::filesystem::temp_directory_path() /
         std::format("file_hasher_test_{}", location.line());
}

bool create_file(const std::filesystem::path& file, std::string_view content)
{
  std::ofstream output(file, std::ios::binary);
  output.write(content.data(), static_cast<std::streamsize>(content.size()));
  output.close();
  return !output.fail();
}
} // namespace

TEST_CASE("util: File_hasher", "[util]")
{
  const auto tmp_dir = unique_tmp_dir();
  util::scope_exit on_exit(
    [&tmp_dir]()
    {
      std::error_code ec;
      std::filesystem::remove_all(tmp_dir, ec);
    });
  std::error_code ec;
  std::filesystem::create_directories(tmp_dir, ec);
  REQUIRE(!ec);

  constexpr std::string_view content1 = "This is some file content\n";
  constexpr std::string_view content2 = "This is some other file content\n";

  const auto expected_hash1 = util::hash(content1);
  const auto expected_hash2 = util::hash(content2);

  const auto file1 = tmp_dir / "file1";
  const auto file2 = tmp_dir / "file2";
  const auto file3 = tmp_dir / "file3";

  REQUIRE(create_file(file1, content1));
  REQUIRE(create_file(file2, content2));

  auto hasher = util::default_file_hasher();
  auto ohash1 = hasher->hash_of(file1);
  REQUIRE(ohash1.has_value());
  CHECK(expected_hash1 == ohash1.value_or(util::Hash_value{}));

  auto ohash2 = hasher->hash_of(file2);
  REQUIRE(ohash2.has_value());
  CHECK(expected_hash2 == ohash2.value_or(util::Hash_value{}));

  auto ohash3 = hasher->hash_of(file3);
  CHECK(!ohash3.has_value());

  REQUIRE(create_file(file1, content2));
  ohash1 = hasher->hash_of(file1);
  REQUIRE(ohash1.has_value());
  CHECK(expected_hash2 == ohash1.value_or(util::Hash_value{}));
}
