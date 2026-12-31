// Copyright (c) 2025 Environmental Systems Research Institute, Inc.
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <target_model/target.hpp>
#include <target_model/target_data.hpp>
#include <target_model/target_model_loader.hpp>

#include <expected>
#include <filesystem>
#include <map>
#include <set>
#include <string>

namespace target_model
{
class File_api_target_model_loader_impl : public Target_model_loader
{
public:
  std::expected<void, std::string> load_directory(const std::filesystem::path& path) override;

  Target_model make_target_model(std::map<target_model::Target, std::set<std::string>> target_prefixes,
                                 bool keep_forwarding_only_targets) override;

private:
  std::map<Target, Target_data> target_to_target_data_;
};
} // namespace target_model
