// Copyright (c) 2025 Environmental Systems Research Institute, Inc.
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <array>
#include <span>
#include <string>
#include <string_view>

namespace util
{
struct Hash_value
{
  static constexpr size_t size = 16;
  std::array<std::byte, size> bytes;

  auto operator<=>(const Hash_value&) const = default;
};

Hash_value hash(std::span<const std::byte> bytes);
Hash_value hash(std::string_view bytes);
Hash_value hash(const void* data, size_t size);

std::string to_string(Hash_value hash);
} // namespace util
