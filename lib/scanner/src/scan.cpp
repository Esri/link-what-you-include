// Copyright (c) 2025 Environmental Systems Research Institute, Inc.
// SPDX-License-Identifier: Apache-2.0

#include <scanner/scan.hpp>

#include <message/message.hpp>
#include <relative_resource_dir.hpp>
#include <src/cache.hpp>
#include <src/compile_command.hpp>
#include <src/executable_path.hpp>
#include <src/include_sets.hpp>
#include <src/merge_includes.hpp>
#include <src/scan_impl.hpp>
#include <target_model/target_data.hpp>
#include <util/file_hasher.hpp>
#include <util/parallel_transformer.hpp>

#include <clang/Tooling/ArgumentsAdjusters.h>
#include <clang/Tooling/CompilationDatabase.h>
#include <clang/Tooling/DependencyScanning/DependencyScanningFilesystem.h>
#include <clang/Tooling/JSONCompilationDatabase.h>
#include <llvm/ADT/IntrusiveRefCntPtr.h>
#include <llvm/Support/VirtualFileSystem.h>

#include <cassert>
#include <cstdlib>
#include <expected>
#include <filesystem>
#include <format>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace scanner
{
struct Scanner::Impl
{
  explicit Impl(size_t thread_count)
  : transformer(thread_count)
  {
  }

  util::Parallel_transformer transformer;
  std::filesystem::path compilation_database_dir;
  std::unique_ptr<clang::tooling::JSONCompilationDatabase> compilation_database;
  clang::tooling::dependencies::DependencyScanningFilesystemSharedCache dep_cache;
  std::optional<Cache> cache;
};

Scanner::Scanner(size_t thread_count,
                 std::optional<Cache_config> local_cache_config,
                 std::optional<Cache_config> remote_cache_config)
: impl_(std::make_unique<Impl>(thread_count))
{
  if (!local_cache_config && remote_cache_config)
  {
    local_cache_config.swap(remote_cache_config);
  }

  if (local_cache_config && remote_cache_config)
  {
    impl_->cache.emplace(util::double_layer_key_value_store(local_cache_config->directory,
                                                            local_cache_config->max_size_gib,
                                                            remote_cache_config->directory,
                                                            remote_cache_config->max_size_gib),
                         util::default_file_hasher());
  }
  else if (local_cache_config)
  {
    impl_->cache.emplace(util::single_layer_key_value_store(local_cache_config->directory,
                                                            local_cache_config->max_size_gib),
                         util::default_file_hasher());
  }
}

Scanner::~Scanner() = default;

std::expected<Intransitive_includes, std::string> Scanner::scan(
  const std::filesystem::path& binary_dir,
  const target_model::Target_data& target_data)

{
  if (!impl_->compilation_database || impl_->compilation_database_dir != binary_dir)
  {
    std::string compilation_database_error;
    impl_->compilation_database = clang::tooling::JSONCompilationDatabase::loadFromFile(
      binary_dir.string() + "/compile_commands.json",
      compilation_database_error,
      clang::tooling::JSONCommandLineSyntax::AutoDetect);
    if (!impl_->compilation_database)
    {
      return std::unexpected(std::format("Failed to load compilation database: {}\n",
                                         compilation_database_error));
    }
    impl_->compilation_database_dir = binary_dir;
  }
  const auto& compilation_database = impl_->compilation_database;

  std::vector<std::filesystem::path> source_paths;
  source_paths.reserve(target_data.sources.size() +
                       target_data.verify_interface_header_sets_sources.size());
  for (const auto& file : target_data.sources)
  {
    source_paths.emplace_back(file);
  }
  for (const auto& file : target_data.verify_interface_header_sets_sources)
  {
    source_paths.emplace_back(file);
  }

  const auto exe_path = executable_path();
  const auto resource_dir = exe_path.parent_path() / relative_resource_dir();

  clang::tooling::CommandLineArguments arguments;
  arguments.emplace_back(std::format("-resource-dir={}", resource_dir.string()));
#if _WIN32
  arguments.emplace_back("-Wno-error");
  arguments.emplace_back("-Wno-unused-command-line-argument");
#endif
  auto args_adjuster =
    getInsertArgumentAdjuster(arguments, clang::tooling::ArgumentInsertPosition::END);
  args_adjuster =
    clang::tooling::combineAdjusters(std::move(args_adjuster),
                                     clang::tooling::getClangStripOutputAdjuster());
  args_adjuster =
    clang::tooling::combineAdjusters(std::move(args_adjuster),
                                     clang::tooling::getClangSyntaxOnlyAdjuster());
  args_adjuster =
    clang::tooling::combineAdjusters(std::move(args_adjuster),
                                     clang::tooling::getClangStripDependencyFileAdjuster());

  size_t processed_file_count = 0;
  std::map<std::string, size_t> skipped_file_types;

  std::vector<Compile_command> compile_commands;
  for (const auto& source_path : source_paths)
  {
    if (!source_path.is_absolute())
    {
      return std::unexpected(std::format("Unexpected relative path in target data: {}\n",
                                         source_path.string()));
    }

    std::vector<clang::tooling::CompileCommand> compile_commands_for_file =
      compilation_database->getCompileCommands(source_path.string());
    if (compile_commands_for_file.empty())
    {
      ++skipped_file_types[source_path.extension().string()];
      continue;
    }
    for (clang::tooling::CompileCommand& compile_command : compile_commands_for_file)
    {
      auto command_line =
        args_adjuster(compile_command.CommandLine, compile_command.Filename);
      assert(!command_line.empty());
      compile_commands.emplace_back(
        Compile_command{compile_command.Directory, source_path, std::move(command_line)});
    }
    ++processed_file_count;
  }

  auto& dep_cache = impl_->dep_cache;

  std::vector<std::expected<Include_sets, std::string>> include_sets_array(
    compile_commands.size());

  impl_->transformer.transform(
    compile_commands.begin(),
    compile_commands.end(),
    include_sets_array.begin(),
    [&](const Compile_command& compile_command) -> std::expected<Include_sets, std::string>
    {
      if (impl_->cache.has_value())
      {
        if (auto result = impl_->cache->read(compile_command, target_data))
        {
          message::debug("Scan cache hit for {}", compile_command.source.string());
          return *result;
        }
      }

      message::debug("Scanning {}", compile_command.source.string());
      auto file_system = llvm::IntrusiveRefCntPtr<llvm::vfs::FileSystem>{
        llvm::vfs::createPhysicalFileSystem()};
      return scan_impl(file_system, dep_cache, target_data, compile_command)
        .transform(
          [&](const Include_data& include_data)
          {
            if (impl_->cache.has_value())
            {
              impl_->cache->write(compile_command, target_data, include_data);
            }
            return include_data.include_sets;
          });
    });

  if (message::verbose_enabled())
  {
    message::print("Processed {} source files", processed_file_count);
    for (const auto& skipped_file_type : skipped_file_types)
    {
      auto msg = 1 == skipped_file_type.second ? "file" : "files";
      message::print("Skipped {} *{} {}", skipped_file_type.second, skipped_file_type.first, msg);
    }
  }

  return merge_includes(include_sets_array);
}
} // namespace scanner
