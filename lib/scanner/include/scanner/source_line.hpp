// Copyright (c) 2025 Environmental Systems Research Institute, Inc.
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <cstdint>
#include <filesystem>

namespace scanner
{
struct Source_line
{
  std::filesystem::path source;
  uint32_t line{0};

  bool operator==(const Source_line&) const = default;
};
} // namespace scanner
