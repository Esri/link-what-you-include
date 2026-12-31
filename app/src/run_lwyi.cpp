// Copyright (c) 2025 Environmental Systems Research Institute, Inc.
// SPDX-License-Identifier: Apache-2.0

#include <src/run_lwyi.hpp>

#include <cli/command_options.hpp>
#include <lwyi/config.hpp>
#include <lwyi/load_config.hpp>
#include <message/message.hpp>
#include <src/run_lwyi_on_target.hpp>
#include <src/run_tool.hpp>
#include <target_model/target.hpp>
#include <target_model/target_data.hpp>
#include <target_model/target_model.hpp>
#include <target_model/target_model_loader.hpp>

#include <expected>
#include <filesystem>
#include <format>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

std::expected<int, std::string> run_lwyi(const cli::Command_options& options)
{
  auto working_dir = std::filesystem::current_path();
  auto binary_dir = working_dir;
  if (!options.binary_dir.empty())
  {
    binary_dir = options.binary_dir;
    if (!std::filesystem::is_directory(binary_dir))
    {
      return std::unexpected(
        std::format("error: {} is not a directory", binary_dir.string()));
    }
  }

  const auto config_path = options.config_file.empty()
                             ? (binary_dir / "lwyi-config.json")
                             : std::filesystem::path(options.config_file);
  if (!options.config_file.empty() && !std::filesystem::is_regular_file(config_path))
  {
    return std::unexpected(
      std::format("error: config file not found: {}", config_path.string()));
  }

  message::heading("Build System");

  lwyi::Config config;
  if (std::filesystem::is_regular_file(config_path))
  {
    message::info("Loading config from {}", config_path.string());
    auto loaded_config = lwyi::load_config(config_path);
    if (!loaded_config.has_value())
    {
      return std::unexpected(loaded_config.error());
    }
    config = std::move(*loaded_config);
  }

  auto loader = target_model::Target_model_loader::create();
  message::info("Loading metadata from CMake File API in {}", binary_dir.string());
  const auto load_result = loader->load_directory(binary_dir);
  if (!load_result.has_value())
  {
    return std::unexpected(load_result.error());
  }

  std::map<target_model::Target, std::set<std::string>> target_prefixes;
  for (const auto& [target, target_config] : config.targets)
  {
    target_prefixes[target] = target_config.interface_include_prefixes;
  }

  auto target_model = loader->make_target_model(std::move(target_prefixes),
                                                config.follow_forwarding_targets);

  std::vector<target_model::Target> selected_targets;
  selected_targets.reserve(options.targets.size());
  for (auto v : options.targets)
  {
    selected_targets.push_back({std::string(v)});
  }

  if (!options.tool_command.empty())
  {
    return run_tool(target_model, selected_targets, options.tool_command);
  }

  const auto num_threads = (0U < options.num_threads) ? options.num_threads
                                                      : std::thread::hardware_concurrency();
  message::info("Scanning with {} thread{}", num_threads, num_threads == 1 ? "" : "s");
  message::blank_line();

  bool success = true;
  bool first_target = true;
  if (selected_targets.empty())
  {
    target_model.for_each_target(
      [&](const target_model::Target& target, const target_model::Target_data& target_data)
      {
        const auto& target_config = config.get_target_config(target);
        if (target_data.imported || target_config.skips_validation() ||
            (config.follow_forwarding_targets &&
             target_model::is_forwarding_target(target_data)))
        {
          return;
        }

        if (!first_target)
        {
          message::blank_line();
        }
        first_target = false;

        message::heading("Target: {}", target.name);

        success &=
          run_lwyi_on_target(config, target_model, binary_dir, target, target_data, num_threads);
      });
  }
  else
  {
    for (const auto& target : selected_targets)
    {
      if (!first_target)
      {
        message::blank_line();
      }
      first_target = false;
      message::heading("Target: {}", target.name);

      auto otarget_data = target_model.get_target_data(target);
      if (!otarget_data.has_value())
      {
        message::error("No target named {} found", target.name);
        success = false;
        break;
      }

      if (otarget_data->get().imported)
      {
        message::note("Imported target. Skipping.");
        continue;
      }

      if (config.follow_forwarding_targets &&
          target_model::is_forwarding_target(otarget_data->get()))
      {
        message::note("Forwarding target. Skipping.");
        continue;
      }

      const auto& target_config = config.get_target_config(target);
      if (target_config.skips_validation())
      {
        message::note("Validation skipped by config.");
        continue;
      }

      success &=
        run_lwyi_on_target(config, target_model, binary_dir, target, *otarget_data, num_threads);
    }
  }

  if (!success)
  {
    return 1;
  }

  return 0;
}
