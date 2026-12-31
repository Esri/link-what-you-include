// Copyright (c) 2025 Environmental Systems Research Institute, Inc.
// SPDX-License-Identifier: Apache-2.0

#include <lwyi/check_target.hpp>

#include <lwyi/config.hpp>
#include <lwyi/dependency_scope.hpp>
#include <lwyi/lwyi_error.hpp>
#include <scanner/include.hpp>
#include <scanner/scan.hpp>
#include <target_model/target.hpp>
#include <target_model/target_data.hpp>
#include <target_model/target_model.hpp>

#include <cassert>
#include <map>
#include <optional>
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
} // namespace

std::vector<LWYI_error> check_target(const lwyi::Config& config,
                                     const target_model::Target_model& target_model,
                                     const target_model::Target& target,
                                     const target_model::Target_data& target_data,
                                     const scanner::Intransitive_includes& target_includes)
{
  std::vector<LWYI_error> errors;

  const auto& target_config = config.get_target_config(target);
  std::map<target_model::Target, Dependency_visibility> visibility_map;

  // only include linked dependencies that are targets in the target model
  for (const auto& dep : target_data.interface_dependencies)
  {
    // TODO Produce an error if dep is not ignored and shares includes or include directories with other targets
    //      Consider doing this before scanning target.
    if (target_model.get_target_data(dep).has_value())
    {
      visibility_map[dep].linked_scope |= Dependency_scope::interface_scope;
    }
  }
  for (const auto& dep : target_data.dependencies)
  {
    // TODO Produce an error if dep is not ignored and shares includes or include directories with other targets
    //      Consider doing this before scanning target.
    if (target_model.get_target_data(dep).has_value())
    {
      visibility_map[dep].linked_scope |= Dependency_scope::private_scope;
    }
  }

  // only include header dependencies that map to targets in the target model
  std::map<target_model::Target, std::vector<scanner::Include>> included_interface_deps_map;
  for (const auto& include : target_includes.interface_includes)
  {
    auto mapped_targets = target_model.map_header_to_targets(include.path);
    bool some_are_considered = false;
    for (const auto& mapped_target : mapped_targets)
    {
      visibility_map[mapped_target].included_scope |= Dependency_scope::interface_scope;
      included_interface_deps_map[mapped_target].push_back(include);

      if (!some_are_considered)
      {
        const auto& mapped_target_conf = config.get_target_config(mapped_target);
        if (!target_config.may_include_without_linking(mapped_target, mapped_target_conf))
        {
          some_are_considered = true;
        }
      }
    }

    if (1 < mapped_targets.size() && some_are_considered)
    {
      lwyi::Header_mapping_error error{.header = include.path,
                                       .targets = std::move(mapped_targets)};
      errors.emplace_back(std::move(error));
    }
  }
  std::map<target_model::Target, std::vector<scanner::Include>> included_deps_map;
  for (const auto& include : target_includes.includes)
  {
    auto mapped_targets = target_model.map_header_to_targets(include.path);
    bool some_are_considered = false;
    for (const auto& mapped_target : mapped_targets)
    {
      visibility_map[mapped_target].included_scope |= Dependency_scope::private_scope;
      included_deps_map[mapped_target].push_back(include);

      if (!some_are_considered)
      {
        const auto& mapped_target_conf = config.get_target_config(mapped_target);
        if (!target_config.may_include_without_linking(mapped_target, mapped_target_conf))
        {
          some_are_considered = true;
        }
      }
    }

    if (1 < mapped_targets.size() && some_are_considered)
    {
      lwyi::Header_mapping_error error{.header = include.path,
                                       .targets = std::move(mapped_targets)};
      errors.emplace_back(std::move(error));
    }
  }

  if (!errors.empty())
  {
    return errors;
  }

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

    Dependency_error error{dep,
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
    errors.emplace_back(std::move(error));
  }

  return errors;
}
} // namespace lwyi
