// Copyright (c) 2025 Environmental Systems Research Institute, Inc.
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <util/hash.hpp>

#include <expected>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace util
{
class Key_value_store
{
public:
  virtual ~Key_value_store() = default;
  [[nodiscard]] virtual std::optional<std::vector<std::byte>> read(Hash_value key) const = 0;
  virtual std::expected<void, std::string> write(Hash_value key,
                                                 std::span<const std::byte> value) = 0;
};

std::unique_ptr<Key_value_store> single_layer_key_value_store(std::filesystem::path dir,
                                                              double size_gib);
std::unique_ptr<Key_value_store> double_layer_key_value_store(std::filesystem::path l1_dir,
                                                              double l1_size_gib,
                                                              std::filesystem::path l2_dir,
                                                              double l2_size_gib);
} // namespace util
