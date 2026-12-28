// Copyright (c) 2025 Environmental Systems Research Institute, Inc.
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <catch2/catch_tostring.hpp>

#include <format>
#include <type_traits>

// IWYU pragma: always_keep

namespace Catch
{
template <typename T>
  requires std::formattable<T, char> && (!std::is_arithmetic_v<T>) &&
           (!std::is_pointer_v<T>) && (!std::is_array_v<T>) && (!std::is_enum_v<T>) &&
           (!std::is_convertible_v<T, std::string_view>) && (!Catch::is_range<T>::value)
struct StringMaker<T>
{
  static std::string convert(const T& value)
  {
    return std::format("{}", value);
  }
};
} // namespace Catch
