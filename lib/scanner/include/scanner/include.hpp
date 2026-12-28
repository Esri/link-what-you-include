// Copyright (c) 2025 Environmental Systems Research Institute, Inc.
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <scanner/source_line.hpp>

#include <filesystem>
#include <vector>

namespace scanner
{
struct Include
{
  std::filesystem::path path;
  std::vector<Source_line> include_chain;

  bool operator==(const Include&) const = default;
};
} // namespace scanner
