// Copyright (c) 2025 Environmental Systems Research Institute, Inc.
// SPDX-License-Identifier: Apache-2.0

#include <target_model/target_model.hpp>

#include <target_model/target.hpp>
#include <target_model/target_data.hpp>
#include <util/utils.hpp>

#include <algorithm>
#include <cassert>
#include <cstddef>
#include <filesystem>
#include <flat_map>
#include <functional>
#include <iterator>
#include <map>
#include <optional>
#include <unordered_set>
#include <utility>
#include <vector>

namespace target_model
{
Target_model::Target_model(std::map<Target, Target_data> target_to_target_data)
: target_to_target_data_(std::sorted_unique, // NOLINT(misc-include-cleaner) false error
                         std::make_move_iterator(target_to_target_data.begin()),
                         std::make_move_iterator(target_to_target_data.end()))
{
  for (size_t i = 0, iend = target_to_target_data_.keys().size(); i < iend; ++i)
  {
    const Target_data& target_data = target_to_target_data_.values()[i];
    for (const auto& header : target_data.interface_headers)
    {
      header_to_index_.emplace_back(header, i);
    }

    // TODO: consider adding a config option to also search the include directories for targets that have header sets.
    if (!target_data.interface_headers.empty())
    {
      continue;
    }

    for (const auto& directory : target_data.interface_include_directories)
    {
      if (target_data.interface_include_prefixes.empty())
      {
        directory_to_index_.emplace_back(directory, i);
      }
      else
      {
        for (const auto& prefix : target_data.interface_include_prefixes)
        {
          directory_to_index_.emplace_back(directory / prefix, i);
        }
      }
    }
  }
  std::ranges::sort(header_to_index_);
  std::ranges::sort(directory_to_index_);
}

std::optional<std::reference_wrapper<const Target_data>> Target_model::get_target_data(
  const Target& target) const
{
  if (auto it = target_to_target_data_.find(target); it != target_to_target_data_.end())
  {
    return std::ref(it->second);
  }

  return {};
}

std::vector<Target> Target_model::map_header_to_targets(const std::filesystem::path& header) const
{
  auto rng = std::ranges::equal_range(header_to_index_,
                                      std::make_pair(header, 0),
                                      [](const auto& lhs, const auto& rhs)
                                      {
                                        return lhs.first < rhs.first;
                                      });
  if (!rng.empty())
  {
    std::vector<Target> result;
    for (const auto& e : rng)
    {
      result.push_back(target_to_target_data_.keys()[e.second]);
    }
    return result;
  }

  auto current = header;
  while (current.has_parent_path())
  {
    auto parent = current.parent_path();
    if (parent == current)
    {
      break;
    }

    auto rng = std::ranges::equal_range(directory_to_index_,
                                        std::make_pair(current, 0),
                                        [](const auto& lhs, const auto& rhs)
                                        {
                                          return lhs.first < rhs.first;
                                        });
    if (!rng.empty())
    {
      std::vector<Target> result;
      for (const auto& e : rng)
      {
        result.push_back(target_to_target_data_.keys()[e.second]);
      }
      return result;
    }

    current = std::move(parent);
  }

  return {};
}

void Target_model::for_each_target(
  const std::function<void(const Target&, const Target_data&)>& visitor) const
{
  for (const auto& [target, data] : target_to_target_data_)
  {
    visitor(target, data);
  }
}

Target_model Target_model::create_pruned(const std::vector<Target>& targets) const
{
  std::map<Target, Target_data> pruned_target_to_target_data;

  std::vector<Target> stack = targets;
  while (!stack.empty())
  {
    auto target = stack.back();
    stack.pop_back();

    if (0 < pruned_target_to_target_data.count(target))
    {
      continue;
    }

    if (auto target_data = get_target_data(target))
    {
      pruned_target_to_target_data.emplace(target, *target_data);
      for (const auto& dep : target_data->get().dependencies)
      {
        stack.push_back(dep);
      }
    }
  }

  return Target_model{std::move(pruned_target_to_target_data)};
}

} // namespace target_model
