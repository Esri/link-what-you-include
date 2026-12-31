// Copyright (c) 2025 Environmental Systems Research Institute, Inc.
// SPDX-License-Identifier: Apache-2.0

#include <lwyi/check_target.hpp>

#include <lwyi/config.hpp>
#include <lwyi/dependency_scope.hpp>
#include <scanner/include.hpp>
#include <scanner/scan.hpp>
#include <target_model/target.hpp>
#include <target_model/target_data.hpp>
#include <target_model/target_model.hpp>
#include <test_helper/test_helper.hpp>

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <flat_map>
#include <format>
#include <initializer_list>
#include <map>
#include <print>
#include <ranges>
#include <set>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>

namespace
{
void dump(const std::vector<lwyi::LWYI_error>& errors)
{
  auto to_string = [](lwyi::Dependency_scope scope) -> std::string_view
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
  };

  for (const auto& error : errors)
  {
    std::print("target:         {}\n", error.target.name);
    std::print("linked_scope:   {}\n", to_string(error.linked_scope));
    std::print("included_scope: {}\n", to_string(error.included_scope));

    for (const auto& include : error.sample_includes)
    {
      std::print("  {}\n", include.path.string());
      for (const auto& source_line : std::ranges::reverse_view(include.include_chain))
      {
        std::print("    included from {}:{}\n", source_line.source.string(), source_line.line);
      }
    }
  }
}
} // namespace

TEST_CASE("lwyi: check_target", "[lwyi]")
{
  // NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers)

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
          CHECK(errors[0].target == target_model::Target{"liba"});
          CHECK(errors[0].linked_scope == lwyi::Dependency_scope::public_scope);
          CHECK(errors[0].included_scope == lwyi::Dependency_scope::private_scope);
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
          CHECK(errors[0].linked_scope == lwyi::Dependency_scope::public_scope);
          CHECK(errors[0].included_scope == lwyi::Dependency_scope::interface_scope);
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
          CHECK(errors[0].linked_scope == lwyi::Dependency_scope::private_scope);
          CHECK(errors[0].included_scope == lwyi::Dependency_scope::public_scope);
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
          CHECK(errors[0].linked_scope == lwyi::Dependency_scope::private_scope);
          CHECK(errors[0].included_scope == lwyi::Dependency_scope::interface_scope);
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
          CHECK(errors[0].linked_scope == lwyi::Dependency_scope::interface_scope);
          CHECK(errors[0].included_scope == lwyi::Dependency_scope::public_scope);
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
          CHECK(errors[0].linked_scope == lwyi::Dependency_scope::interface_scope);
          CHECK(errors[0].included_scope == lwyi::Dependency_scope::private_scope);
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
          CHECK(errors[0].linked_scope == lwyi::Dependency_scope::none);
          CHECK(errors[0].included_scope == lwyi::Dependency_scope::private_scope);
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
          CHECK(errors[0].linked_scope == lwyi::Dependency_scope::none);
          CHECK(errors[0].included_scope == lwyi::Dependency_scope::interface_scope);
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
          CHECK(errors[0].linked_scope == lwyi::Dependency_scope::none);
          CHECK(errors[0].included_scope == lwyi::Dependency_scope::public_scope);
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

  // NOLINTEND(cppcoreguidelines-avoid-magic-numbers)
}

TEST_CASE("lwyi: check_target with follow_forwarding_targets", "[lwyi]")
{
  // NOLINTBEGIN(cppcoreguidelines-avoid-magic-numbers)

  // Each library has a target that owns its headers. `wrapper` is a target
  // without content that links one of them, and `group` is a target without
  // content that links several, one of them through `wrapper`.
  //   app      PRIVATE-> group
  //   group    PUBLIC -> wrapper, libb
  //   wrapper  PUBLIC -> liba
  //   libc             (not reachable from app)

  auto content_target = [](std::string_view name)
  {
    target_model::Target_data data;
    data.interface_headers = {std::format("/{}/include/{}.h", name, name)};
    data.sources = {std::format("/{}/src/{}.cpp", name, name)};
    return data;
  };
  auto forwarding_target = [](std::initializer_list<target_model::Target> deps)
  {
    target_model::Target_data data;
    data.interface_dependencies = deps;
    data.dependencies = deps;
    return data;
  };

  const target_model::Target app{"app"};
  const target_model::Target group{"group"};
  const target_model::Target liba{"liba"};
  const target_model::Target libb{"libb"};
  const target_model::Target libc{"libc"};

  target_model::Target_data app_data;
  app_data.sources = {"/app/src/app.cpp"};
  app_data.interface_headers = {"/app/include/app.h"};
  app_data.dependencies = {group};
  app_data.dependency_locations = {{group, {"/app/CMakeLists.txt", 7U}}};

  std::map<target_model::Target, target_model::Target_data> targets{
    {app, app_data},
    {group, forwarding_target({{"wrapper"}, libb})},
    {{"wrapper"}, forwarding_target({liba})},
    {liba, content_target("liba")},
    {libb, content_target("libb")},
    {libc, content_target("libc")}};
  const target_model::Target_model model{std::move(targets)};

  const lwyi::Config enabled{.follow_forwarding_targets = true};

  const scanner::Include liba_include{"/liba/include/liba.h", {{"/app/src/app.cpp", 3U}}};
  const scanner::Include libb_include{"/libb/include/libb.h", {{"/app/include/app.h", 5U}}};
  const scanner::Include libc_include{"/libc/include/libc.h", {{"/app/src/app.cpp", 4U}}};

  SECTION("forwarding targets are recognized")
  {
    CHECK(target_model::is_forwarding_target(model.get_target_data(group)->get()));
    CHECK_FALSE(target_model::is_forwarding_target(model.get_target_data(libb)->get()));
    CHECK_FALSE(target_model::is_forwarding_target(app_data));

    // A wrapper around an OBJECT library lists that library's objects as
    // sources without compiling them.
    auto object_wrapper = forwarding_target({liba});
    object_wrapper.sources = {"/build/liba.dir/a.cpp.o"};
    object_wrapper.object_sources = object_wrapper.sources;
    CHECK(target_model::is_forwarding_target(object_wrapper));
    object_wrapper.sources.insert("/wrapper/src/extra.cpp");
    CHECK_FALSE(target_model::is_forwarding_target(object_wrapper));
  }

  SECTION("without the option, an include of a nested forwarded target reports both sides")
  {
    scanner::Intransitive_includes includes;
    includes.includes = {liba_include};
    auto errors = lwyi::check_target({}, model, app, app_data, includes);
    CHECK(errors.size() == 2);
  }

  SECTION("using one target forwarded by a nested forwarding target is enough")
  {
    scanner::Intransitive_includes includes;
    includes.includes = {liba_include};
    auto errors = lwyi::check_target(enabled, model, app, app_data, includes);
    CHECK(errors.empty());
    if (!errors.empty())
    {
      dump(errors);
    }
  }

  SECTION("a forwarding target with no forwarded target included is reported once")
  {
    const scanner::Intransitive_includes includes;
    auto errors = lwyi::check_target(enabled, model, app, app_data, includes);
    REQUIRE(errors.size() == 1);
    CHECK(errors[0].target == group);
    CHECK(errors[0].linked_scope == lwyi::Dependency_scope::private_scope);
    CHECK(errors[0].included_scope == lwyi::Dependency_scope::none);
    REQUIRE(errors[0].linked_location.has_value());
    CHECK(errors[0].linked_location->line == 7U);
  }

  SECTION("a target not reachable through a forwarding target is still missing")
  {
    scanner::Intransitive_includes includes;
    includes.includes = {liba_include, libc_include};
    auto errors = lwyi::check_target(enabled, model, app, app_data, includes);
    REQUIRE(errors.size() == 1);
    CHECK(errors[0].target == libc);
    CHECK(errors[0].linked_scope == lwyi::Dependency_scope::none);
  }

  SECTION("a scope mismatch is reported once, against the forwarding target")
  {
    scanner::Intransitive_includes includes;
    includes.interface_includes = {libb_include};
    auto errors = lwyi::check_target(enabled, model, app, app_data, includes);
    REQUIRE(errors.size() == 1);
    CHECK(errors[0].target == group);
    CHECK(errors[0].linked_scope == lwyi::Dependency_scope::private_scope);
    CHECK(errors[0].included_scope == lwyi::Dependency_scope::interface_scope);
    CHECK(errors[0].sample_includes == std::vector<scanner::Include>{libb_include});
    REQUIRE(errors[0].linked_location.has_value());
    CHECK(errors[0].linked_location->line == 7U);
  }

  SECTION("a forwarded target that is also linked directly is checked as well")
  {
    auto direct_app = app_data;
    direct_app.dependencies.insert(liba);
    scanner::Intransitive_includes includes;
    includes.includes = {libb_include};
    auto errors = lwyi::check_target(enabled, model, app, direct_app, includes);
    REQUIRE(errors.size() == 1);
    CHECK(errors[0].target == liba);
    CHECK(errors[0].included_scope == lwyi::Dependency_scope::none);
  }

  SECTION("linking a forwarding target PUBLIC when forwarded targets are only used privately")
  {
    auto public_app = app_data;
    public_app.interface_dependencies = {group};
    scanner::Intransitive_includes includes;
    includes.includes = {liba_include};
    auto errors = lwyi::check_target(enabled, model, app, public_app, includes);
    REQUIRE(errors.size() == 1);
    CHECK(errors[0].target == group);
    CHECK(errors[0].linked_scope == lwyi::Dependency_scope::public_scope);
    CHECK(errors[0].included_scope == lwyi::Dependency_scope::private_scope);
  }

  SECTION("a forwarding target that links nothing in the model is not reported")
  {
    // e.g. a target that only carries flags and links Threads::Threads
    std::map<target_model::Target, target_model::Target_data> flags{
      {app, app_data},
      {group, forwarding_target({{"not-in-model"}})}};
    const target_model::Target_model flags_model{std::move(flags)};
    auto errors = lwyi::check_target(enabled, flags_model, app, app_data, {});
    CHECK(errors.empty());
  }

  SECTION("cycles between forwarding targets terminate")
  {
    std::map<target_model::Target, target_model::Target_data> cyclic{
      {app, app_data},
      {group, forwarding_target({{"loop"}})},
      {{"loop"}, forwarding_target({group, libb})},
      {libb, content_target("libb")}};
    const target_model::Target_model cyclic_model{std::move(cyclic)};
    scanner::Intransitive_includes includes;
    includes.includes = {{libb_include.path, {{"/app/src/app.cpp", 3U}}}};
    auto errors = lwyi::check_target(enabled, cyclic_model, app, app_data, includes);
    CHECK(errors.empty());
  }

  // NOLINTEND(cppcoreguidelines-avoid-magic-numbers)
}
