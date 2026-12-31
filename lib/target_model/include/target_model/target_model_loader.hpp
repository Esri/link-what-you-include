// Copyright (c) 2025 Environmental Systems Research Institute, Inc.
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <target_model/target.hpp>

#include <expected>
#include <filesystem>
#include <map>
#include <memory>
#include <set>
#include <string>

namespace target_model
{
class Target_model;

class Target_model_loader
{
public:
  static std::unique_ptr<Target_model_loader> create();

  virtual ~Target_model_loader() = default;

  virtual std::expected<void, std::string> load_directory(const std::filesystem::path& path) = 0;

  // Header-less INTERFACE and imported targets that link other targets are only kept in
  // the model if `keep_forwarding_only_targets` is set.
  virtual Target_model make_target_model(
    std::map<target_model::Target, std::set<std::string>> target_prefixes,
    bool keep_forwarding_only_targets = false) = 0;
};

} // namespace target_model
