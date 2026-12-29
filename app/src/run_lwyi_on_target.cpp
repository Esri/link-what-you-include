// Copyright (c) 2025 Environmental Systems Research Institute, Inc.
// SPDX-License-Identifier: Apache-2.0

#include <src/run_lwyi_on_target.hpp>

#include <lwyi/check_target.hpp>
#include <lwyi/config.hpp>
#include <lwyi/dependency_scope.hpp>
#include <lwyi/lwyi_error.hpp>
#include <message/message.hpp>
#include <scanner/scan.hpp>
#include <target_model/target.hpp>
#include <target_model/target_data.hpp>

#include <filesystem>
#include <format>
#include <ranges>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

namespace
{
std::string_view scope_to_string(lwyi::Dependency_scope scope)
{
  switch (scope)
  {
    case lwyi::Dependency_scope::none:
      return "none";
    case lwyi::Dependency_scope::private_scope:
      return "PRIVATE";
    case lwyi::Dependency_scope::interface_scope:
      return "INTERFACE";
    case lwyi::Dependency_scope::public_scope:
      return "PUBLIC";
  }

  std::unreachable();
}

std::string describe_linked_scope(lwyi::Dependency_scope scope, std::string_view target_name)
{
  if (scope == lwyi::Dependency_scope::none)
  {
    return std::format("does not link to {}", target_name);
  }
  return std::format("links to {} with {} scope", target_name, scope_to_string(scope));
}

std::string describe_included_scope(lwyi::Dependency_scope scope)
{
  if (scope == lwyi::Dependency_scope::none)
  {
    return "not included";
  }
  return std::format("included with {} scope", scope_to_string(scope));
}
} // namespace

bool run_lwyi_on_target(const lwyi::Config& config,
                        const target_model::Target_model& target_model,
                        const std::filesystem::path& binary_dir,
                        const target_model::Target& target,
                        const target_model::Target_data& target_data,
                        unsigned int num_threads)
{
  static scanner::Scanner scanner(num_threads);
  if (target_data.sources.empty() && target_data.verify_interface_header_sets_sources.empty())
  {
    message::note("No sources to scan. Skipping target.");
    return true;
  }

  auto eincludes = scanner.scan(binary_dir, target_data);
  if (!eincludes.has_value())
  {
    message::error_block(std::format("Failed to scan direct includes for {}", target.name),
                         eincludes.error());
    return false;
  }

  auto errors = lwyi::check_target(config, target_model, target, target_data, *eincludes);

  if (errors.empty())
  {
    message::status("ok",
                    "All included dependencies are linked correctly.",
                    message::Style::success);
    return true;
  }

  for (const auto& error : errors)
  {
    std::visit(
      [&target](auto&& arg)
      {
        using T = std::decay_t<decltype(arg)>;
        if constexpr (std::is_same_v<T, lwyi::Header_mapping_error>)
        {
          message::error("{} is owned by multiple targets:\n", arg.header.string());
          for (const auto& target : arg.targets)
          {
            message::note("  {}\n", target.name);
          }
        }
        else if constexpr (std::is_same_v<T, lwyi::Dependency_error>)
        {
          message::error("{} {} but it is {}.",
                         target.name,
                         describe_linked_scope(arg.linked_scope, arg.target.name),
                         describe_included_scope(arg.included_scope));

          if (arg.linked_location.has_value())
          {
            message::note("linked in {}:{}",
                          arg.linked_location->file.string(),
                          arg.linked_location->line);
          }

          for (const auto& include : arg.sample_includes)
          {
            message::note(include.path.string());
            for (const auto& source_line : std::ranges::reverse_view(include.include_chain))
            {
              message::print("  included from {}:{}",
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

  return false;
}
