// Copyright (c) 2025 Environmental Systems Research Institute, Inc.
// SPDX-License-Identifier: Apache-2.0

#include <src/load_config_impl.hpp>

#include <json/json_utils.hpp>
#include <target_model/target.hpp>
#include <tidy/config.hpp>

#include <expected>
#include <string>
#include <string_view>

namespace tidy
{
namespace
{
auto config_schema()
{
  constexpr auto targets = json::set(json::string_as<target_model::Target>());
  return json::object<Config>(json::required("forbidden_dependencies",
                                             &Config::forbidden_dependencies,
                                             json::map<target_model::Target>(targets)),
                              json::required("allowed_clusters",
                                             &Config::allowed_clusters,
                                             json::array(targets)));
}
} // namespace

std::expected<Config, std::string> load_config_impl(std::string_view raw_config)
{
  return json::read_root(raw_config, config_schema());
}

std::expected<Config, std::string> load_config_impl(const json::Padded_text& raw_config)
{
  return json::read_root(raw_config, config_schema());
}
} // namespace tidy
