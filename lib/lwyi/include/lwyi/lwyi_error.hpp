// Copyright (c) 2025 Environmental Systems Research Institute, Inc.
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <lwyi/dependency_scope.hpp>
#include <scanner/include.hpp>
#include <target_model/target.hpp>
#include <target_model/target_data.hpp>

#include <optional>
#include <variant>
#include <vector>

namespace lwyi
{
struct Header_mapping_error
{
  std::filesystem::path header;
  std::vector<target_model::Target> targets;
};

struct Dependency_error
{
  target_model::Target target;
  Dependency_scope linked_scope;
  Dependency_scope included_scope;
  std::optional<target_model::Source_location> linked_location;
  std::vector<scanner::Include> sample_includes;
};

using LWYI_error = std::variant<Header_mapping_error, Dependency_error>;
};
