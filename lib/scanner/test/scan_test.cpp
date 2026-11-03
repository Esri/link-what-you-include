// Copyright (c) 2025 Environmental Systems Research Institute, Inc.
// SPDX-License-Identifier: Apache-2.0

#include <scanner/scan.hpp>

#include <message/message.hpp>
#include <scanner/include.hpp>
#include <src/compile_command.hpp>
#include <src/include_sets.hpp>
#include <src/scan_impl.hpp>
#include <target_model/target_data.hpp>
#include <test_helper/test_helper.hpp>

#include <catch2/catch_test_macros.hpp>
#include <clang/Tooling/DependencyScanning/DependencyScanningFilesystem.h>
#include <llvm/ADT/IntrusiveRefCntPtr.h>
#include <llvm/ADT/Twine.h>
#include <llvm/Support/MemoryBuffer.h>
#include <llvm/Support/VirtualFileSystem.h>

#include <format>
#include <unordered_set>

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers)

template <>
struct std::formatter<scanner::Include_sets>
{
  template <typename ParseContext>
  constexpr auto parse(ParseContext& ctx)
  {
    return ctx.begin();
  }

  template <typename FormatContext>
  auto format(const scanner::Include_sets& is, FormatContext& ctx) const
  {
    auto out = ctx.out();
    out = std::format_to(out, "interface includes:");
    for (const auto& interface_include : is.interface_includes)
    {
      out = std::format_to(out, "\n  {}", interface_include.path.string());
      for (const auto& source_line : interface_include.include_chain)
      {
        out = std::format_to(out, "\n    {}", source_line);
      }
    }

    out = std::format_to(out, "\nincludes:");
    for (const auto& include : is.includes)
    {
      out = std::format_to(out, "\n  {}", include.path.string());
      for (const auto& source_line : include.include_chain)
      {
        out = std::format_to(out, "\n    {}", source_line);
      }
    }

    return out;
  }
};

namespace
{
llvm::IntrusiveRefCntPtr<llvm::vfs::InMemoryFileSystem> make_file_system()
{
  return llvm::IntrusiveRefCntPtr<llvm::vfs::InMemoryFileSystem>{
    new llvm::vfs::InMemoryFileSystem};
}

void add_file(llvm::vfs::InMemoryFileSystem& fs,
              const std::filesystem::path& path,
              const char* content)
{
  fs.addFile(path.string(), 0, llvm::MemoryBuffer::getMemBuffer(content));
}

std::filesystem::path fake_cwd()
{
#ifdef _WIN32
  return "C:/test";
#else
  return "/test";
#endif
}
} // namespace

TEST_CASE("scanner: scan collects interface and private includes", "[scanner]")
{
  message::configure(message::Color_output::never, message::Message_level::normal);

  // GIVEN:
  //         private.cpp
  //           ╱     ╲
  //   interface.hpp  ╲
  //         ╱         ╲
  //      a.hpp       b.hpp
  auto fs = make_file_system();
  const auto cwd = fake_cwd();
  add_file(*fs, cwd / "a.hpp", "");
  add_file(*fs, cwd / "b.hpp", "");
  add_file(*fs, cwd / "interface.hpp", R"(
    #include "a.hpp"
    )");
  add_file(*fs, cwd / "private.cpp", R"(
    #include "interface.hpp"
    #include "b.hpp"
    )");
  target_model::Target_data target_data;
  target_data.interface_headers = {cwd / "interface.hpp"};
  target_data.sources = {cwd / "private.cpp"};

  // EXPECT:
  //   interface includes: a.hpp
  //   includes:           a.hpp, b.hpp
  scanner::Include_sets expected{
    .interface_includes = {{cwd / "a.hpp", {{cwd / "interface.hpp", 2}}}},
    .includes = {{cwd / "a.hpp", {{cwd / "private.cpp", 2}, {cwd / "interface.hpp", 2}}},
                 {cwd / "b.hpp", {{cwd / "private.cpp", 3}}}}};

  scanner::Compile_command compile_commands{cwd,
                                            cwd / "private.cpp",
                                            {"clang", (cwd / "private.cpp").string()}};
  clang::tooling::dependencies::DependencyScanningFilesystemSharedCache dep_cache;
  auto output = scanner::scan_impl(fs, dep_cache, target_data, compile_commands);
  REQUIRE(output.has_value() == true);
  CHECK(expected == output->include_sets);
}

TEST_CASE("scanner: scan does not collect all transitive includes", "[scanner]")
{
  message::configure(message::Color_output::never, message::Message_level::normal);

  // Given:
  //         private.cpp
  //           ╱    ╲
  //   interface.hpp ╲
  //         ╱        ╲
  //      a.hpp      b.hpp
  //         ╲        ╱
  //        x.hpp  y.hpp
  //           ╲    ╱
  //            z.hpp
  auto fs = make_file_system();
  const auto cwd = fake_cwd();
  add_file(*fs, cwd / "x.hpp", R"(
    #include "z.hpp"
    )");
  add_file(*fs, cwd / "y.hpp", R"(
    #include "z.hpp"
    )");
  add_file(*fs, cwd / "z.hpp", R"(
    #ifndef z_hpp_guard
    #define z_hpp_guard
    #endif
    )");
  add_file(*fs, cwd / "a.hpp", R"(
    #include "x.hpp"
    )");
  add_file(*fs, cwd / "b.hpp", R"(
    #include "y.hpp"
    )");
  add_file(*fs, cwd / "interface.hpp", R"(
    #include "a.hpp"
    )");
  add_file(*fs, cwd / "private.cpp", R"(
    #include "interface.hpp"
    #include "b.hpp"
    )");
  target_model::Target_data target_data;
  target_data.interface_headers = {cwd / "interface.hpp"};
  target_data.sources = {cwd / "private.cpp"};

  // Expect:
  //   interface includes: a.hpp
  //   includes:           a.hpp, b.hpp
  scanner::Include_sets expected{
    .interface_includes = {{cwd / "a.hpp", {{cwd / "interface.hpp", 2}}}},
    .includes = {{cwd / "a.hpp", {{cwd / "private.cpp", 2}, {cwd / "interface.hpp", 2}}},
                 {cwd / "b.hpp", {{cwd / "private.cpp", 3}}}}};

  scanner::Compile_command compile_commands{cwd,
                                            cwd / "private.cpp",
                                            {"clang", (cwd / "private.cpp").string()}};
  clang::tooling::dependencies::DependencyScanningFilesystemSharedCache dep_cache;
  auto output = scanner::scan_impl(fs, dep_cache, target_data, compile_commands);
  REQUIRE(output.has_value() == true);
  CHECK(expected == output->include_sets);
}

TEST_CASE("scanner: scan collects tranitive interface includes", "[scanner]")
{
  message::configure(message::Color_output::never, message::Message_level::normal);

  // Given:
  //      private.cpp
  //          │
  //          │
  //      interface_1.hpp
  //       ╱     ╲
  //      ╱       ╲
  //   a.hpp  interface_2.hpp
  //            ╱    ╲
  //           ╱      ╲
  //        b.hpp  interface_3.hpp
  //                  ╱
  //                 ╱
  //              c.hpp
  auto fs = make_file_system();
  const auto cwd = fake_cwd();
  add_file(*fs, cwd / "a.hpp", "");
  add_file(*fs, cwd / "b.hpp", "");
  add_file(*fs, cwd / "c.hpp", "");
  add_file(*fs, cwd / "interface_1.hpp", R"(
    #include "a.hpp"
    #include "interface_2.hpp"
    )");
  add_file(*fs, cwd / "interface_2.hpp", R"(
    #include "b.hpp"
    #include "interface_3.hpp"
    )");
  add_file(*fs, cwd / "interface_3.hpp", R"(
    #include "c.hpp"
    )");
  add_file(*fs, cwd / "private.cpp", R"(
    #include "interface_1.hpp"
    )");
  target_model::Target_data target_data;
  target_data.interface_headers = {cwd / "interface_1.hpp",
                                   cwd / "interface_2.hpp",
                                   cwd / "interface_3.hpp"};
  target_data.sources = {cwd / "private.cpp"};

  // Expect:
  //   dependencies:           a.hpp, b.hpp, c.hpp
  //   interface dependencies: a.hpp, b.hpp, c.hpp
  scanner::Include_sets expected{
    .interface_includes = {{cwd / "a.hpp", {{cwd / "interface_1.hpp", 2}}},
                           {cwd / "b.hpp", {{cwd / "interface_2.hpp", 2}}},
                           {cwd / "c.hpp", {{cwd / "interface_3.hpp", 2}}}},
    .includes = {{cwd / "a.hpp", {{cwd / "private.cpp", 2}, {cwd / "interface_1.hpp", 2}}},
                 {cwd / "b.hpp",
                  {{cwd / "private.cpp", 2},
                   {cwd / "interface_1.hpp", 3},
                   {cwd / "interface_2.hpp", 2}}},
                 {cwd / "c.hpp",
                  {{cwd / "private.cpp", 2},
                   {cwd / "interface_1.hpp", 3},
                   {cwd / "interface_2.hpp", 3},
                   {cwd / "interface_3.hpp", 2}}}}};

  scanner::Compile_command compile_commands{cwd,
                                            cwd / "private.cpp",
                                            {"clang", (cwd / "private.cpp").string()}};
  clang::tooling::dependencies::DependencyScanningFilesystemSharedCache dep_cache;
  auto output = scanner::scan_impl(fs, dep_cache, target_data, compile_commands);
  REQUIRE(output.has_value() == true);
  CHECK(expected == output->include_sets);
}

TEST_CASE("scanner: scan collects transitive private includes", "[scanner]")
{
  message::configure(message::Color_output::never, message::Message_level::normal);

  // Given:
  //          private.cpp
  //               │
  //               │
  //          private_1.hpp
  //            ╱     ╲
  //           ╱       ╲
  //        a.hpp   private_2.hpp
  //                  ╱    ╲
  //                 ╱      ╲
  //              b.hpp  private_3.hpp
  //                       ╱
  //                      ╱
  //                   c.hpp
  auto fs = make_file_system();
  const auto cwd = fake_cwd();
  add_file(*fs, cwd / "a.hpp", "");
  add_file(*fs, cwd / "b.hpp", "");
  add_file(*fs, cwd / "c.hpp", "");
  add_file(*fs, cwd / "private.cpp", R"(
    #include "private_1.hpp"
    )");
  add_file(*fs, cwd / "private_1.hpp", R"(
    #include "private_2.hpp"
    #include "a.hpp"
    )");
  add_file(*fs, cwd / "private_2.hpp", R"(
    #include "private_3.hpp"
    #include "b.hpp"
    )");
  add_file(*fs, cwd / "private_3.hpp", R"(
    #include "c.hpp"
    )");
  target_model::Target_data target_data;
  target_data.interface_headers = {};
  target_data.sources = {cwd / "private.cpp",
                         cwd / "private_1.hpp",
                         cwd / "private_2.hpp",
                         cwd / "private_3.hpp"};

  // Expect:
  //   dependencies:           a.hpp, b.hpp, and c.hpp
  //   interface dependencies:
  scanner::Include_sets expected{
    .interface_includes = {},
    .includes = {
      {cwd / "a.hpp", {{cwd / "private.cpp", 2}, {cwd / "private_1.hpp", 3}}},
      {cwd / "b.hpp",
       {{cwd / "private.cpp", 2}, {cwd / "private_1.hpp", 2}, {cwd / "private_2.hpp", 3}}},
      {cwd / "c.hpp",
       {{cwd / "private.cpp", 2},
        {cwd / "private_1.hpp", 2},
        {cwd / "private_2.hpp", 2},
        {cwd / "private_3.hpp", 2}}},
    }};

  scanner::Compile_command compile_commands{cwd,
                                            cwd / "private.cpp",
                                            {"clang", (cwd / "private.cpp").string()}};
  clang::tooling::dependencies::DependencyScanningFilesystemSharedCache dep_cache;
  auto output = scanner::scan_impl(fs, dep_cache, target_data, compile_commands);
  REQUIRE(output.has_value() == true);
  CHECK(expected == output->include_sets);
}

TEST_CASE("scanner: scan collects interface includes externally included", "[scanner]")
{
  message::configure(message::Color_output::never, message::Message_level::normal);

  // Given:
  //   private.cpp
  //        │
  //      a.hpp
  //        │
  //   interface.hpp
  //        │
  //      b.hpp
  auto fs = make_file_system();
  const auto cwd = fake_cwd();
  add_file(*fs, cwd / "a.hpp", R"(
    #include "interface.hpp"
    )");
  add_file(*fs, cwd / "b.hpp", "");
  add_file(*fs, cwd / "interface.hpp", R"(
    #include "b.hpp"
    )");
  add_file(*fs, cwd / "private.cpp", R"(
    #include "a.hpp"
    )");
  target_model::Target_data target_data;
  target_data.interface_headers = {cwd / "interface.hpp"};
  target_data.sources = {cwd / "private.cpp"};

  // Expect:
  //   dependencies: a.hpp
  //   interface dependencies: b.hpp
  scanner::Include_sets expected{.interface_includes = {{cwd / "b.hpp",
                                                         {{cwd / "interface.hpp", 2}}}},
                                 .includes = {{cwd / "a.hpp", {{cwd / "private.cpp", 2}}}}};

  scanner::Compile_command compile_commands{cwd,
                                            cwd / "private.cpp",
                                            {"clang", (cwd / "private.cpp").string()}};
  clang::tooling::dependencies::DependencyScanningFilesystemSharedCache dep_cache;
  auto output = scanner::scan_impl(fs, dep_cache, target_data, compile_commands);
  REQUIRE(output.has_value() == true);
  CHECK(expected == output->include_sets);
}

TEST_CASE("scanner: scan does not collect private includes externally included", "[scanner]")
{
  message::configure(message::Color_output::never, message::Message_level::normal);

  // TODO: scan should produce an error when including private_1.hpp from a.hpp

  // Given:
  //   private.cpp
  //        │
  //      a.hpp
  //        │
  //   private_1.hpp
  //        │
  //      b.hpp
  auto fs = make_file_system();
  const auto cwd = fake_cwd();
  add_file(*fs, cwd / "a.hpp", R"(
    #include "private_1.hpp"
    )");
  add_file(*fs, cwd / "b.hpp", "");
  add_file(*fs, cwd / "private_1.hpp", R"(
    #include "b.hpp"
    )");
  add_file(*fs, cwd / "private.cpp", R"(
    #include "a.hpp"
    )");
  target_model::Target_data target_data;
  target_data.interface_headers = {};
  target_data.sources = {cwd / "private.cpp", cwd / "private_1.hpp"};

  // Expect:
  //   dependencies: a.hpp
  //   interface dependencies:
  scanner::Include_sets expected{.interface_includes = {},
                                 .includes = {{cwd / "a.hpp", {{cwd / "private.cpp", 2}}}}};

  scanner::Compile_command compile_commands{cwd,
                                            cwd / "private.cpp",
                                            {"clang", (cwd / "private.cpp").string()}};
  clang::tooling::dependencies::DependencyScanningFilesystemSharedCache dep_cache;
  auto output = scanner::scan_impl(fs, dep_cache, target_data, compile_commands);
  REQUIRE(output.has_value() == true);
  CHECK(expected == output->include_sets);
}

TEST_CASE("scanner: scan collects private includes previously externally included", "[scanner]")
{
  message::configure(message::Color_output::never, message::Message_level::normal);

  // Given:
  //    private.cpp
  //       ╱   ╲
  //      ╱     ╲
  //   a.hpp   b.hpp
  //     │
  //   b.hpp
  auto fs = make_file_system();
  const auto cwd = fake_cwd();
  add_file(*fs, cwd / "a.hpp", R"(
    #include "b.hpp"
    )");
  add_file(*fs, cwd / "b.hpp", R"(
    #ifndef b_hpp_guard
    #define b_hpp_guard
    #endif
    )");
  add_file(*fs, cwd / "private.cpp", R"(
    #include "a.hpp"
    #include "b.hpp"
    )");
  target_model::Target_data target_data;
  target_data.interface_headers = {};
  target_data.sources = {cwd / "private.cpp"};

  // Expect:
  //   interface includes:
  //   includes:           a.hpp b.hpp
  scanner::Include_sets expected{.interface_includes = {},
                                 .includes = {{cwd / "a.hpp", {{cwd / "private.cpp", 2}}},
                                              {cwd / "b.hpp", {{cwd / "private.cpp", 3}}}}};

  scanner::Compile_command compile_commands{cwd,
                                            cwd / "private.cpp",
                                            {"clang", (cwd / "private.cpp").string()}};
  clang::tooling::dependencies::DependencyScanningFilesystemSharedCache dep_cache;
  auto output = scanner::scan_impl(fs, dep_cache, target_data, compile_commands);
  REQUIRE(output.has_value() == true);
  CHECK(expected == output->include_sets);
}

TEST_CASE("scanner: scan collects interface includes previously externally included",
          "[scanner]")
{
  message::configure(message::Color_output::never, message::Message_level::normal);

  // Given:
  //   private.cpp
  //       ╱   ╲
  //      ╱     ╲
  //   a.hpp  interface.hpp
  //      ╲     ╱
  //       ╲   ╱
  //       b.hpp
  auto fs = make_file_system();
  const auto cwd = fake_cwd();
  add_file(*fs, cwd / "a.hpp", R"(
    #include "b.hpp"
    )");
  add_file(*fs, cwd / "b.hpp", R"(
    #ifndef b_hpp_guard
    #define b_hpp_guard
    #endif
    )");
  add_file(*fs, cwd / "interface.hpp", R"(
    #include "b.hpp"
    )");
  add_file(*fs, cwd / "private.cpp", R"(
    #include "a.hpp"
    #include "interface.hpp"
    )");
  target_model::Target_data target_data;
  target_data.interface_headers = {cwd / "interface.hpp"};
  target_data.sources = {cwd / "private.cpp"};

  // Expect:
  //   interface includes: b.hpp
  //   includes:           a.hpp b.hpp
  scanner::Include_sets expected{
    .interface_includes = {{cwd / "b.hpp", {{cwd / "interface.hpp", 2}}}},
    .includes = {
      {cwd / "a.hpp", {{cwd / "private.cpp", 2}}},
      {cwd / "b.hpp", {{cwd / "private.cpp", 3}, {cwd / "interface.hpp", 2}}},
    }};

  scanner::Compile_command compile_commands{cwd,
                                            cwd / "private.cpp",
                                            {"clang", (cwd / "private.cpp").string()}};
  clang::tooling::dependencies::DependencyScanningFilesystemSharedCache dep_cache;
  auto output = scanner::scan_impl(fs, dep_cache, target_data, compile_commands);
  REQUIRE(output.has_value() == true);
  CHECK(expected == output->include_sets);
}

TEST_CASE("scanner: scan collects interface includes previously privately included",
          "[scanner]")
{
  message::configure(message::Color_output::never, message::Message_level::normal);

  // Given:
  //   private.cpp
  //      ╱   ╲
  //     ╱     ╲
  //     ╲    interface.hpp
  //      ╲    ╱
  //       ╲  ╱
  //      a.hpp
  auto fs = make_file_system();
  const auto cwd = fake_cwd();
  add_file(*fs, cwd / "a.hpp", "");
  add_file(*fs, cwd / "interface.hpp", R"(
    #ifndef interface_hpp_guard
    #define interface_hpp_guard
    #include "a.hpp"
    #endif
    )");
  add_file(*fs, cwd / "private.cpp", R"(
    #include "a.hpp"
    #include "interface.hpp"
    )");
  target_model::Target_data target_data;
  target_data.interface_headers = {cwd / "interface.hpp"};
  target_data.sources = {cwd / "private.cpp"};

  // Expect:
  //   interface includes: a.hpp
  //   includes:           a.hpp
  scanner::Include_sets expected{.interface_includes = {{cwd / "a.hpp",
                                                         {{cwd / "interface.hpp", 4}}}},
                                 .includes = {{cwd / "a.hpp", {{cwd / "private.cpp", 2}}}}};

  scanner::Compile_command compile_commands{cwd,
                                            cwd / "private.cpp",
                                            {"clang", (cwd / "private.cpp").string()}};
  clang::tooling::dependencies::DependencyScanningFilesystemSharedCache dep_cache;
  auto output = scanner::scan_impl(fs, dep_cache, target_data, compile_commands);
  REQUIRE(output.has_value() == true);
  CHECK(expected == output->include_sets);
}

TEST_CASE("scanner: scan collects transitive interface includes previously externally included",
          "[scanner]")
{
  message::configure(message::Color_output::never, message::Message_level::normal);

  // Given:
  //      private.cpp
  //        ╱    ╲
  //      a.hpp   ╲
  //        ╲     ╱
  //     interface_1.hpp
  //       ╱     ╲
  //      ╱       ╲
  //   b.hpp  interface_2.hpp
  //           ╱     ╲
  //          ╱       ╲
  //       c.hpp  interface_3.hpp
  //                 ╱
  //                ╱
  //             d.hpp
  //
  auto fs = make_file_system();
  const auto cwd = fake_cwd();
  add_file(*fs, cwd / "a.hpp", R"(
    #include "interface_1.hpp"
    )");
  add_file(*fs, cwd / "b.hpp", "");
  add_file(*fs, cwd / "c.hpp", "");
  add_file(*fs, cwd / "d.hpp", "");
  add_file(*fs, cwd / "interface_3.hpp", R"(
    #include "d.hpp"
    )");
  add_file(*fs, cwd / "interface_2.hpp", R"(
    #include "c.hpp"
    #include "interface_3.hpp"
    )");
  add_file(*fs, cwd / "interface_1.hpp", R"(
    #ifndef interface_1_hpp_guard
    #define interface_1_hpp_guard
    #include "b.hpp"
    #include "interface_2.hpp"
    #endif
    )");
  add_file(*fs, cwd / "private.cpp", R"(
    #include "a.hpp"
    #include "interface_1.hpp"
    )");
  target_model::Target_data target_data;
  target_data.interface_headers = {cwd / "interface_1.hpp",
                                   cwd / "interface_2.hpp",
                                   cwd / "interface_3.hpp"};
  target_data.sources = {cwd / "private.cpp"};

  // Expect:
  //   interface includes: b.hpp c.hpp d.hpp
  //   includes:           a.hpp b.hpp c.hpp d.hpp
  scanner::Include_sets expected{
    .interface_includes = {{cwd / "b.hpp", {{cwd / "interface_1.hpp", 4}}},
                           {cwd / "c.hpp", {{cwd / "interface_2.hpp", 2}}},
                           {cwd / "d.hpp", {{cwd / "interface_3.hpp", 2}}}},
    .includes = {{cwd / "a.hpp", {{cwd / "private.cpp", 2}}},
                 {cwd / "b.hpp", {{cwd / "private.cpp", 3}, {cwd / "interface_1.hpp", 4}}},
                 {cwd / "c.hpp",
                  {{cwd / "private.cpp", 3},
                   {cwd / "interface_1.hpp", 5},
                   {cwd / "interface_2.hpp", 2}}},
                 {cwd / "d.hpp",
                  {{cwd / "private.cpp", 3},
                   {cwd / "interface_1.hpp", 5},
                   {cwd / "interface_2.hpp", 3},
                   {cwd / "interface_3.hpp", 2}}}}};

  scanner::Compile_command compile_commands{cwd,
                                            cwd / "private.cpp",
                                            {"clang", (cwd / "private.cpp").string()}};
  clang::tooling::dependencies::DependencyScanningFilesystemSharedCache dep_cache;
  auto output = scanner::scan_impl(fs, dep_cache, target_data, compile_commands);
  REQUIRE(output.has_value() == true);
  CHECK(expected == output->include_sets);
}

TEST_CASE("scanner: scan collects transitive interface includes previously externally included v2",
          "[scanner]")
{
  message::configure(message::Color_output::never, message::Message_level::normal);

  // Given:
  //      private.cpp
  //        ╱    ╲
  //     a.hpp    ╲
  //       │       ╲
  //       │   interface_1.hpp
  //       │        │
  //       │        │
  //       │   interface_2.hpp
  //       │       ╱
  //       │      ╱
  //     interface_3.hpp
  //          │
  //          │
  //         b.hpp
  //
  auto fs = make_file_system();
  const auto cwd = fake_cwd();
  add_file(*fs, cwd / "a.hpp", R"(
    #include "interface_3.hpp"
    )");
  add_file(*fs, cwd / "b.hpp", "");
  add_file(*fs, cwd / "interface_3.hpp", R"(
    #ifndef interface_3_hpp_guard
    #define interface_3_hpp_guard
    #include "b.hpp"
    #endif
    )");
  add_file(*fs, cwd / "interface_2.hpp", R"(
    #include "interface_3.hpp"
    )");
  add_file(*fs, cwd / "interface_1.hpp", R"(
    #include "interface_2.hpp"
    )");
  add_file(*fs, cwd / "private.cpp", R"(
    #include "a.hpp"
    #include "interface_1.hpp"
    )");
  target_model::Target_data target_data;
  target_data.interface_headers = {cwd / "interface_1.hpp",
                                   cwd / "interface_2.hpp",
                                   cwd / "interface_3.hpp"};
  target_data.sources = {cwd / "private.cpp"};

  // Expect:
  //   interface includes: b.hpp
  //   includes:           a.hpp b.hpp
  scanner::Include_sets expected{.interface_includes = {{cwd / "b.hpp",
                                                         {{cwd / "interface_3.hpp", 4}}}},
                                 .includes = {{cwd / "a.hpp", {{cwd / "private.cpp", 2}}},
                                              {cwd / "b.hpp",
                                               {{cwd / "private.cpp", 3},
                                                {cwd / "interface_1.hpp", 2},
                                                {cwd / "interface_2.hpp", 2},
                                                {cwd / "interface_3.hpp", 4}}}}};

  scanner::Compile_command compile_commands{cwd,
                                            cwd / "private.cpp",
                                            {"clang", (cwd / "private.cpp").string()}};
  clang::tooling::dependencies::DependencyScanningFilesystemSharedCache dep_cache;
  auto output = scanner::scan_impl(fs, dep_cache, target_data, compile_commands);
  REQUIRE(output.has_value() == true);
  CHECK(expected == output->include_sets);
}

TEST_CASE("scanner: scan collects transitive private includes previously externally included",
          "[scanner]")
{
  message::configure(message::Color_output::never, message::Message_level::normal);

  // TODO: scan should produce an error when including private_1.hpp from a.hpp

  // Given:
  //      private.cpp
  //        ╱    ╲
  //      a.hpp   ╲
  //        ╲     ╱
  //     private_1.hpp
  //       ╱     ╲
  //      ╱       ╲
  //   b.hpp  private_2.hpp
  //           ╱     ╲
  //          ╱       ╲
  //       c.hpp  private_3.hpp
  //                 ╱
  //                ╱
  //             d.hpp
  //
  auto fs = make_file_system();
  const auto cwd = fake_cwd();
  add_file(*fs, cwd / "a.hpp", R"(
    #include "private_1.hpp"
    )");
  add_file(*fs, cwd / "b.hpp", "");
  add_file(*fs, cwd / "c.hpp", "");
  add_file(*fs, cwd / "d.hpp", "");
  add_file(*fs, cwd / "private_3.hpp", R"(
    #include "d.hpp"
    )");
  add_file(*fs, cwd / "private_2.hpp", R"(
    #include "c.hpp"
    #include "private_3.hpp"
    )");
  add_file(*fs, cwd / "private_1.hpp", R"(
    #ifndef private_1_hpp_guard
    #define private_1_hpp_guard
    #include "b.hpp"
    #include "private_2.hpp"
    #endif
    )");
  add_file(*fs, cwd / "private.cpp", R"(
    #include "a.hpp"
    #include "private_1.hpp"
    )");
  target_model::Target_data target_data;
  target_data.interface_headers = {};
  target_data.sources = {cwd / "private.cpp",
                         cwd / "private_1.hpp",
                         cwd / "private_2.hpp",
                         cwd / "private_3.hpp"};

  // Expect:
  //   interface includes: b.hpp c.hpp d.hpp
  //   includes:           a.hpp b.hpp c.hpp d.hpp
  scanner::Include_sets expected{
    .interface_includes = {},
    .includes = {
      {cwd / "a.hpp", {{cwd / "private.cpp", 2}}},
      {cwd / "b.hpp", {{cwd / "private.cpp", 3}, {cwd / "private_1.hpp", 4}}},
      {cwd / "c.hpp",
       {{cwd / "private.cpp", 3}, {cwd / "private_1.hpp", 5}, {cwd / "private_2.hpp", 2}}},
      {cwd / "d.hpp",
       {{cwd / "private.cpp", 3},
        {cwd / "private_1.hpp", 5},
        {cwd / "private_2.hpp", 3},
        {cwd / "private_3.hpp", 2}}}}};

  scanner::Compile_command compile_commands{cwd,
                                            cwd / "private.cpp",
                                            {"clang", (cwd / "private.cpp").string()}};
  clang::tooling::dependencies::DependencyScanningFilesystemSharedCache dep_cache;
  auto output = scanner::scan_impl(fs, dep_cache, target_data, compile_commands);
  REQUIRE(output.has_value() == true);
  CHECK(expected == output->include_sets);
}

TEST_CASE("scanner: scan collects transitive interface includes through a so-called private header",
          "[scanner]")
{
  message::configure(message::Color_output::never, message::Message_level::normal);

  // TODO: scan should produce an error when including private_1.hpp from interface_1.hpp

  // Given:
  //      private.cpp
  //          │
  //          │
  //      interface_1.hpp
  //       ╱     ╲
  //      ╱       ╲
  //   a.hpp  private_1.hpp
  //            ╱    ╲
  //           ╱      ╲
  //        b.hpp   private_2.hpp
  //                  ╱
  //                 ╱
  //              c.hpp
  auto fs = make_file_system();
  const auto cwd = fake_cwd();
  add_file(*fs, cwd / "a.hpp", "");
  add_file(*fs, cwd / "b.hpp", "");
  add_file(*fs, cwd / "c.hpp", "");
  add_file(*fs, cwd / "interface_1.hpp", R"(
    #include "a.hpp"
    #include "private_1.hpp"
    )");
  add_file(*fs, cwd / "private_1.hpp", R"(
    #include "b.hpp"
    #include "private_2.hpp"
    )");
  add_file(*fs, cwd / "private_2.hpp", R"(
    #include "c.hpp"
    )");
  add_file(*fs, cwd / "private.cpp", R"(
    #include "interface_1.hpp"
    )");
  target_model::Target_data target_data;
  target_data.interface_headers = {cwd / "interface_1.hpp"};
  target_data.sources = {cwd / "private.cpp", cwd / "private_1.hpp", cwd / "private_2.hpp"};

  // Expect:
  //   dependencies:           a.hpp, b.hpp, c.hpp
  //   interface dependencies: a.hpp, b.hpp, c.hpp
  scanner::Include_sets expected{
    .interface_includes = {{cwd / "a.hpp", {{cwd / "interface_1.hpp", 2}}},
                           {cwd / "b.hpp",
                            {{cwd / "interface_1.hpp", 3}, {cwd / "private_1.hpp", 2}}},
                           {cwd / "c.hpp",
                            {{cwd / "interface_1.hpp", 3},
                             {cwd / "private_1.hpp", 3},
                             {cwd / "private_2.hpp", 2}}}},
    .includes = {
      {cwd / "a.hpp", {{cwd / "private.cpp", 2}, {cwd / "interface_1.hpp", 2}}},
      {cwd / "b.hpp",
       {{cwd / "private.cpp", 2}, {cwd / "interface_1.hpp", 3}, {cwd / "private_1.hpp", 2}}},
      {cwd / "c.hpp",
       {{cwd / "private.cpp", 2},
        {cwd / "interface_1.hpp", 3},
        {cwd / "private_1.hpp", 3},
        {cwd / "private_2.hpp", 2}}}}};

  scanner::Compile_command compile_commands{cwd,
                                            cwd / "private.cpp",
                                            {"clang", (cwd / "private.cpp").string()}};
  clang::tooling::dependencies::DependencyScanningFilesystemSharedCache dep_cache;
  auto output = scanner::scan_impl(fs, dep_cache, target_data, compile_commands);
  REQUIRE(output.has_value() == true);
  CHECK(expected == output->include_sets);
}

TEST_CASE("scanner: scan sees all dependencies from a file included in multiple contexts",
          "[scanner]")
{
  message::configure(message::Color_output::never, message::Message_level::normal);

  // Given:
  //           private.cpp
  //             ╱    ╲
  //          a.hpp    ╲
  //           ╱        ╲
  //   interface.hpp   interface.hpp
  //          │          │
  //        b.hpp      c.hpp
  // Where:
  //   interface.hpp does not have include guards and has different dependencies based on preprocessor definitions
  auto fs = make_file_system();
  const auto cwd = fake_cwd();
  add_file(*fs, cwd / "a.hpp", R"(
    #ifndef a_hpp_guard
    #define a_hpp_guard
    #include "interface.hpp"
    #endif
    )");
  add_file(*fs, cwd / "b.hpp", "");
  add_file(*fs, cwd / "c.hpp", "");
  add_file(*fs, cwd / "interface.hpp", R"(
    #ifdef INTERNAL
    #  include "c.hpp"
    #else
    #  include "b.hpp"
    #endif
    )");
  add_file(*fs, cwd / "private.cpp", R"(
    #include "a.hpp"
    #define INTERNAL 1
    #include "interface.hpp"
    )");
  target_model::Target_data target_data;
  target_data.interface_headers = {cwd / "interface.hpp"};
  target_data.sources = {cwd / "private.cpp"};

  // Probabal Expectation (TODO: is support for this possible?):
  //   interface includes: b.hpp
  //   includes:           a.hpp c.hpp
  //
  // Current behavior:
  //   interface includes: b.hpp c.hpp
  //   includes:           a.hpp b.hpp c.hpp
  scanner::Include_sets expected{
    .interface_includes = {{cwd / "b.hpp", {{cwd / "interface.hpp", 5}}},
                           {cwd / "c.hpp", {{cwd / "interface.hpp", 3}}}},
    .includes = {{cwd / "a.hpp", {{cwd / "private.cpp", 2}}},
                 {cwd / "b.hpp", {{cwd / "private.cpp", 4}, {cwd / "interface.hpp", 5}}},
                 {cwd / "c.hpp", {{cwd / "private.cpp", 4}, {cwd / "interface.hpp", 3}}}}};

  scanner::Compile_command compile_commands{cwd,
                                            cwd / "private.cpp",
                                            {"clang", (cwd / "private.cpp").string()}};
  clang::tooling::dependencies::DependencyScanningFilesystemSharedCache dep_cache;
  auto output = scanner::scan_impl(fs, dep_cache, target_data, compile_commands);
  REQUIRE(output.has_value() == true);
  CHECK(expected == output->include_sets);
}

TEST_CASE("scanner: scan collects interface headers when main file is external", "[scanner]")
{
  message::configure(message::Color_output::never, message::Message_level::normal);

  // Given:
  //   generated.cpp
  //        │
  //   interface.hpp
  //      ╱    ╲
  //   a.hpp  b.hpp
  auto fs = make_file_system();
  const auto cwd = fake_cwd();
  add_file(*fs, cwd / "a.hpp", "");
  add_file(*fs, cwd / "b.hpp", "");
  add_file(*fs, cwd / "interface.hpp", R"(
    #include "a.hpp"
    #include "b.hpp"
    )");
  add_file(*fs, cwd / "generated.cpp", R"(
    #include "interface.hpp"
    )");
  target_model::Target_data target_data;
  target_data.interface_headers = {cwd / "interface.hpp"};
  target_data.sources = {};

  // Expect:
  //   dependencies:
  //   interface dependencies: a.hpp, b.hpp
  scanner::Include_sets expected{
    .interface_includes = {{cwd / "a.hpp", {{cwd / "interface.hpp", 2}}},
                           {cwd / "b.hpp", {{cwd / "interface.hpp", 3}}}},
    .includes = {}};

  scanner::Compile_command compile_commands{cwd,
                                            cwd / "generated.cpp",
                                            {"clang", (cwd / "generated.cpp").string()}};
  clang::tooling::dependencies::DependencyScanningFilesystemSharedCache dep_cache;
  auto output = scanner::scan_impl(fs, dep_cache, target_data, compile_commands);
  REQUIRE(output.has_value() == true);
  CHECK(expected == output->include_sets);
}

TEST_CASE("scanner: scan can distinguish private sources in the interface include directory",
          "[scanner]")
{
  message::configure(message::Color_output::never, message::Message_level::normal);

  // GIVEN:
  //         private.cpp
  //           ╱     ╲
  //   interface.hpp  ╲
  //         ╱         ╲
  //      a.hpp       b.hpp

  auto fs = make_file_system();
  const auto cwd = fake_cwd();
  const auto opt = cwd / "opt";
  const auto src = cwd / "src";
  add_file(*fs, opt / "a.hpp", "");
  add_file(*fs, opt / "b.hpp", "");
  add_file(*fs, src / "interface.hpp", R"(
    #include "a.hpp"
    )");
  add_file(*fs, src / "private.cpp", R"(
    #include "interface.hpp"
    #include "b.hpp"
    )");
  target_model::Target_data target_data;
  target_data.interface_headers = {src / "interface.hpp"};
  target_data.interface_include_directories = {src};
  target_data.sources = {src / "private.cpp"};

  // EXPECT:
  //   interface includes: a.hpp
  //   includes:           a.hpp, b.hpp
  scanner::Include_sets expected{
    .interface_includes = {{opt / "a.hpp", {{src / "interface.hpp", 2}}}},
    .includes = {{opt / "a.hpp", {{src / "private.cpp", 2}, {src / "interface.hpp", 2}}},
                 {opt / "b.hpp", {{src / "private.cpp", 3}}}}};

  scanner::Compile_command compile_commands{
    cwd,
    src / "private.cpp",
    {"clang", "-I", src.string(), "-I", opt.string(), (src / "private.cpp").string()}};
  clang::tooling::dependencies::DependencyScanningFilesystemSharedCache dep_cache;
  auto output = scanner::scan_impl(fs, dep_cache, target_data, compile_commands);
  REQUIRE(output.has_value() == true);
  CHECK(expected == output->include_sets);
}

TEST_CASE("scanner: scan handles relative quoted includes", "[scanner]")
{
  message::configure(message::Color_output::never, message::Message_level::normal);

  // GIVEN:
  //                    private.cpp
  //                         │
  //                         │
  //                  interface_1.hpp
  //                     ╱         ╲
  //                    ╱           ╲
  //            detail/detail.hpp   a.hpp
  //                ╱       ╲
  //               ╱         ╲
  //            b.hpp   "../interface_2.hpp"
  //                            │
  //                            │
  //                           c.hpp
  auto fs = make_file_system();
  const auto cwd = fake_cwd();
  add_file(*fs, cwd / "a.hpp", "");
  add_file(*fs, cwd / "b.hpp", "");
  add_file(*fs, cwd / "c.hpp", "");
  add_file(*fs, cwd / "interface_1.hpp", R"(
    #include "detail/detail.hpp"
    #include "a.hpp"
    )");
  add_file(*fs, cwd / "interface_2.hpp", R"(
    #include "c.hpp"
    )");
  add_file(*fs, cwd / "detail/detail.hpp", R"(
    #include "b.hpp"
    #include "../interface_2.hpp"
    )");
  add_file(*fs, cwd / "private.cpp", R"(
    #include "interface_1.hpp"
    )");
  target_model::Target_data target_data;
  target_data.interface_headers = {cwd / "interface_1.hpp",
                                   cwd / "interface_2.hpp",
                                   cwd / "detail/detail.hpp"};
  target_data.sources = {cwd / "private.cpp"};

  // EXPECT:
  //   interface includes: a.hpp, b.hpp, c.hpp
  //   includes:           a.hpp, b.hpp, c.hpp
  scanner::Include_sets expected{
    .interface_includes = {{cwd / "a.hpp", {{cwd / "interface_1.hpp", 3}}},
                           {cwd / "b.hpp", {{cwd / "detail/detail.hpp", 2}}},
                           {cwd / "c.hpp", {{cwd / "interface_2.hpp", 2}}}},
    .includes = {{cwd / "a.hpp", {{cwd / "private.cpp", 2}, {cwd / "interface_1.hpp", 3}}},
                 {cwd / "b.hpp",
                  {{cwd / "private.cpp", 2},
                   {cwd / "interface_1.hpp", 2},
                   {cwd / "detail/detail.hpp", 2}}},
                 {cwd / "c.hpp",
                  {{cwd / "private.cpp", 2},
                   {cwd / "interface_1.hpp", 2},
                   {cwd / "detail/detail.hpp", 3},
                   {cwd / "interface_2.hpp", 2}}}}};

  scanner::Compile_command compile_commands{
    cwd,
    cwd / "private.cpp",
    {"clang", "-I", cwd.string(), (cwd / "private.cpp").string()}};
  clang::tooling::dependencies::DependencyScanningFilesystemSharedCache dep_cache;
  auto output = scanner::scan_impl(fs, dep_cache, target_data, compile_commands);
  REQUIRE(output.has_value() == true);
  CHECK(expected == output->include_sets);
}

TEST_CASE("scanner: scan treats files included on the command line as a private include",
          "[scanner]")
{
  message::configure(message::Color_output::never, message::Message_level::normal);

  // Given:
  //    a.hpp         private.cpp
  //      │             ╱     ╲
  //    b.hpp   interface.hpp  ╲
  //                  ╱         ╲
  //               c.hpp       d.hpp
  //
  // Where: a.hpp is included on the command line
  auto fs = make_file_system();
  const auto cwd = fake_cwd();
  add_file(*fs, cwd / "a.hpp", R"(
    #include "b.hpp"
    )");
  add_file(*fs, cwd / "b.hpp", "");
  add_file(*fs, cwd / "c.hpp", "");
  add_file(*fs, cwd / "d.hpp", "");
  add_file(*fs, cwd / "interface.hpp", R"(
    #include "c.hpp"
    )");
  add_file(*fs, cwd / "private.cpp", R"(
    #include "interface.hpp"
    #include "d.hpp"
    )");
  target_model::Target_data target_data;
  target_data.interface_headers = {cwd / "interface.hpp"};
  target_data.sources = {cwd / "private.cpp"};

  scanner::Compile_command compile_commands{
    cwd,
    cwd / "private.cpp",
    {"clang", (cwd / "private.cpp").string(), "-include", (cwd / "a.hpp").string()}};

  // Expect:
  //   interface includes: c.hpp
  //   includes:           a.hpp, c.hpp
  scanner::Include_sets expected{
    .interface_includes = {{cwd / "c.hpp", {{cwd / "interface.hpp", 2}}}},
    .includes = {{cwd / "a.hpp", {{"", 1}}},
                 {cwd / "c.hpp", {{cwd / "private.cpp", 2}, {cwd / "interface.hpp", 2}}},
                 {cwd / "d.hpp", {{cwd / "private.cpp", 3}}}}};

  clang::tooling::dependencies::DependencyScanningFilesystemSharedCache dep_cache;
  auto output = scanner::scan_impl(fs, dep_cache, target_data, compile_commands);
  REQUIRE(output.has_value() == true);
  CHECK(expected == output->include_sets);
}

TEST_CASE("scanner: scan collects transitive includes from a command line private header",
          "[scanner]")
{
  message::configure(message::Color_output::never, message::Message_level::normal);

  // Given:
  //     private_1.hpp                   private.cpp
  //       ╱     ╲                         ╱     ╲
  //      ╱       ╲                 private_4.hpp ╲
  //   a.hpp  private_2.hpp              ╱         ╲
  //           ╱     ╲                  d.hpp       e.hpp
  //          ╱       ╲
  //       b.hpp  private_3.hpp
  //                 ╱
  //                ╱
  //             c.hpp
  //
  // Where: private_1.hpp is included on the command line
  auto fs = make_file_system();
  const auto cwd = fake_cwd();
  add_file(*fs, cwd / "a.hpp", "");
  add_file(*fs, cwd / "b.hpp", "");
  add_file(*fs, cwd / "c.hpp", "");
  add_file(*fs, cwd / "d.hpp", "");
  add_file(*fs, cwd / "e.hpp", "");
  add_file(*fs, cwd / "private_1.hpp", R"(
    #include "private_2.hpp"
    #include "a.hpp"
    )");
  add_file(*fs, cwd / "private_2.hpp", R"(
    #include "private_3.hpp"
    #include "b.hpp"
    )");
  add_file(*fs, cwd / "private_3.hpp", R"(
    #include "c.hpp"
    )");
  add_file(*fs, cwd / "private_4.hpp", R"(
    #include "d.hpp"
    )");
  add_file(*fs, cwd / "private.cpp", R"(
    #include "private_4.hpp"
    #include "e.hpp"
    )");
  target_model::Target_data target_data;
  target_data.interface_headers = {};
  target_data.sources = {cwd / "private.cpp",
                         cwd / "private_1.hpp",
                         cwd / "private_2.hpp",
                         cwd / "private_3.hpp",
                         cwd / "private_4.hpp"};

  scanner::Compile_command compile_commands{
    cwd,
    cwd / "private.cpp",
    {"clang", (cwd / "private.cpp").string(), "-include", (cwd / "private_1.hpp").string()}};

  // Expect:
  //   interface includes: e.hpp
  //   includes:           a.hpp, b.hpp, c.hpp, d.hpp
  scanner::Include_sets expected{
    .interface_includes = {},
    .includes = {{cwd / "a.hpp", {{"", 1}, {cwd / "private_1.hpp", 3}}},
                 {cwd / "b.hpp",
                  {{"", 1}, {cwd / "private_1.hpp", 2}, {cwd / "private_2.hpp", 3}}},
                 {cwd / "c.hpp",
                  {{"", 1},
                   {cwd / "private_1.hpp", 2},
                   {cwd / "private_2.hpp", 2},
                   {cwd / "private_3.hpp", 2}}},
                 {cwd / "d.hpp", {{cwd / "private.cpp", 2}, {cwd / "private_4.hpp", 2}}},
                 {cwd / "e.hpp", {{cwd / "private.cpp", 3}}}}};

  clang::tooling::dependencies::DependencyScanningFilesystemSharedCache dep_cache;
  auto output = scanner::scan_impl(fs, dep_cache, target_data, compile_commands);
  REQUIRE(output.has_value() == true);
  CHECK(expected == output->include_sets);
}

TEST_CASE("scanner: scan collects transitive includes from a command line interface header",
          "[scanner]")
{
  message::configure(message::Color_output::never, message::Message_level::normal);

  // Given:
  //     interface_1.hpp                   private.cpp
  //       ╱     ╲                           ╱     ╲
  //      ╱       ╲                 interface_4.hpp ╲
  //   a.hpp  interface_2.hpp              ╱         ╲
  //           ╱     ╲                  d.hpp       e.hpp
  //          ╱       ╲
  //       b.hpp  interface_3.hpp
  //                 ╱
  //                ╱
  //             c.hpp
  //
  // Where: interface_1.hpp is included on the command line
  auto fs = make_file_system();
  const auto cwd = fake_cwd();
  add_file(*fs, cwd / "a.hpp", "");
  add_file(*fs, cwd / "b.hpp", "");
  add_file(*fs, cwd / "c.hpp", "");
  add_file(*fs, cwd / "d.hpp", "");
  add_file(*fs, cwd / "e.hpp", "");
  add_file(*fs, cwd / "interface_1.hpp", R"(
    #include "interface_2.hpp"
    #include "a.hpp"
    )");
  add_file(*fs, cwd / "interface_2.hpp", R"(
    #include "interface_3.hpp"
    #include "b.hpp"
    )");
  add_file(*fs, cwd / "interface_3.hpp", R"(
    #include "c.hpp"
    )");
  add_file(*fs, cwd / "interface_4.hpp", R"(
    #include "d.hpp"
    )");
  add_file(*fs, cwd / "private.cpp", R"(
    #include "interface_4.hpp"
    #include "e.hpp"
    )");
  target_model::Target_data target_data;
  target_data.interface_headers = {cwd / "interface_1.hpp",
                                   cwd / "interface_2.hpp",
                                   cwd / "interface_3.hpp",
                                   cwd / "interface_4.hpp"};
  target_data.sources = {cwd / "private.cpp"};

  scanner::Compile_command compile_commands{cwd,
                                            cwd / "private.cpp",
                                            {"clang",
                                             (cwd / "private.cpp").string(),
                                             "-include",
                                             (cwd / "interface_1.hpp").string()}};

  // Expect:
  //   interface includes: e.hpp
  //   includes:           a.hpp, b.hpp, c.hpp, d.hpp
  scanner::Include_sets expected{
    .interface_includes = {{cwd / "a.hpp", {{cwd / "interface_1.hpp", 3}}},
                           {cwd / "b.hpp", {{cwd / "interface_2.hpp", 3}}},
                           {cwd / "c.hpp", {{cwd / "interface_3.hpp", 2}}},
                           {cwd / "d.hpp", {{cwd / "interface_4.hpp", 2}}}},
    .includes = {{cwd / "a.hpp", {{"", 1}, {cwd / "interface_1.hpp", 3}}},
                 {cwd / "b.hpp",
                  {{"", 1}, {cwd / "interface_1.hpp", 2}, {cwd / "interface_2.hpp", 3}}},
                 {cwd / "c.hpp",
                  {{"", 1},
                   {cwd / "interface_1.hpp", 2},
                   {cwd / "interface_2.hpp", 2},
                   {cwd / "interface_3.hpp", 2}}},
                 {cwd / "d.hpp", {{cwd / "private.cpp", 2}, {cwd / "interface_4.hpp", 2}}},
                 {cwd / "e.hpp", {{cwd / "private.cpp", 3}}}}};

  clang::tooling::dependencies::DependencyScanningFilesystemSharedCache dep_cache;
  auto output = scanner::scan_impl(fs, dep_cache, target_data, compile_commands);
  REQUIRE(output.has_value() == true);
  CHECK(expected == output->include_sets);
}

TEST_CASE("scanner: scan sees all files included on the command line", "[scanner]")
{
  message::configure(message::Color_output::never, message::Message_level::normal);

  // Given:
  //    a.hpp   c.hpp   e.hpp  private.cpp
  //      │       │       │        │
  //    b.hpp   d.hpp   f.hpp    g.hpp
  //
  // Where: a.hpp, c.hpp, and e.hpp are included on the command line
  auto fs = make_file_system();
  const auto cwd = fake_cwd();
  add_file(*fs, cwd / "a.hpp", R"(
    #include "b.hpp"
    )");
  add_file(*fs, cwd / "b.hpp", "");
  add_file(*fs, cwd / "c.hpp", R"(
    #include "d.hpp"
    )");
  add_file(*fs, cwd / "d.hpp", "");
  add_file(*fs, cwd / "e.hpp", R"(
    #include "f.hpp"
    )");
  add_file(*fs, cwd / "f.hpp", "");
  add_file(*fs, cwd / "g.hpp", "");
  add_file(*fs, cwd / "private.cpp", R"(
    #include "g.hpp"
    )");
  target_model::Target_data target_data;
  target_data.interface_headers = {};
  target_data.sources = {cwd / "private.cpp"};

  scanner::Compile_command compile_commands{cwd,
                                            cwd / "private.cpp",
                                            {"clang",
                                             (cwd / "private.cpp").string(),
                                             "-include",
                                             (cwd / "a.hpp").string(),
                                             "-include",
                                             (cwd / "c.hpp").string(),
                                             "-include",
                                             (cwd / "e.hpp").string()}};

  // Expect:
  //   interface includes:
  //   includes:           a.hpp, c.hpp, e.hpp, g.hpp
  scanner::Include_sets expected{.interface_includes = {},
                                 .includes = {{cwd / "a.hpp", {{"", 1}}},
                                              {cwd / "c.hpp", {{"", 2}}},
                                              {cwd / "e.hpp", {{"", 3}}},
                                              {cwd / "g.hpp", {{cwd / "private.cpp", 2}}}}};

  clang::tooling::dependencies::DependencyScanningFilesystemSharedCache dep_cache;
  auto output = scanner::scan_impl(fs, dep_cache, target_data, compile_commands);
  REQUIRE(output.has_value() == true);
  CHECK(expected == output->include_sets);
}

// NOLINTEND(cppcoreguidelines-avoid-magic-numbers)
