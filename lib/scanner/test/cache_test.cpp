// Copyright (c) 2025 Environmental Systems Research Institute, Inc.
// SPDX-License-Identifier: Apache-2.0

#include <src/cache.hpp>

#include <src/compile_command.hpp>
#include <src/scan_impl.hpp>
#include <target_model/target_data.hpp>
#include <util/byte_hasher.hpp>
#include <util/file_hasher.hpp>
#include <util/hash.hpp>
#include <util/key_value_store.hpp>

#include <catch2/catch_test_macros.hpp>

#include <map>
#include <print>
#include <vector>

namespace
{
std::filesystem::path fake_cwd()
{
#ifdef _WIN32
  return "C:/test";
#else
  return "/test";
#endif
}

struct Fake_key_value_store : public util::Key_value_store
{
  [[nodiscard]] std::optional<std::vector<std::byte>> read(util::Hash_value key) const override
  {
    std::print("fake kvs read: {}\n", util::to_string(key));

    if (const auto it = map.find(key); it != map.end())
    {
      return it->second;
    }
    return std::nullopt;
  }

  std::expected<void, std::string> write(util::Hash_value key,
                                         std::span<const std::byte> value) override
  {
    std::print("fake kvs write: {}\n", util::to_string(key));
    map[key].assign_range(value);
    return {};
  }

  std::map<util::Hash_value, std::vector<std::byte>> map;
};

struct Fake_file_hasher : public util::File_hasher
{
  [[nodiscard]] std::optional<util::Hash_value> hash_of(const std::filesystem::path& file) const override
  {
    if (const auto it = map.find(file); it != map.end())
    {
      return it->second;
    }
    return std::nullopt;
  }

  std::map<std::filesystem::path, util::Hash_value> map;
};
} // namespace

TEST_CASE("scanner: Cache", "[scanner]")
{
  auto store = std::make_unique<Fake_key_value_store>();
  auto file_hasher = std::make_unique<Fake_file_hasher>();

  const auto cwd = fake_cwd();

  auto& file_hasher_map = file_hasher->map;

  file_hasher_map[cwd / "private.cpp"] = util::hash("fake hash of private.cpp");
  file_hasher_map[cwd / "interface.hpp"] = util::hash("fake hash of interface.hpp");
  file_hasher_map[cwd / "a.hpp"] = util::hash("fake hash of a.hpp");
  file_hasher_map[cwd / "b.hpp"] = util::hash("fake hash of b.hpp");


  util::Byte_hasher transitive_includes_hasher;
  transitive_includes_hasher(file_hasher_map[cwd / "interface.hpp"]);
  transitive_includes_hasher(file_hasher_map[cwd / "a.hpp"]);
  transitive_includes_hasher(file_hasher_map[cwd / "b.hpp"]);

  scanner::Compile_command compile_commands{cwd,
                                            cwd / "private.cpp",
                                            {"clang", (cwd / "private.cpp").string()}};

  target_model::Target_data target_data;
  target_data.interface_headers = {cwd / "interface.hpp"};
  target_data.sources = {cwd / "private.cpp"};

  scanner::Include_data include_data{
    .include_sets = {.interface_includes = {{cwd / "a.hpp", {{cwd / "interface.hpp", 2}}}},
                     .includes = {{cwd / "a.hpp",
                                   {{cwd / "private.cpp", 2}, {cwd / "interface.hpp", 2}}},
                                  {cwd / "b.hpp", {{cwd / "private.cpp", 3}}}}},
    .transitive_includes = {cwd / "interface.hpp", cwd / "a.hpp", cwd / "b.hpp"},
    .transitive_includes_hash = transitive_includes_hasher.digest()};

  scanner::Cache cache(std::move(store), std::move(file_hasher));

  cache.write(compile_commands, target_data, include_data);

  SECTION("read")
  {
    auto result = cache.read(compile_commands, target_data);
    REQUIRE(result);
    CHECK(*result == include_data.include_sets);
  }
  SECTION("read after compile command is modified")
  {
    compile_commands.command.emplace_back("-I/some/path");
    auto result = cache.read(compile_commands, target_data);
    REQUIRE(!result);
  }
  SECTION("read after target data is modified")
  {
    target_data.interface_headers.insert(cwd / "some_other_file.hpp");
    auto result = cache.read(compile_commands, target_data);
    REQUIRE(!result);
  }
  SECTION("read after transitive include is modified")
  {
    file_hasher_map[cwd / "a.hpp"] = util::hash("fake hash of a.hpp modified");
    auto result = cache.read(compile_commands, target_data);
    REQUIRE(!result);
  }
}
