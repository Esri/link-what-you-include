// Copyright (c) 2025 Environmental Systems Research Institute, Inc.
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <target_model/target.hpp>

#include <cstddef>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <unordered_set>

namespace target_model
{
struct Source_location
{
  std::filesystem::path file;
  size_t line{0U};
};

struct Target_data
{
  bool imported = false;
  // A header-less INTERFACE or imported target, only useful as a forwarding target.
  bool forwarding_only = false;
  std::unordered_set<std::filesystem::path> interface_headers;
  std::unordered_set<std::filesystem::path> interface_include_directories;
  std::unordered_set<std::string> interface_include_prefixes;
  std::unordered_set<Target> interface_dependencies;
  std::unordered_set<Target> dependencies;
  std::unordered_map<Target, Source_location> dependency_locations;
  std::unordered_set<std::filesystem::path> sources;
  // The subset of `sources` that are objects of linked OBJECT libraries.
  std::unordered_set<std::filesystem::path> object_sources;
  std::unordered_set<std::filesystem::path> headers;
  std::unordered_set<std::filesystem::path> verify_interface_header_sets_sources;
};

bool is_interface_header(const Target_data& target_data,
                         const std::filesystem::path& filename);
bool is_private_source(const Target_data& target_data, const std::filesystem::path& filename);

// A forwarding target has no content of its own and stands in for the targets it links.
// It has no sources (other than objects of OBJECT libraries), no headers, no interface
// include directories, and at least one INTERFACE or PUBLIC link.
bool is_forwarding_target(const Target_data& target_data);
} // namespace target_model
