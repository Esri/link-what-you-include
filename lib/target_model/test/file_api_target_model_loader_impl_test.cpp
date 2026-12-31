// Copyright (c) 2025 Environmental Systems Research Institute, Inc.
// SPDX-License-Identifier: Apache-2.0

#include <target_model/target.hpp>
#include <target_model/target_data.hpp>
#include <target_model/target_model.hpp>
#include <target_model/target_model_loader.hpp>
#include <test_helper/test_helper.hpp>

#include <catch2/catch_test_macros.hpp>

#include <expected>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_set>

namespace
{
class Temp_directory
{
public:
  explicit Temp_directory(std::string_view name)
  : path_(std::filesystem::temp_directory_path() / std::filesystem::path{name})
  {
    std::error_code error;
    std::filesystem::remove_all(path_, error);
    std::filesystem::create_directories(path_ / ".cmake" / "api" / "v1" / "reply");
  }

  Temp_directory(const Temp_directory&) = delete;
  Temp_directory& operator=(const Temp_directory&) = delete;
  Temp_directory(Temp_directory&&) = delete;
  Temp_directory& operator=(Temp_directory&&) = delete;

  ~Temp_directory()
  {
    std::error_code error;
    std::filesystem::remove_all(path_, error);
  }

  [[nodiscard]] const std::filesystem::path& path() const
  {
    return path_;
  }

  // NOLINTBEGIN(bugprone-easily-swappable-parameters)
  void write(std::string_view path_suffix, std::string_view file_content) const
  {
    const auto path = path_ / std::filesystem::path(path_suffix);
    std::filesystem::create_directories(path.parent_path());
    std::ofstream output(path);
    output << file_content;
  }
  // NOLINTEND(bugprone-easily-swappable-parameters)

private:
  std::filesystem::path path_;
};
} // namespace

TEST_CASE("target_model: file_api_target_model_loader_impl can load a valid codemodel reply",
          "[target_model]")
{
  Temp_directory temp_directory{"lwyi-file-api-test-valid"};
  const auto& build_dir = temp_directory.path();

  temp_directory.write(".cmake/api/v1/reply/codemodel-v2-123.json",
                       R"===({
  "version": { "major": 2, "minor": 12 },
  "paths": { "source": "/some/source" },
  "configurations": [
    {
      "targets": [
        { "id": "liba::@1", "name": "liba", "jsonFile": "target-liba.json" },
        { "id": "liba_verify_interface_header_sets::@1", "name": "liba_verify_interface_header_sets", "jsonFile": "target-liba-verify.json" },
        { "id": "liba_test::@1", "name": "liba_test", "jsonFile": "target-liba_test.json" },
        { "id": "libb::@1", "name": "libb", "jsonFile": "target-libb.json" },
        { "id": "libinterface::@1", "name": "libinterface", "jsonFile": "target-libinterface.json" },
        { "id": "libimported::@1", "name": "libimported", "jsonFile": "target-libimported.json" }
      ]
    }
  ]
})===");
  temp_directory.write(".cmake/api/v1/reply/target-liba.json",
                       R"===({
  "id": "liba::@1",
  "name": "liba",
  "type": "STATIC_LIBRARY",
  "fileSets": [
    { "type": "HEADERS", "visibility": "PUBLIC" }
  ],
  "interfaceIncludes": [
    { "path": "/some/source/liba/include", "backtrace": 1 }
  ],
  "backtraceGraph": { "commands": [], "files": [], "nodes": [] },
  "sources": [
    { "path": "/some/source/liba/src/liba.cpp" },
    { "path": "/some/source/liba/include/liba.h", "fileSetIndexes": [0] }
  ],
  "compileDependencies": []
})===");
  temp_directory.write(".cmake/api/v1/reply/target-liba-verify.json",
                       R"===({
  "id": "liba_verify_interface_header_sets::@1",
  "name": "liba_verify_interface_header_sets",
  "type": "OBJECT_LIBRARY",
  "sources": [
    { "path": "/some/build/liba_verify_interface_header_sets/liba/include/liba.h.cxx" }
  ],
  "compileDependencies": []
})===");
  temp_directory.write(".cmake/api/v1/reply/target-liba_test.json",
                       R"===({
  "id": "liba_test::@1",
  "name": "liba_test",
  "type": "EXECUTABLE",
  "sources": [
    { "path": "/some/source/liba_test/src/liba_test.cpp" }
  ],
  "compileDependencies": []
})===");
  temp_directory.write(".cmake/api/v1/reply/target-libb.json",
                       R"===({
  "id": "libb::@1",
  "name": "libb",
  "type": "STATIC_LIBRARY",
  "fileSets": [],
  "interfaceIncludes": [
    { "path": "libb/include", "isSystem": true }
  ],
  "backtraceGraph": { "commands": [], "files": [], "nodes": [] },
  "sources": [
    { "path": "/some/source/libb/src/libb.cpp" }
  ],
  "interfaceCompileDependencies": [
    { "id": "liba::@1" },
    { "id": "libinterface::@1" }
  ],
  "compileDependencies": [
    { "id": "liba::@1" }
  ]
})===");
  temp_directory.write(".cmake/api/v1/reply/target-libinterface.json",
                       R"===({
  "id": "libinterface::@1",
  "name": "libinterface",
  "type": "INTERFACE_LIBRARY",
  "fileSets": [],
  "interfaceIncludes": [
    { "path": "/some/source/libinterface/include", "isSystem": true }
  ],
  "backtraceGraph": { "commands": [], "files": [], "nodes": [] },
  "sources": [],
  "compileDependencies": []
})===");
  temp_directory.write(".cmake/api/v1/reply/target-libimported.json",
                       R"===({
  "id": "libimported::@1",
  "name": "libimported",
  "type": "STATIC_LIBRARY",
  "imported": true,
  "fileSets": [],
  "interfaceIncludes": [
    { "path": "/third-party/include" }
  ],
  "backtraceGraph": { "commands": [], "files": [], "nodes": [] },
  "sources": [],
  "compileDependencies": []
})===");
  auto loader = target_model::Target_model_loader::create();
  auto result = loader->load_directory(build_dir);
  if (!result.has_value())
  {
    FAIL(result.error());
  }

  auto target_model = loader->make_target_model({});

  auto data = target_model.get_target_data(target_model::Target{"liba"});
  if (!data)
  {
    FAIL("Target data not found for liba");
  }
  const auto& liba = data->get(); // NOLINT(bugprone-unchecked-optional-access)
  CHECK(!liba.imported);
  CHECK(liba.interface_headers == std::unordered_set<std::filesystem::path>{"/some/source/liba/include/liba.h"});
  CHECK(liba.interface_include_directories == std::unordered_set<std::filesystem::path>{"/some/source/liba/include"});
  CHECK(liba.interface_dependencies.empty());
  CHECK(liba.dependencies.empty());
  CHECK(liba.sources == std::unordered_set<std::filesystem::path>{"/some/source/liba/src/liba.cpp", "/some/source/liba/include/liba.h"});
  CHECK(liba.headers.empty());
  CHECK(liba.verify_interface_header_sets_sources == std::unordered_set<std::filesystem::path>{ "/some/build/liba_verify_interface_header_sets/liba/include/liba.h.cxx"});
  CHECK(liba.dependencies.empty());
  CHECK(liba.interface_dependencies.empty());

  data = target_model.get_target_data(target_model::Target{"liba_test"});
  if (!data)
  {
    FAIL("Target data not found for liba_test");
  }
  const auto& liba_test = data->get(); // NOLINT(bugprone-unchecked-optional-access)
  CHECK(!liba_test.imported);
  CHECK(liba_test.interface_headers.empty());
  CHECK(liba_test.interface_include_directories.empty());
  CHECK(liba_test.interface_dependencies.empty());
  CHECK(liba_test.dependencies.empty());
  CHECK(liba_test.sources == std::unordered_set<std::filesystem::path>{"/some/source/liba_test/src/liba_test.cpp"});
  CHECK(liba_test.headers.empty());

  data = target_model.get_target_data(target_model::Target{"libb"});
  if (!data)
  {
    FAIL("Target data not found for libb");
  }
  const auto& libb = data->get(); // NOLINT(bugprone-unchecked-optional-access)
  CHECK(!libb.imported);
  CHECK(libb.interface_headers.empty());
  CHECK(libb.interface_include_directories == std::unordered_set<std::filesystem::path>{"/some/source/libb/include"});
  CHECK(libb.interface_dependencies == std::unordered_set<target_model::Target>{{"liba"}, {"libinterface"}});
  CHECK(libb.dependencies == std::unordered_set<target_model::Target>{{"liba"}});
  CHECK(libb.sources == std::unordered_set<std::filesystem::path>{"/some/source/libb/src/libb.cpp"});
  CHECK(libb.headers.empty());

  data = target_model.get_target_data(target_model::Target{"libinterface"});
  if (!data)
  {
    FAIL("Target data not found for libinterface");
  }
  const auto& libinterface = data->get(); // NOLINT(bugprone-unchecked-optional-access)
  CHECK(!libinterface.imported);
  CHECK(libinterface.interface_headers.empty());
  CHECK(libinterface.interface_include_directories == std::unordered_set<std::filesystem::path>{"/some/source/libinterface/include"});
  CHECK(libinterface.interface_dependencies.empty());
  CHECK(libinterface.dependencies.empty());
  CHECK(libinterface.sources.empty());
  CHECK(libinterface.headers.empty());

  data = target_model.get_target_data(target_model::Target{"libimported"});
  if (!data)
  {
    FAIL("Target data not found for libimported");
  }
  const auto& libimported = data->get(); // NOLINT(bugprone-unchecked-optional-access)
  CHECK(libimported.imported);
  CHECK(libimported.interface_headers.empty());
  CHECK(libimported.interface_include_directories == std::unordered_set<std::filesystem::path>{"/third-party/include"});
  CHECK(libimported.interface_dependencies.empty());
  CHECK(libimported.dependencies.empty());
  CHECK(libimported.sources.empty());
  CHECK(libimported.headers.empty());
}

TEST_CASE("target_model: file_api_target_model_loader_impl supports codemodel 2.10",
          "[target_model]")
{
  Temp_directory temp_directory{"lwyi-file-api-test-codemodel-2-10"};
  temp_directory.write(".cmake/api/v1/reply/codemodel-v2-123.json",
                       R"===({
  "version": { "major": 2, "minor": 10 },
  "paths": { "source": "/some/source" },
  "configurations": [{
    "targets": [{ "id": "liba::@1", "name": "liba", "jsonFile": "target-liba.json" }]
  }]
})===");
  temp_directory.write(".cmake/api/v1/reply/target-liba.json",
                       R"===({
  "id": "liba::@1",
  "name": "liba",
  "type": "STATIC_LIBRARY",
  "fileSets": [{
    "type": "HEADERS",
    "visibility": "PUBLIC",
    "baseDirectories": ["include"]
  }],
  "sources": [
    { "path": "liba.cpp" },
    { "path": "include/liba.hpp", "fileSetIndex": 0 }
  ]
})===");

  auto loader = target_model::Target_model_loader::create();
  auto result = loader->load_directory(temp_directory.path());
  if (!result.has_value())
  {
    FAIL(result.error());
  }
  auto model = loader->make_target_model({});
  auto data = model.get_target_data(target_model::Target{"liba"});
  REQUIRE(data.has_value());
  const auto& liba = data->get(); // NOLINT(bugprone-unchecked-optional-access)
  CHECK(liba.interface_headers ==
        std::unordered_set<std::filesystem::path>{"/some/source/include/liba.hpp"});
  CHECK(liba.interface_include_directories.empty());
}

TEST_CASE("target_model: file_api_target_model_loader_impl supports codemodel 2.11",
          "[target_model]")
{
  Temp_directory temp_directory{"lwyi-file-api-test-codemodel-2-11"};
  temp_directory.write(".cmake/api/v1/reply/codemodel-v2-123.json",
                       R"===({
  "version": { "major": 2, "minor": 11 },
  "paths": { "source": "/some/source" },
  "configurations": [{
    "targets": [{ "id": "liba::@1", "name": "liba", "jsonFile": "target-liba.json" }]
  }]
})===");
  temp_directory.write(".cmake/api/v1/reply/target-liba.json",
                       R"===({
  "id": "liba::@1",
  "name": "liba",
  "type": "STATIC_LIBRARY",
  "fileSets": [{ "type": "HEADERS", "visibility": "PUBLIC" }],
  "sources": [
    { "path": "liba.cpp" },
    { "path": "include/liba.hpp", "fileSetIndexes": [0] }
  ]
})===");

  auto loader = target_model::Target_model_loader::create();
  auto result = loader->load_directory(temp_directory.path());
  if (!result.has_value())
  {
    FAIL(result.error());
  }
  auto model = loader->make_target_model({});
  auto data = model.get_target_data(target_model::Target{"liba"});
  REQUIRE(data.has_value());
  const auto& liba = data->get(); // NOLINT(bugprone-unchecked-optional-access)
  CHECK(liba.interface_headers ==
        std::unordered_set<std::filesystem::path>{"/some/source/include/liba.hpp"});
  CHECK(liba.interface_include_directories.empty());
}

TEST_CASE("target_model: file_api_target_model_loader_impl get dependency backtrace",
          "[target_model]")
{
  Temp_directory temp_directory{"lwyi-file-api-test-dependency-backtrace"};
  const auto& build_dir = temp_directory.path();

  temp_directory.write(".cmake/api/v1/reply/codemodel-v2-123.json",
                       R"===({
  "version": { "major": 2, "minor": 10 },
  "paths": { "source": "/some/source" },
  "configurations": [
    {
      "targets": [
        { "id": "liba::@1", "name": "liba", "jsonFile": "target-liba.json" },
        { "id": "libb::@1", "name": "libb", "jsonFile": "target-libb.json" }
      ]
    }
  ]
})===");
  temp_directory.write(".cmake/api/v1/reply/target-liba.json",
                       R"===({
  "id": "liba::@1",
  "name": "liba",
  "type": "STATIC_LIBRARY",
  "fileSets": [],
  "backtraceGraph": { "commands": [], "files": [], "nodes": [] },
  "sources": [
    { "path": "/some/source/liba.cpp" }
  ],
  "compileDependencies": []
})===");
  temp_directory.write(".cmake/api/v1/reply/target-libb.json",
                       R"===({
  "id": "libb::@1",
  "name": "libb",
  "type": "STATIC_LIBRARY",
  "fileSets": [],
  "backtraceGraph": {
    "commands": ["target_link_libraries"],
    "files": ["lib/CMakeLists.txt"],
    "nodes": [
      { "file": 0 },
      { "command": 0, "file": 0, "line": 21, "parent": 0 }
    ]
  },
  "sources": [
    { "path": "/some/source/libb.cpp" }
  ],
  "compileDependencies": [
    { "id": "liba::@1", "backtrace": 1 }
  ],
  "dependencies": [
    { "id": "liba::@1", "backtrace": 1 }
  ]
})===");

  auto loader = target_model::Target_model_loader::create();
  auto result = loader->load_directory(build_dir);
  if (!result.has_value())
  {
    FAIL(result.error());
  }

  auto target_model = loader->make_target_model({});
  auto data = target_model.get_target_data(target_model::Target{"libb"});
  if (!data)
  {
    FAIL("Target data not found for libb");
  }
  REQUIRE(data.has_value());

  const auto& libb = data->get(); // NOLINT(bugprone-unchecked-optional-access)
  auto location = libb.dependency_locations.find(target_model::Target{"liba"});
  REQUIRE(location != libb.dependency_locations.end());
  CHECK(location->second.file == std::filesystem::path{"lib/CMakeLists.txt"});
  CHECK(location->second.line == 21);
}

TEST_CASE("target_model: file_api_target_model_loader_impl reads the location of a deferred call",
          "[target_model]")
{
  // CMake puts a frame with line -1 between a call made by cmake_language(DEFER) and the
  // directory it runs in.
  Temp_directory temp_directory{"lwyi-file-api-test-deferred-call"};
  const auto& build_dir = temp_directory.path();

  temp_directory.write(".cmake/api/v1/reply/codemodel-v2-123.json",
                       R"===({
  "version": { "major": 2, "minor": 10 },
  "paths": { "source": "/some/source" },
  "configurations": [
    {
      "targets": [
        { "id": "liba::@1", "name": "liba", "jsonFile": "target-liba.json" },
        { "id": "libb::@1", "name": "libb", "jsonFile": "target-libb.json" }
      ]
    }
  ]
})===");
  temp_directory.write(".cmake/api/v1/reply/target-liba.json",
                       R"===({
  "id": "liba::@1",
  "name": "liba",
  "type": "STATIC_LIBRARY",
  "fileSets": [],
  "backtraceGraph": { "commands": [], "files": [], "nodes": [] },
  "sources": [
    { "path": "/some/source/liba.cpp" }
  ],
  "compileDependencies": []
})===");
  temp_directory.write(".cmake/api/v1/reply/target-libb.json",
                       R"===({
  "id": "libb::@1",
  "name": "libb",
  "type": "STATIC_LIBRARY",
  "fileSets": [],
  "backtraceGraph": {
    "commands": ["target_link_libraries"],
    "files": ["lib/CMakeLists.txt"],
    "nodes": [
      { "file": 0 },
      { "file": 0, "line": -1, "parent": 0 },
      { "command": 0, "file": 0, "line": 9, "parent": 1 }
    ]
  },
  "sources": [
    { "path": "/some/source/libb.cpp" }
  ],
  "compileDependencies": [
    { "id": "liba::@1", "backtrace": 2 }
  ],
  "dependencies": [
    { "id": "liba::@1", "backtrace": 2 }
  ]
})===");

  auto loader = target_model::Target_model_loader::create();
  auto result = loader->load_directory(build_dir);
  if (!result.has_value())
  {
    FAIL(result.error());
  }

  auto target_model = loader->make_target_model({});
  auto data = target_model.get_target_data(target_model::Target{"libb"});
  REQUIRE(data.has_value());

  const auto& libb = data->get(); // NOLINT(bugprone-unchecked-optional-access)
  auto location = libb.dependency_locations.find(target_model::Target{"liba"});
  REQUIRE(location != libb.dependency_locations.end());
  CHECK(location->second.file == std::filesystem::path{"lib/CMakeLists.txt"});
  CHECK(location->second.line == 9);
}

TEST_CASE("target_model: file_api_target_model_loader_impl fails for missing codemodel reply",
          "[target_model]")
{
  Temp_directory temp_directory{"lwyi-file-api-test-missing-codemodel"};
  auto loader = target_model::Target_model_loader::create();
  auto result = loader->load_directory(temp_directory.path());
  REQUIRE(!result.has_value());
  CHECK((result.error().find("could not locate codemodel reply") != std::string::npos ||
         result.error().find("failed to locate CMake File API reply directory") !=
           std::string::npos));
}

TEST_CASE("target_model: file_api_target_model_loader_impl ignores unknown fields and "
          "reports malformed ones by path",
          "[target_model]")
{
  Temp_directory temp_directory{"lwyi-file-api-test-fields"};
  temp_directory.write(".cmake/api/v1/reply/codemodel-v2-1.json", R"===({
  "kind": "codemodel", "futureField": {"anything": [1, 2]},
  "version": { "major": 2, "minor": 10 },
  "paths": { "source": "/src", "build": "/build" },
  "configurations": [
    { "name": "Debug", "targets": [ { "id": "liba::@1", "name": "liba", "jsonFile": "target-liba.json" } ] }
  ]
})===");

  SECTION("unknown fields are ignored")
  {
    temp_directory.write(".cmake/api/v1/reply/target-liba.json", R"===({
  "id": "liba::@1", "name": "liba", "type": "STATIC_LIBRARY", "futureField": true,
  "sources": [ { "path": "a.cpp", "compileGroupIndex": 0, "isGenerated": false } ]
})===");
    auto loader = target_model::Target_model_loader::create();
    auto result = loader->load_directory(temp_directory.path());
    if (!result.has_value())
    {
      FAIL(result.error());
    }
    auto model = loader->make_target_model({});
    auto data = model.get_target_data(target_model::Target{"liba"});
    REQUIRE(data.has_value());
    const auto& liba = data->get(); // NOLINT(bugprone-unchecked-optional-access)
    CHECK(liba.sources.contains(std::filesystem::path{"/src/a.cpp"}));
  }

  SECTION("a malformed field is reported with its file and path")
  {
    temp_directory.write(".cmake/api/v1/reply/target-liba.json", R"===({
  "id": "liba::@1", "name": "liba", "type": "STATIC_LIBRARY",
  "sources": [ { "path": "a.cpp" }, { "path": 7 } ]
})===");
    auto loader = target_model::Target_model_loader::create();
    auto result = loader->load_directory(temp_directory.path());
    REQUIRE_FALSE(result.has_value());
    CHECK(result.error().ends_with(
      "target-liba.json: field \"sources\": element 1: field \"path\": expected string"));
  }
}

TEST_CASE("target_model: file_api_target_model_loader_impl ignores the compiler's built-in "
          "include directories",
          "[target_model]")
{
  Temp_directory temp_directory{"lwyi-file-api-test-builtin-includes"};
  temp_directory.write(".cmake/api/v1/reply/codemodel-v2-1.json", R"===({
  "kind": "codemodel",
  "version": { "major": 2, "minor": 12 },
  "paths": { "source": "/src", "build": "/build" },
  "configurations": [
    {
      "name": "Debug",
      "targets": [ { "id": "liba::@1", "name": "liba", "jsonFile": "target-liba.json" } ],
      "abstractTargets": [
        { "id": "libsystem::@1", "name": "libsystem", "jsonFile": "target-libsystem.json" }
      ]
    }
  ]
})===");
  temp_directory.write(".cmake/api/v1/reply/target-liba.json", R"===({
  "id": "liba::@1", "name": "liba", "type": "STATIC_LIBRARY",
  "interfaceIncludes": [
    { "path": "/usr/include" },
    { "path": "/usr/include/liba" }
  ]
})===");
  temp_directory.write(".cmake/api/v1/reply/target-libsystem.json", R"===({
  "id": "libsystem::@1", "name": "libsystem", "type": "SHARED_LIBRARY", "imported": true,
  "interfaceIncludes": [ { "path": "/usr/include" } ]
})===");

  SECTION("a built-in directory is dropped but its subdirectories are kept")
  {
    temp_directory.write(".cmake/api/v1/reply/toolchains-v1-1.json", R"===({
  "kind": "toolchains",
  "version": { "major": 1, "minor": 0 },
  "toolchains": [
    { "language": "C", "compiler": { "implicit": {} } },
    { "language": "CXX",
      "compiler": { "implicit": { "includeDirectories": [ "/usr/include/c++/15", "/usr/include" ] } } }
  ]
})===");
    auto loader = target_model::Target_model_loader::create();
    auto result = loader->load_directory(temp_directory.path());
    if (!result.has_value())
    {
      FAIL(result.error());
    }
    auto model = loader->make_target_model({});

    auto data = model.get_target_data(target_model::Target{"liba"});
    REQUIRE(data.has_value());
    const auto& liba = data->get(); // NOLINT(bugprone-unchecked-optional-access)
    CHECK(liba.interface_include_directories ==
          std::unordered_set<std::filesystem::path>{"/usr/include/liba"});

    // An imported target left with no headers or include directories is skipped.
    CHECK_FALSE(model.get_target_data(target_model::Target{"libsystem"}).has_value());
  }

  SECTION("without a toolchains reply nothing is dropped")
  {
    auto loader = target_model::Target_model_loader::create();
    auto result = loader->load_directory(temp_directory.path());
    if (!result.has_value())
    {
      FAIL(result.error());
    }
    auto model = loader->make_target_model({});

    auto data = model.get_target_data(target_model::Target{"liba"});
    REQUIRE(data.has_value());
    const auto& liba = data->get(); // NOLINT(bugprone-unchecked-optional-access)
    CHECK(liba.interface_include_directories ==
          std::unordered_set<std::filesystem::path>{"/usr/include", "/usr/include/liba"});

    data = model.get_target_data(target_model::Target{"libsystem"});
    REQUIRE(data.has_value());
    const auto& libsystem = data->get(); // NOLINT(bugprone-unchecked-optional-access)
    CHECK(libsystem.interface_include_directories ==
          std::unordered_set<std::filesystem::path>{"/usr/include"});
  }
}
