// Copyright (c) 2025 Environmental Systems Research Institute, Inc.
// SPDX-License-Identifier: Apache-2.0

#include <util/file_hasher.hpp>

#include <util/hash.hpp>

#include <filesystem>
#include <fstream>
#include <ios>
#include <map>
#include <mutex>
#include <optional>
#include <system_error>
#include <vector>

namespace util
{
class Real_file_hasher : public File_hasher
{
public:
  Real_file_hasher() = default;
  ~Real_file_hasher() override = default;
  Real_file_hasher(const Real_file_hasher& other) = delete;
  Real_file_hasher(Real_file_hasher&& other) noexcept = delete;
  Real_file_hasher& operator=(const Real_file_hasher& other) = delete;
  Real_file_hasher& operator=(Real_file_hasher&& other) noexcept = delete;

  [[nodiscard]] std::optional<Hash_value> hash_of(const std::filesystem::path& file) const override;

private:
  struct Entry
  {
    std::filesystem::file_time_type mtime{std::filesystem::file_time_type::min()};
    uintmax_t file_size{0};
    util::Hash_value hash_value{};
  };
  mutable std::mutex cache_mutex_;
  mutable std::map<std::filesystem::path, Entry> cache_;
};

std::optional<Hash_value> Real_file_hasher::hash_of(const std::filesystem::path& file) const
{
  std::error_code ec1;
  std::error_code ec2;
  const auto mtime = std::filesystem::last_write_time(file, ec1);
  const auto file_size = std::filesystem::file_size(file, ec2);
  if (ec1 || ec2 || !std::filesystem::is_regular_file(file))
  {
    const std::scoped_lock lock(cache_mutex_);
    cache_.erase(file);
    return std::nullopt;
  }

  {
    const std::scoped_lock lock(cache_mutex_);
    auto& entry = cache_[file];
    if (mtime <= entry.mtime && file_size == entry.file_size)
    {
      return entry.hash_value;
    }
  }

  std::ifstream ifs(file, std::ios::binary | std::ios::ate);
  if (ifs.fail())
  {
    return std::nullopt;
  }

  auto size = ifs.tellg();
  ifs.seekg(0, std::ios::beg);
  std::vector<char> buffer; // TODO: consider using thread_local?
  buffer.resize(size);

  ifs.read(buffer.data(), static_cast<std::streamsize>(size));
  if (ifs.fail())
  {
    return std::nullopt;
  }

  const auto hash_value = util::hash(buffer.data(), buffer.size());

  const std::scoped_lock lock(cache_mutex_);
  auto& entry = cache_[file];
  if (entry.mtime < mtime)
  {
    entry.mtime = mtime;
    entry.file_size = size;
    entry.hash_value = hash_value;
  }

  return hash_value;
}

std::unique_ptr<File_hasher> default_file_hasher()
{
  return std::make_unique<Real_file_hasher>();
}
} // namespace util
