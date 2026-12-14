// Copyright (c) 2025 Environmental Systems Research Institute, Inc.
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <cstdint>
#include <filesystem>
#include <format>

namespace scanner
{
struct Source_line
{
  std::filesystem::path source;
  uint32_t line{0};

  bool operator==(const Source_line&) const = default;
};
} // namespace scanner

template <>
struct std::formatter<scanner::Source_line>
{
  template <typename ParseContext>
  constexpr auto parse(ParseContext& ctx)
  {
    return ctx.begin();
  }

  template <typename FormatContext>
  auto format(const scanner::Source_line& sl, FormatContext& ctx) const
  {
    return std::format_to(ctx.out(), "{}:{}", sl.source.string(), sl.line);
  }
};
