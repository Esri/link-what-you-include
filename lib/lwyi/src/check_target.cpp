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

#include <cassert>
#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <utility>
#include <vector>

namespace lwyi
{
namespace
{
struct Dependency_visibility
{
  Dependency_scope linked_scope{Dependency_scope::none};
  Dependency_scope included_scope{Dependency_scope::none};
};

// The targets that a forwarding target stands in for. These are the targets it links
// through its interface, following nested forwarding targets.
std::set<target_model::Target> forwarded_targets(const target_model::Target_model& target_model,
                                                 const target_model::Target& forwarding_target)
{
  std::set<target_model::Target> result;
  std::set<target_model::Target> visited{forwarding_target};
  std::vector<target_model::Target> pending{forwarding_target};
  while (!pending.empty())
  {
    const auto data = target_model.get_target_data(pending.back());
    pending.pop_back();
    if (!data.has_value())
    {
      continue;
    }
    for (const auto& dep : data->get().interface_dependencies)
    {
      const auto dep_data = target_model.get_target_data(dep);
      if (!dep_data.has_value() || !visited.insert(dep).second)
      {
        continue;
      }
      if (target_model::is_forwarding_target(dep_data->get()))
      {
        pending.push_back(dep);
      }
      else
      {
        result.insert(dep);
      }
    }
  }
  return result;
}
} // namespace

std::vector<LWYI_error> check_target(const lwyi::Config& config,
                                     const target_model::Target_model& target_model,
                                     const target_model::Target& target,
                                     const target_model::Target_data& target_data,
                                     const scanner::Intransitive_includes& target_includes)
{
  std::map<target_model::Target, Dependency_visibility> visibility_map;

  // only include linked dependencies that are targets in the target model
  for (const auto& dep : target_data.interface_dependencies)
  {
    // TODO Produce an error if dep is not ignored and shares includes or include directories with other targets
    if (target_model.get_target_data(dep).has_value())
    {
      visibility_map[dep].linked_scope |= Dependency_scope::interface_scope;
    }
  }
  for (const auto& dep : target_data.dependencies)
  {
    // TODO Produce an error if dep is not ignored and shares includes or include directories with other targets
    if (target_model.get_target_data(dep).has_value())
    {
      visibility_map[dep].linked_scope |= Dependency_scope::private_scope;
    }
  }

  // the linked forwarding targets that stand in for each target
  std::map<target_model::Target, std::set<target_model::Target>> forwarding_targets;
  if (config.follow_forwarding_targets)
  {
    for (auto it = visibility_map.begin(); it != visibility_map.end();)
    {
      const auto dep_data = target_model.get_target_data(it->first);
      if (!dep_data.has_value() || !target_model::is_forwarding_target(dep_data->get()))
      {
        ++it;
        continue;
      }
      const auto forwarded = forwarded_targets(target_model, it->first);
      if (forwarded.empty())
      {
        // nothing it links is in the target model, so no include can show that it is used
        it = visibility_map.erase(it);
        continue;
      }
      for (const auto& forwarded_target : forwarded)
      {
        forwarding_targets[forwarded_target].insert(it->first);
      }
      ++it;
    }
  }

  // an include of a target that is linked through forwarding targets counts as an include
  // of those forwarding targets, and of the target itself only if it is also linked directly
  auto map_header_to_linked_targets = [&](const std::filesystem::path& header)
  {
    std::set<target_model::Target> result;
    for (const auto& header_target : target_model.map_header_to_targets(header))
    {
      const auto it = forwarding_targets.find(header_target);
      if (it == forwarding_targets.end() || visibility_map.contains(header_target))
      {
        result.insert(header_target);
      }
      if (it != forwarding_targets.end())
      {
        result.insert(it->second.begin(), it->second.end());
      }
    }
    return result;
  };

  // only include header dependencies that map to targets in the target model
  std::map<target_model::Target, std::vector<scanner::Include>> included_interface_deps_map;
  for (const auto& include : target_includes.interface_includes)
  {
    auto targets = map_header_to_linked_targets(include.path);
    // TODO: Produce an error if there is more than one target here after removing those that should be ignored
    for (const auto& target : targets)
    {
      visibility_map[target].included_scope |= Dependency_scope::interface_scope;
      included_interface_deps_map[target].push_back(include);
    }
  }
  std::map<target_model::Target, std::vector<scanner::Include>> included_deps_map;
  for (const auto& include : target_includes.includes)
  {
    auto targets = map_header_to_linked_targets(include.path);
    // TODO: Produce an error if there is more than one target here after removing those that should be ignored
    for (const auto& target : targets)
    {
      visibility_map[target].included_scope |= Dependency_scope::private_scope;
      included_deps_map[target].push_back(include);
    }
  }

  const auto& target_config = config.get_target_config(target);

  std::vector<LWYI_error> errors;
  for (const auto& [dep, visibility] : visibility_map)
  {
    if (visibility.included_scope == visibility.linked_scope)
    {
      continue;
    }

    // when not pedantic, allow interface including with public linking
    if (!config.pedantic && visibility.included_scope == Dependency_scope::interface_scope &&
        visibility.linked_scope == Dependency_scope::public_scope)
    {
      continue;
    }

    const auto& dep_config = config.get_target_config(dep);

    const bool allow_over_include =
      target_config.may_include_without_linking(dep, dep_config);
    const bool allow_over_link = target_config.may_link_without_including(dep, dep_config);
    const auto over_include_scope = visibility.included_scope & ~visibility.linked_scope;
    const auto over_link_scope = visibility.linked_scope & ~visibility.included_scope;
    const bool over_include = !!over_include_scope;
    const bool over_link = !!over_link_scope;

    if ((!over_include || allow_over_include) && (!over_link || allow_over_link))
    {
      continue;
    }

    std::optional<target_model::Source_location> linked_location;
    if (auto it = target_data.dependency_locations.find(dep);
        it != target_data.dependency_locations.end())
    {
      linked_location = it->second;
    }

    LWYI_error error{dep,
                     visibility.linked_scope,
                     visibility.included_scope,
                     std::move(linked_location),
                     {}};
    if (!!(visibility.included_scope & Dependency_scope::interface_scope))
    {
      auto it = included_interface_deps_map.find(dep);
      assert(it != included_interface_deps_map.end());
      error.sample_includes = it->second;
    }
    if (!!(visibility.included_scope & Dependency_scope::private_scope))
    {
      auto it = included_deps_map.find(dep);
      assert(it != included_deps_map.end());
      error.sample_includes.insert(error.sample_includes.end(),
                                   it->second.begin(),
                                   it->second.end());
    }
    errors.push_back(std::move(error));
  }

  return errors;
}
} // namespace lwyi
