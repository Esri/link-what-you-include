// Copyright (c) 2025 Environmental Systems Research Institute, Inc.
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <lwyi/lwyi_error.hpp>

#include <vector>

namespace scanner
{
struct Intransitive_includes;
}

namespace target_model
{
struct Target;
struct Target_data;
class Target_model;
} // namespace target_model

namespace lwyi
{
struct Config;

std::vector<LWYI_error> check_target(const lwyi::Config& config,
                                     const target_model::Target_model& target_model,
                                     const target_model::Target& target,
                                     const target_model::Target_data& target_data,
                                     const scanner::Intransitive_includes& target_includes);
} // namespace lwyi
