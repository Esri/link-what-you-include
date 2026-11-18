// Copyright (c) 2025 Environmental Systems Research Institute, Inc.
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <util/hash.hpp>

#include <filesystem>
#include <optional>

namespace util
{
class File_hasher
{
public:
  virtual ~File_hasher() = default;

  [[nodiscard]] virtual std::optional<Hash_value> hash_of(
    const std::filesystem::path& file) const = 0;
};

std::unique_ptr<File_hasher> default_file_hasher();
} // namespace util
