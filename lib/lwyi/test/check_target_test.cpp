// Copyright (c) 2025 Environmental Systems Research Institute, Inc.
// SPDX-License-Identifier: Apache-2.0

#include <lwyi/check_target.hpp>

#include <lwyi/config.hpp>
#include <lwyi/dependency_scope.hpp>
#include <lwyi/lwyi_error.hpp>
#include <scanner/scan.hpp>
#include <target_model/target.hpp>
#include <target_model/target_data.hpp>
#include <target_model/target_model.hpp>
#include <test_helper/test_helper.hpp>

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <flat_map>
#include <map>
#include <print>
#include <ranges>
#include <set>
#include <string_view>
#include <type_traits>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

// NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers)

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

std::string_view to_string(lwyi::Dependency_scope scope)
{
  switch (scope)
  {
    case lwyi::Dependency_scope::private_scope:
      return "PRIVATE";
    case lwyi::Dependency_scope::interface_scope:
      return "INTERFACE";
    case lwyi::Dependency_scope::public_scope:
      return "PUBLIC";
    case lwyi::Dependency_scope::none:
      break;
  }

  return "none";
}

void dump(const std::vector<lwyi::LWYI_error>& errors)
{
  for (const auto& error : errors)
  {
    std::visit(
      [](auto&& arg)
      {
        using T = std::decay_t<decltype(arg)>;
        if constexpr (std::is_same_v<T, lwyi::Header_mapping_error>)
        {
          std::print("header: {}\n", arg.header.string());
          std::print("targets:\n");
          for (const auto& target : arg.targets)
          {
            std::print("  {}\n", target.name);
          }
        }
        else if constexpr (std::is_same_v<T, lwyi::Dependency_error>)
        {
          std::print("target:         {}\n", arg.target.name);
          std::print("linked_scope:   {}\n", to_string(arg.linked_scope));
          std::print("included_scope: {}\n", to_string(arg.included_scope));

          for (const auto& include : arg.sample_includes)
          {
            std::print("  {}\n", include.path.string());
            for (const auto& source_line : std::ranges::reverse_view(include.include_chain))
            {
              std::print("    included from {}:{}\n",
                         source_line.source.string(),
                         source_line.line);
            }
          }
        }
        else
        {
          static_assert(false, "Unknown error type");
        }
      },
      error);
  }
}
} // namespace

TEST_CASE("lwyi: check_target", "[lwyi]")
{
  GIVEN("a target model with a target that depends on other targets in all the various ways")
  {
    // target_link_libraries(libq
    //                       PUBLIC liba
    //                       PRIVATE libb
    //                       INTERFACE libc)

    target_model::Target_data liba_target_data;
    liba_target_data.interface_headers = {"/liba/include/one.h", "/liba/include/two.h"};
    liba_target_data.sources = {"/liba/src/one.cpp", "/liba/src/two.cpp"};

    target_model::Target_data libb_target_data;
    libb_target_data.interface_headers = {"/libb/include/one.h", "/libb/include/two.h"};
    libb_target_data.sources = {"/libb/src/one.cpp", "/libb/src/two.cpp"};

    target_model::Target_data libc_target_data;
    libc_target_data.interface_headers = {"/libc/include/one.h", "/libc/include/two.h"};
    libc_target_data.sources = {"/libc/src/one.cpp", "/libc/src/two.cpp"};

    target_model::Target_data libd_target_data;
    libd_target_data.interface_headers = {"/libd/include/one.h", "/libd/include/two.h"};
    libd_target_data.sources = {"/libd/src/one.cpp", "/libd/src/two.cpp"};

    target_model::Target_data libq_target_data;
    libq_target_data.interface_headers = {"/libq/include/one.h", "/libq/include/two.h"};
    libq_target_data.sources = {"/libq/src/one.cpp", "/libq/src/two.cpp"};
    libq_target_data.interface_dependencies = {{"liba"}, {"libc"}};
    libq_target_data.dependencies = {{"liba"}, {"libb"}};

    std::map<target_model::Target, target_model::Target_data> target_to_target_data{
      {{"liba"}, liba_target_data},
      {{"libb"}, libb_target_data},
      {{"libc"}, libc_target_data},
      {{"libd"}, libd_target_data},
      {{"libq"}, libq_target_data}};
    target_model::Target_model target_model{std::move(target_to_target_data)};

    const target_model::Target target{"libq"};

    AND_GIVEN("correct intransitive includes")
    {
      scanner::Intransitive_includes intransitive_includes;
      intransitive_includes.interface_includes = {
        {"/liba/include/one.h", {{"/libq/include/one.h", 17U}}},
        {"/libc/include/one.h", {{"/libq/include/two.h", 42U}}}};
      intransitive_includes.includes = {{"/liba/include/one.h", {{"/libq/src/one.cpp", 12U}}},
                                        {"/libb/include/one.h", {{"/libq/src/two.cpp", 34U}}}};

      WHEN("check_target is called with a default config")
      {
        auto errors =
          lwyi::check_target({}, target_model, target, libq_target_data, intransitive_includes);

        THEN("no errors are returned")
        {
          CHECK(errors.empty());
          if (!errors.empty())
          {
            dump(errors);
          }
        }
      }
    }
    AND_GIVEN("intransitive includes that only include a PUBLIC dependency with PRIVATE scope")
    {
      scanner::Intransitive_includes intransitive_includes;
      intransitive_includes.interface_includes = {
        {"/libc/include/one.h", {{"/libq/include/two.h", 42U}}}};
      intransitive_includes.includes = {{"/liba/include/one.h", {{"/libq/src/one.cpp", 12U}}},
                                        {"/libb/include/one.h", {{"/libq/src/two.cpp", 34U}}}};

      WHEN("check_target is called with a default config")
      {
        auto errors =
          lwyi::check_target({}, target_model, target, libq_target_data, intransitive_includes);

        THEN("an error is produced")
        {
          REQUIRE(errors.size() == 1);
          REQUIRE(std::holds_alternative<lwyi::Dependency_error>(errors[0]));
          const auto error = std::get<lwyi::Dependency_error>(errors[0]);
          CHECK(error.target == target_model::Target{"liba"});
          CHECK(error.linked_scope == lwyi::Dependency_scope::public_scope);
          CHECK(error.included_scope == lwyi::Dependency_scope::private_scope);
        }
      }
      WHEN("check_target is called with a config that has an allow_links target list")
      {
        std::flat_map<target_model::Target, lwyi::Target_config> target_configs;
        auto& target_config = target_configs[target_model::Target{"libq"}];
        target_config.allow_links =
          lwyi::Allowance{std::set<target_model::Target>{target_model::Target{"liba"}}};
        lwyi::Config config{.targets = std::move(target_configs)};
        auto errors = lwyi::check_target(config,
                                         target_model,
                                         target,
                                         libq_target_data,
                                         intransitive_includes);

        THEN("no errors are returned")
        {
          CHECK(errors.empty());
          if (!errors.empty())
          {
            dump(errors);
          }
        }
      }
      WHEN("check_target is called with a config that has allow_links")
      {
        std::flat_map<target_model::Target, lwyi::Target_config> target_configs;
        auto& target_config = target_configs[target_model::Target{"libq"}];
        target_config.allow_links = lwyi::Allowance{true};
        lwyi::Config config{.targets = std::move(target_configs)};
        auto errors = lwyi::check_target(config,
                                         target_model,
                                         target,
                                         libq_target_data,
                                         intransitive_includes);

        THEN("no errors are returned")
        {
          CHECK(errors.empty());
          if (!errors.empty())
          {
            dump(errors);
          }
        }
      }
      WHEN("check_target is called with a config that has interface_allow_links")
      {
        std::flat_map<target_model::Target, lwyi::Target_config> target_configs;
        auto& target_config = target_configs[target_model::Target{"liba"}];
        target_config.interface_allow_links = true;
        lwyi::Config config{.targets = std::move(target_configs)};
        auto errors = lwyi::check_target(config,
                                         target_model,
                                         target,
                                         libq_target_data,
                                         intransitive_includes);

        THEN("no errors are returned")
        {
          CHECK(errors.empty());
          if (!errors.empty())
          {
            dump(errors);
          }
        }
      }
    }
    AND_GIVEN("intransitive includes that only include a PUBLIC dependency with INTERFACE scope")
    {
      scanner::Intransitive_includes intransitive_includes;
      intransitive_includes.interface_includes = {
        {"/liba/include/one.h", {{"/libq/include/one.h", 17U}}},
        {"/libc/include/one.h", {{"/libq/include/two.h", 42U}}}};
      intransitive_includes.includes = {
        {"/libb/include/one.h", {{"/libq/src/two.cpp", 34U}}}};

      WHEN("check_target is called with a default config")
      {
        auto errors =
          lwyi::check_target({}, target_model, target, libq_target_data, intransitive_includes);

        THEN("no errors are returned because this type of overlinking is allowed when in non-pedantic mode")
        {
          CHECK(errors.empty());
          if (!errors.empty())
          {
            dump(errors);
          }
        }
      }
      WHEN("check_target is called with a pedantic config")
      {
        auto errors = lwyi::check_target(lwyi::Config{.pedantic = true},
                                         target_model,
                                         target,
                                         libq_target_data,
                                         intransitive_includes);
        THEN("an error is produced")
        {
          REQUIRE(errors.size() == 1);
          REQUIRE(std::holds_alternative<lwyi::Dependency_error>(errors[0]));
          const auto error = std::get<lwyi::Dependency_error>(errors[0]);
          CHECK(error.linked_scope == lwyi::Dependency_scope::public_scope);
          CHECK(error.included_scope == lwyi::Dependency_scope::interface_scope);
        }
      }
      WHEN("check_target is called with a config that has an allow_links target list")
      {
        std::flat_map<target_model::Target, lwyi::Target_config> target_configs;
        auto& target_config = target_configs[target_model::Target{"libq"}];
        target_config.allow_links =
          lwyi::Allowance{std::set<target_model::Target>{target_model::Target{"liba"}}};
        lwyi::Config config{.targets = std::move(target_configs)};
        auto errors = lwyi::check_target(config,
                                         target_model,
                                         target,
                                         libq_target_data,
                                         intransitive_includes);

        THEN("no errors are returned")
        {
          CHECK(errors.empty());
          if (!errors.empty())
          {
            dump(errors);
          }
        }
      }
      WHEN("check_target is called with a config that has allow_links")
      {
        std::flat_map<target_model::Target, lwyi::Target_config> target_configs;
        auto& target_config = target_configs[target_model::Target{"libq"}];
        target_config.allow_links = lwyi::Allowance{true};
        lwyi::Config config{.targets = std::move(target_configs)};
        auto errors = lwyi::check_target(config,
                                         target_model,
                                         target,
                                         libq_target_data,
                                         intransitive_includes);

        THEN("no errors are returned")
        {
          CHECK(errors.empty());
          if (!errors.empty())
          {
            dump(errors);
          }
        }
      }
      WHEN("check_target is called with a config that has interface_allow_links")
      {
        std::flat_map<target_model::Target, lwyi::Target_config> target_configs;
        auto& target_config = target_configs[target_model::Target{"liba"}];
        target_config.interface_allow_links = true;
        lwyi::Config config{.targets = std::move(target_configs)};
        auto errors = lwyi::check_target(config,
                                         target_model,
                                         target,
                                         libq_target_data,
                                         intransitive_includes);

        THEN("no errors are returned")
        {
          CHECK(errors.empty());
          if (!errors.empty())
          {
            dump(errors);
          }
        }
      }
    }
    AND_GIVEN("intransitive includes that include a PRIVATE dependency with PUBLIC scope")
    {
      scanner::Intransitive_includes intransitive_includes;
      intransitive_includes.interface_includes = {
        {"/liba/include/one.h", {{"/libq/include/one.h", 17U}}},
        {"/libb/include/one.h", {{"/libq/include/two.h", 40U}}},
        {"/libc/include/one.h", {{"/libq/include/two.h", 42U}}}};
      intransitive_includes.includes = {{"/liba/include/one.h", {{"/libq/src/one.cpp", 12U}}},
                                        {"/libb/include/one.h", {{"/libq/src/two.cpp", 34U}}}};

      WHEN("check_target is called with a default config")
      {
        auto errors =
          lwyi::check_target({}, target_model, target, libq_target_data, intransitive_includes);
        THEN("an error is produced")
        {
          REQUIRE(errors.size() == 1);
          REQUIRE(std::holds_alternative<lwyi::Dependency_error>(errors[0]));
          const auto error = std::get<lwyi::Dependency_error>(errors[0]);
          CHECK(error.linked_scope == lwyi::Dependency_scope::private_scope);
          CHECK(error.included_scope == lwyi::Dependency_scope::public_scope);
        }
      }
      WHEN("check_target is called with a config that has an allow_includes target list")
      {
        std::flat_map<target_model::Target, lwyi::Target_config> target_configs;
        auto& target_config = target_configs[target_model::Target{"libq"}];
        target_config.allow_includes =
          lwyi::Allowance{std::set<target_model::Target>{target_model::Target{"libb"}}};
        lwyi::Config config{.targets = std::move(target_configs)};
        auto errors = lwyi::check_target(config,
                                         target_model,
                                         target,
                                         libq_target_data,
                                         intransitive_includes);

        THEN("no errors are returned")
        {
          CHECK(errors.empty());
          if (!errors.empty())
          {
            dump(errors);
          }
        }
      }
      WHEN("check_target is called with a config that has allow_includes")
      {
        std::flat_map<target_model::Target, lwyi::Target_config> target_configs;
        auto& target_config = target_configs[target_model::Target{"libq"}];
        target_config.allow_includes = lwyi::Allowance{true};
        lwyi::Config config{.targets = std::move(target_configs)};
        auto errors = lwyi::check_target(config,
                                         target_model,
                                         target,
                                         libq_target_data,
                                         intransitive_includes);

        THEN("no errors are returned")
        {
          CHECK(errors.empty());
          if (!errors.empty())
          {
            dump(errors);
          }
        }
      }
      WHEN("check_target is called with a config that has interface_allow_includes")
      {
        std::flat_map<target_model::Target, lwyi::Target_config> target_configs;
        auto& target_config = target_configs[target_model::Target{"libb"}];
        target_config.interface_allow_includes = true;
        lwyi::Config config{.targets = std::move(target_configs)};
        auto errors = lwyi::check_target(config,
                                         target_model,
                                         target,
                                         libq_target_data,
                                         intransitive_includes);

        THEN("no errors are returned")
        {
          CHECK(errors.empty());
          if (!errors.empty())
          {
            dump(errors);
          }
        }
      }
    }
    AND_GIVEN("intransitive includes that include a PRIVATE dependency with INTERFACE scope")
    {
      scanner::Intransitive_includes intransitive_includes;
      intransitive_includes.interface_includes = {
        {"/liba/include/one.h", {{"/libq/include/one.h", 17U}}},
        {"/libb/include/one.h", {{"/libq/include/two.h", 40U}}},
        {"/libc/include/one.h", {{"/libq/include/two.h", 42U}}}};
      intransitive_includes.includes = {
        {"/liba/include/one.h", {{"/libq/src/one.cpp", 12U}}}};

      WHEN("check_target is called with a default config")
      {
        auto errors =
          lwyi::check_target({}, target_model, target, libq_target_data, intransitive_includes);
        THEN("an error is produced")
        {
          REQUIRE(errors.size() == 1);
          REQUIRE(std::holds_alternative<lwyi::Dependency_error>(errors[0]));
          const auto error = std::get<lwyi::Dependency_error>(errors[0]);
          CHECK(error.linked_scope == lwyi::Dependency_scope::private_scope);
          CHECK(error.included_scope == lwyi::Dependency_scope::interface_scope);
        }
      }
      WHEN("check_target is called with a config that has allow_links and allow_includes target lists")
      {
        std::flat_map<target_model::Target, lwyi::Target_config> target_configs;
        auto& target_config = target_configs[target_model::Target{"libq"}];
        target_config.allow_links =
          lwyi::Allowance{std::set<target_model::Target>{target_model::Target{"libb"}}};
        target_config.allow_includes =
          lwyi::Allowance{std::set<target_model::Target>{target_model::Target{"libb"}}};
        lwyi::Config config{.targets = std::move(target_configs)};
        auto errors = lwyi::check_target(config,
                                         target_model,
                                         target,
                                         libq_target_data,
                                         intransitive_includes);

        THEN("no errors are returned")
        {
          CHECK(errors.empty());
          if (!errors.empty())
          {
            dump(errors);
          }
        }
      }
      WHEN("check_target is called with a config that has allow_links and allow_includes")
      {
        std::flat_map<target_model::Target, lwyi::Target_config> target_configs;
        auto& target_config = target_configs[target_model::Target{"libq"}];
        target_config.allow_links = lwyi::Allowance{true};
        target_config.allow_includes = lwyi::Allowance{true};
        lwyi::Config config{.targets = std::move(target_configs)};
        auto errors = lwyi::check_target(config,
                                         target_model,
                                         target,
                                         libq_target_data,
                                         intransitive_includes);

        THEN("no errors are returned")
        {
          CHECK(errors.empty());
          if (!errors.empty())
          {
            dump(errors);
          }
        }
      }
      WHEN("check_target is called with a config that has interface_allow_links and interface_allow_includes")
      {
        std::flat_map<target_model::Target, lwyi::Target_config> target_configs;
        auto& target_config = target_configs[target_model::Target{"libb"}];
        target_config.interface_allow_links = true;
        target_config.interface_allow_includes = true;
        lwyi::Config config{.targets = std::move(target_configs)};
        auto errors = lwyi::check_target(config,
                                         target_model,
                                         target,
                                         libq_target_data,
                                         intransitive_includes);

        THEN("no errors are returned")
        {
          CHECK(errors.empty());
          if (!errors.empty())
          {
            dump(errors);
          }
        }
      }
    }
    AND_GIVEN("intransitive includes that include an INTERFACE dependency with PUBLIC scope")
    {
      scanner::Intransitive_includes intransitive_includes;
      intransitive_includes.interface_includes = {
        {"/liba/include/one.h", {{"/libq/include/one.h", 17U}}},
        {"/libc/include/one.h", {{"/libq/include/two.h", 42U}}}};
      intransitive_includes.includes = {
        {"/liba/include/one.h", {{"/libq/src/one.cpp", 12U}}},
        {"/libb/include/one.h", {{"/libq/src/two.cpp", 34U}}},
        {"/libc/include/one.h", {{"/libq/src/one.cpp", 13U}}}};

      WHEN("check_target is called with a default config")
      {
        auto errors =
          lwyi::check_target({}, target_model, target, libq_target_data, intransitive_includes);
        THEN("an error is produced")
        {
          REQUIRE(errors.size() == 1);
          REQUIRE(std::holds_alternative<lwyi::Dependency_error>(errors[0]));
          const auto error = std::get<lwyi::Dependency_error>(errors[0]);
          CHECK(error.linked_scope == lwyi::Dependency_scope::interface_scope);
          CHECK(error.included_scope == lwyi::Dependency_scope::public_scope);
        }
      }
      WHEN("check_target is called with a config that has an allow_includes target list")
      {
        std::flat_map<target_model::Target, lwyi::Target_config> target_configs;
        auto& target_config = target_configs[target_model::Target{"libq"}];
        target_config.allow_includes =
          lwyi::Allowance{std::set<target_model::Target>{target_model::Target{"libc"}}};
        lwyi::Config config{.targets = std::move(target_configs)};
        auto errors = lwyi::check_target(config,
                                         target_model,
                                         target,
                                         libq_target_data,
                                         intransitive_includes);

        THEN("no errors are returned")
        {
          CHECK(errors.empty());
          if (!errors.empty())
          {
            dump(errors);
          }
        }
      }
      WHEN("check_target is called with a config that has allow_includes")
      {
        std::flat_map<target_model::Target, lwyi::Target_config> target_configs;
        auto& target_config = target_configs[target_model::Target{"libq"}];
        target_config.allow_includes = lwyi::Allowance{true};
        lwyi::Config config{.targets = std::move(target_configs)};
        auto errors = lwyi::check_target(config,
                                         target_model,
                                         target,
                                         libq_target_data,
                                         intransitive_includes);

        THEN("no errors are returned")
        {
          CHECK(errors.empty());
          if (!errors.empty())
          {
            dump(errors);
          }
        }
      }
      WHEN("check_target is called with a config that has interface_allow_links")
      {
        std::flat_map<target_model::Target, lwyi::Target_config> target_configs;
        auto& target_config = target_configs[target_model::Target{"libc"}];
        target_config.interface_allow_includes = true;
        lwyi::Config config{.targets = std::move(target_configs)};
        auto errors = lwyi::check_target(config,
                                         target_model,
                                         target,
                                         libq_target_data,
                                         intransitive_includes);

        THEN("no errors are returned")
        {
          CHECK(errors.empty());
          if (!errors.empty())
          {
            dump(errors);
          }
        }
      }
    }
    AND_GIVEN("intransitive includes that include an INTERFACE dependency with PRIVATE scope")
    {
      scanner::Intransitive_includes intransitive_includes;
      intransitive_includes.interface_includes = {
        {"/liba/include/one.h", {{"/libq/include/one.h", 17U}}}};
      intransitive_includes.includes = {
        {"/liba/include/one.h", {{"/libq/src/one.cpp", 12U}}},
        {"/libb/include/one.h", {{"/libq/src/two.cpp", 34U}}},
        {"/libc/include/one.h", {{"/libq/src/one.cpp", 13U}}}};

      WHEN("check_target is called with a default config")
      {
        auto errors =
          lwyi::check_target({}, target_model, target, libq_target_data, intransitive_includes);
        THEN("an error is produced")
        {
          REQUIRE(errors.size() == 1);
          REQUIRE(std::holds_alternative<lwyi::Dependency_error>(errors[0]));
          const auto error = std::get<lwyi::Dependency_error>(errors[0]);
          CHECK(error.linked_scope == lwyi::Dependency_scope::interface_scope);
          CHECK(error.included_scope == lwyi::Dependency_scope::private_scope);
        }
      }
      WHEN("check_target is called with a config that has allow_links and allow_includes target lists")
      {
        std::flat_map<target_model::Target, lwyi::Target_config> target_configs;
        auto& target_config = target_configs[target_model::Target{"libq"}];
        target_config.allow_links =
          lwyi::Allowance{std::set<target_model::Target>{target_model::Target{"libc"}}};
        target_config.allow_includes =
          lwyi::Allowance{std::set<target_model::Target>{target_model::Target{"libc"}}};
        lwyi::Config config{.targets = std::move(target_configs)};
        auto errors = lwyi::check_target(config,
                                         target_model,
                                         target,
                                         libq_target_data,
                                         intransitive_includes);

        THEN("no errors are returned")
        {
          CHECK(errors.empty());
          if (!errors.empty())
          {
            dump(errors);
          }
        }
      }
      WHEN("check_target is called with a config that has allow_links and allow_includes")
      {
        std::flat_map<target_model::Target, lwyi::Target_config> target_configs;
        auto& target_config = target_configs[target_model::Target{"libq"}];
        target_config.allow_links = lwyi::Allowance{true};
        target_config.allow_includes = lwyi::Allowance{true};
        lwyi::Config config{.targets = std::move(target_configs)};
        auto errors = lwyi::check_target(config,
                                         target_model,
                                         target,
                                         libq_target_data,
                                         intransitive_includes);

        THEN("no errors are returned")
        {
          CHECK(errors.empty());
          if (!errors.empty())
          {
            dump(errors);
          }
        }
      }
      WHEN("check_target is called with a config that has interface_allow_links and interface_allow_includes")
      {
        std::flat_map<target_model::Target, lwyi::Target_config> target_configs;
        auto& target_config = target_configs[target_model::Target{"libc"}];
        target_config.interface_allow_links = true;
        target_config.interface_allow_includes = true;
        lwyi::Config config{.targets = std::move(target_configs)};
        auto errors = lwyi::check_target(config,
                                         target_model,
                                         target,
                                         libq_target_data,
                                         intransitive_includes);

        THEN("no errors are returned")
        {
          CHECK(errors.empty());
          if (!errors.empty())
          {
            dump(errors);
          }
        }
      }
    }
    AND_GIVEN("intransitive includes that include a non-dependency with PRIVATE scope")
    {
      scanner::Intransitive_includes intransitive_includes;
      intransitive_includes.interface_includes = {
        {"/liba/include/one.h", {{"/libq/include/one.h", 17U}}},
        {"/libc/include/one.h", {{"/libq/include/two.h", 42U}}}};
      intransitive_includes.includes = {
        {"/liba/include/one.h", {{"/libq/src/one.cpp", 12U}}},
        {"/libb/include/one.h", {{"/libq/src/two.cpp", 34U}}},
        {"/libd/include/one.h", {{"/libd/src/two.cpp", 34U}}}};

      WHEN("check_target is called with a default config")
      {
        auto errors =
          lwyi::check_target({}, target_model, target, libq_target_data, intransitive_includes);
        THEN("an error is produced")
        {
          REQUIRE(errors.size() == 1);
          REQUIRE(std::holds_alternative<lwyi::Dependency_error>(errors[0]));
          const auto error = std::get<lwyi::Dependency_error>(errors[0]);
          CHECK(error.linked_scope == lwyi::Dependency_scope::none);
          CHECK(error.included_scope == lwyi::Dependency_scope::private_scope);
        }
      }
      WHEN("check_target is called with a config that has an allow_includes target list")
      {
        std::flat_map<target_model::Target, lwyi::Target_config> target_configs;
        auto& target_config = target_configs[target_model::Target{"libq"}];
        target_config.allow_includes =
          lwyi::Allowance{std::set<target_model::Target>{target_model::Target{"libd"}}};
        lwyi::Config config{.targets = std::move(target_configs)};
        auto errors = lwyi::check_target(config,
                                         target_model,
                                         target,
                                         libq_target_data,
                                         intransitive_includes);

        THEN("no errors are returned")
        {
          CHECK(errors.empty());
          if (!errors.empty())
          {
            dump(errors);
          }
        }
      }
      WHEN("check_target is called with a config that has allow_includes")
      {
        std::flat_map<target_model::Target, lwyi::Target_config> target_configs;
        auto& target_config = target_configs[target_model::Target{"libq"}];
        target_config.allow_includes = lwyi::Allowance{true};
        lwyi::Config config{.targets = std::move(target_configs)};
        auto errors = lwyi::check_target(config,
                                         target_model,
                                         target,
                                         libq_target_data,
                                         intransitive_includes);

        THEN("no errors are returned")
        {
          CHECK(errors.empty());
          if (!errors.empty())
          {
            dump(errors);
          }
        }
      }
      WHEN("check_target is called with a config that has interface_allow_includes")
      {
        std::flat_map<target_model::Target, lwyi::Target_config> target_configs;
        auto& target_config = target_configs[target_model::Target{"libd"}];
        target_config.interface_allow_includes = true;
        lwyi::Config config{.targets = std::move(target_configs)};
        auto errors = lwyi::check_target(config,
                                         target_model,
                                         target,
                                         libq_target_data,
                                         intransitive_includes);

        THEN("no errors are returned")
        {
          CHECK(errors.empty());
          if (!errors.empty())
          {
            dump(errors);
          }
        }
      }
    }
    AND_GIVEN("intransitive includes that include a non-dependency with INTERFACE scope")
    {
      scanner::Intransitive_includes intransitive_includes;
      intransitive_includes.interface_includes = {
        {"/liba/include/one.h", {{"/libq/include/one.h", 17U}}},
        {"/libc/include/one.h", {{"/libq/include/two.h", 42U}}},
        {"/libd/include/one.h", {{"/libq/include/one.h", 4U}}}};
      intransitive_includes.includes = {{"/liba/include/one.h", {{"/libq/src/one.cpp", 12U}}},
                                        {"/libb/include/one.h", {{"/libq/src/two.cpp", 34U}}}};

      WHEN("check_target is called with a default config")
      {
        auto errors =
          lwyi::check_target({}, target_model, target, libq_target_data, intransitive_includes);
        THEN("an error is produced")
        {
          REQUIRE(errors.size() == 1);
          REQUIRE(std::holds_alternative<lwyi::Dependency_error>(errors[0]));
          const auto error = std::get<lwyi::Dependency_error>(errors[0]);
          CHECK(error.linked_scope == lwyi::Dependency_scope::none);
          CHECK(error.included_scope == lwyi::Dependency_scope::interface_scope);
        }
      }
      WHEN("check_target is called with a config that has an allow_includes target list")
      {
        std::flat_map<target_model::Target, lwyi::Target_config> target_configs;
        auto& target_config = target_configs[target_model::Target{"libq"}];
        target_config.allow_includes =
          lwyi::Allowance{std::set<target_model::Target>{target_model::Target{"libd"}}};
        lwyi::Config config{.targets = std::move(target_configs)};
        auto errors = lwyi::check_target(config,
                                         target_model,
                                         target,
                                         libq_target_data,
                                         intransitive_includes);

        THEN("no errors are returned")
        {
          CHECK(errors.empty());
          if (!errors.empty())
          {
            dump(errors);
          }
        }
      }
      WHEN("check_target is called with a config that has allow_includes")
      {
        std::flat_map<target_model::Target, lwyi::Target_config> target_configs;
        auto& target_config = target_configs[target_model::Target{"libq"}];
        target_config.allow_includes = lwyi::Allowance{true};
        lwyi::Config config{.targets = std::move(target_configs)};
        auto errors = lwyi::check_target(config,
                                         target_model,
                                         target,
                                         libq_target_data,
                                         intransitive_includes);

        THEN("no errors are returned")
        {
          CHECK(errors.empty());
          if (!errors.empty())
          {
            dump(errors);
          }
        }
      }
      WHEN("check_target is called with a config that has interface_allow_includes")
      {
        std::flat_map<target_model::Target, lwyi::Target_config> target_configs;
        auto& target_config = target_configs[target_model::Target{"libd"}];
        target_config.interface_allow_includes = true;
        lwyi::Config config{.targets = std::move(target_configs)};
        auto errors = lwyi::check_target(config,
                                         target_model,
                                         target,
                                         libq_target_data,
                                         intransitive_includes);

        THEN("no errors are returned")
        {
          CHECK(errors.empty());
          if (!errors.empty())
          {
            dump(errors);
          }
        }
      }
    }
    AND_GIVEN("intransitive includes that include a non-dependency with PUBLIC scope")
    {
      scanner::Intransitive_includes intransitive_includes;
      intransitive_includes.interface_includes = {
        {"/liba/include/one.h", {{"/libq/include/one.h", 17U}}},
        {"/libc/include/one.h", {{"/libq/include/two.h", 42U}}},
        {"/libd/include/one.h", {{"/libq/include/one.h", 4U}}}};
      intransitive_includes.includes = {
        {"/liba/include/one.h", {{"/libq/src/one.cpp", 12U}}},
        {"/libb/include/one.h", {{"/libq/src/two.cpp", 34U}}},
        {"/libd/include/one.h", {{"/libd/src/two.cpp", 34U}}}};

      WHEN("check_target is called with a default config")
      {
        auto errors =
          lwyi::check_target({}, target_model, target, libq_target_data, intransitive_includes);
        THEN("an error is produced")
        {
          REQUIRE(errors.size() == 1);
          REQUIRE(std::holds_alternative<lwyi::Dependency_error>(errors[0]));
          const auto error = std::get<lwyi::Dependency_error>(errors[0]);
          CHECK(error.linked_scope == lwyi::Dependency_scope::none);
          CHECK(error.included_scope == lwyi::Dependency_scope::public_scope);
        }
      }
      WHEN("check_target is called with a config that has an allow_includes target list")
      {
        std::flat_map<target_model::Target, lwyi::Target_config> target_configs;
        auto& target_config = target_configs[target_model::Target{"libq"}];
        target_config.allow_includes =
          lwyi::Allowance{std::set<target_model::Target>{target_model::Target{"libd"}}};
        lwyi::Config config{.targets = std::move(target_configs)};
        auto errors = lwyi::check_target(config,
                                         target_model,
                                         target,
                                         libq_target_data,
                                         intransitive_includes);

        THEN("no errors are returned")
        {
          CHECK(errors.empty());
          if (!errors.empty())
          {
            dump(errors);
          }
        }
      }
      WHEN("check_target is called with a config that has allow_includes")
      {
        std::flat_map<target_model::Target, lwyi::Target_config> target_configs;
        auto& target_config = target_configs[target_model::Target{"libq"}];
        target_config.allow_includes = lwyi::Allowance{true};
        lwyi::Config config{.targets = std::move(target_configs)};
        auto errors = lwyi::check_target(config,
                                         target_model,
                                         target,
                                         libq_target_data,
                                         intransitive_includes);

        THEN("no errors are returned")
        {
          CHECK(errors.empty());
          if (!errors.empty())
          {
            dump(errors);
          }
        }
      }
      WHEN("check_target is called with a config that has interface_allow_includes")
      {
        std::flat_map<target_model::Target, lwyi::Target_config> target_configs;
        auto& target_config = target_configs[target_model::Target{"libd"}];
        target_config.interface_allow_includes = true;
        lwyi::Config config{.targets = std::move(target_configs)};
        auto errors = lwyi::check_target(config,
                                         target_model,
                                         target,
                                         libq_target_data,
                                         intransitive_includes);

        THEN("no errors are returned")
        {
          CHECK(errors.empty());
          if (!errors.empty())
          {
            dump(errors);
          }
        }
      }
    }
  }
}

TEST_CASE("lwyi: header target mapping error", "[lwyi]")
{
  // GIVEN: a target model where multiple targets have the same interface include directory
  std::map<target_model::Target, target_model::Target_data> target_to_target_data;

  auto& liba_target_data = target_to_target_data[{"liba"}];
  liba_target_data.interface_headers = {root() / "some/include/liba/a1.hpp",
                                        root() / "some/include/liba/a2.hpp"};
  liba_target_data.interface_include_directories = {root() / "some/include"};

  auto& libb_target_data = target_to_target_data[{"libb"}];
  libb_target_data.interface_headers = {};
  libb_target_data.interface_include_directories = {root() / "some/include"};
  libb_target_data.interface_include_prefixes = {"libb"};

  auto& libc_target_data = target_to_target_data[{"libc"}];
  libc_target_data.interface_headers = {};
  libc_target_data.interface_include_directories = {root() / "some/include",
                                                    root() / "some/include/libc"};
  libc_target_data.interface_include_prefixes = {};

  auto& libd_target_data = target_to_target_data[{"libd"}];
  libd_target_data.interface_headers = {};
  libd_target_data.interface_include_directories = {root() / "some/include"};
  libd_target_data.interface_include_prefixes = {};

  auto& libq_target_data = target_to_target_data[{"libq"}];
  libq_target_data.interface_headers = {root() / "libq/include/q.hpp"};
  libq_target_data.sources = {root() / "libq/src/q.cpp"};

  SECTION("Ambiguous private include")
  {
    libq_target_data.dependencies = {{"libc"}, {"libd"}};
    target_model::Target_model target_model(target_to_target_data);

    // AND GIVEN: intransitive includes
    scanner::Intransitive_includes intransitive_includes;
    intransitive_includes.interface_includes = {};
    intransitive_includes.includes = {
      {root() / "some/include/other.hpp", {{root() / "libq/src/q.cpp", 17U}}}};

    // WHEN: check_target is called
    const target_model::Target target{"libq"};
    const auto target_data = target_model.get_target_data(target);
    REQUIRE(target_data.has_value());
    auto errors =
      lwyi::check_target({},
                         target_model,
                         target,
                         target_data->get(), // NOLINT(bugprone-unchecked-optional-access)
                         intransitive_includes);

    CHECK(!errors.empty());
  }
  SECTION("Ambiguous interface include")
  {
    libq_target_data.interface_dependencies = {{"libc"}, {"libd"}};
    target_model::Target_model target_model(target_to_target_data);

    // AND GIVEN: intransitive includes
    scanner::Intransitive_includes intransitive_includes;
    intransitive_includes.interface_includes = {
      {root() / "some/include/other.hpp",
       {{root() / "libq/src/q.cpp", 17U}, {root() / "libq/include/q.hpp", 42U}}}};
    intransitive_includes.includes = {};

    // WHEN: check_target is called
    const target_model::Target target{"libq"};
    const auto target_data = target_model.get_target_data(target);
    REQUIRE(target_data.has_value());
    auto errors =
      lwyi::check_target({},
                         target_model,
                         target,
                         target_data->get(), // NOLINT(bugprone-unchecked-optional-access)
                         intransitive_includes);

    CHECK(!errors.empty());
  }
}
// NOLINTEND(cppcoreguidelines-avoid-magic-numbers)
