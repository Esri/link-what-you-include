// Copyright (c) 2025 Environmental Systems Research Institute, Inc.
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <lwyi/config.hpp>

#include <expected>
#include <string>
#include <string_view>

namespace json
{
class Padded_text;
} // namespace json

namespace lwyi
{
std::expected<Config, std::string> load_config_impl(std::string_view raw_config);
std::expected<Config, std::string> load_config_impl(const json::Padded_text& raw_config);
} // namespace lwyi
