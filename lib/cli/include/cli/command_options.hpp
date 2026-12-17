// Copyright (c) 2025 Environmental Systems Research Institute, Inc.
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <message/message.hpp>

#include <cstdint>
#include <filesystem>
#include <string_view>
#include <vector>

namespace cli
{
struct Command_options
{
  std::string_view binary_dir;
  std::string_view config_file;
  std::vector<std::string_view> targets;
  std::vector<std::string_view> tool_command;
  message::Color_output color_output;
  message::Message_level message_level;
  uint32_t num_threads;
  std::filesystem::path local_cache_dir;
  std::filesystem::path remote_cache_dir;
  double local_cache_size_gib{0.0};
  double remote_cache_size_gib{0.0};
};
} // namespace cli
