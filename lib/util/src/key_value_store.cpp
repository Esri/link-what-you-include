// Copyright (c) 2025 Environmental Systems Research Institute, Inc.
// SPDX-License-Identifier: Apache-2.0

#include <util/key_value_store.hpp>

#include <util/hash.hpp>
#include <util/scope.hpp>

#include <algorithm>
#include <bit>
#include <cassert>
#include <cstdint>
#include <filesystem>
#include <format>
#include <fstream>
#include <ios>
#include <limits>
#include <memory>
#include <random>
#include <string>
#include <system_error>
#include <utility>

namespace util
{
namespace
{
// Binary file format:
//   0 - 3     Magic bytes (LWYI)
//   4 - 7     32-bit little-endian integer version (0)
//   8 - N     payload
//   N - N+16  128-bit hash of payload

constexpr std::array<std::byte, 4> magic_{std::byte{'L'},
                                          std::byte{'W'},
                                          std::byte{'Y'},
                                          std::byte{'I'}};
constexpr uint32_t version_{0};

template <typename T>
  requires(std::is_integral_v<T>)
void write_(std::ofstream& os, T value)
{
  if constexpr (std::endian::native == std::endian::big)
  {
    value = std::byteswap(value);
  }
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  os.write(reinterpret_cast<const char*>(&value),
           static_cast<std::streamsize>(sizeof(value)));
}

void write_(std::ofstream& os, std::span<const std::byte> value)
{
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  os.write(reinterpret_cast<const char*>(value.data()),
           static_cast<std::streamsize>(value.size()));
}

template <typename T>
  requires(std::is_integral_v<T>)
void read_(std::ifstream& os, T& value)
{
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  os.read(reinterpret_cast<char*>(&value), static_cast<std::streamsize>(sizeof(value)));
  if constexpr (std::endian::native == std::endian::big)
  {
    value = std::byteswap(value);
  }
}

void read_(std::ifstream& os, std::span<std::byte> value)
{
  // NOLINTNEXTLINE(cppcoreguidelines-pro-type-reinterpret-cast)
  os.read(reinterpret_cast<char*>(value.data()), static_cast<std::streamsize>(value.size()));
}

class Bucket_strategy
{
public:
  Bucket_strategy(uint8_t d1, uint8_t d2, std::chrono::seconds mtime_threshold)
  : d1_(d1),
    d2_(d2),
    mtime_threshold_(mtime_threshold)
  {
    assert(0 < d1_);
    assert(d1_ + d2_ < 2 * sizeof(Hash_value));
  }

  [[nodiscard]] size_t bucket_count() const
  {
    const size_t bits = 4UL * (static_cast<size_t>(d1_) + static_cast<size_t>(d2_));
    return static_cast<size_t>(1) << bits;
  }

  [[nodiscard]] std::filesystem::path relative_path(Hash_value key) const
  {
    const std::string key_str = util::to_string(key);
    std::filesystem::path path = key_str.substr(0, d1_);
    if (0 < d2_)
    {
      path /= key_str.substr(d1_, d2_);
    }
    path /= key_str.substr(d1_ + d2_);
    return path;
  }

  [[nodiscard]] std::chrono::seconds mtime_threshold() const
  {
    return mtime_threshold_;
  }

private:
  uint8_t d1_;
  uint8_t d2_;
  std::chrono::seconds mtime_threshold_{0};
};

class File_store : public Key_value_store
{
public:
  explicit File_store(std::filesystem::path cache_dir,
                      const Bucket_strategy& bucket_strategy,
                      size_t max_bytes)
  : cache_dir_(std::move(cache_dir)),
    bucket_strategy_(bucket_strategy),
    max_bytes_(max_bytes)
  {
  }

  std::expected<void, std::string> write(Hash_value key, std::span<const std::byte> value) override
  {
    const std::filesystem::path dest_path = cache_dir_ / bucket_strategy_.relative_path(key);
    const std::filesystem::path dest_dir = dest_path.parent_path();

    if (!std::filesystem::exists(dest_dir))
    {
      std::error_code ec;
      std::filesystem::create_directories(dest_dir, ec);
      if (ec)
      {
        return std::unexpected(
          std::format("Failed to create directory {}: {}", dest_dir.string(), ec.message()));
      }
    }

    const size_t value_size = value.size();
    const size_t bucket_max_bytes = max_bytes_ / bucket_strategy_.bucket_count();
    if (bucket_max_bytes < value_size)
    {
      constexpr size_t kb = 1024UL * 1024UL;
      return std::unexpected(
        std::format("Value size ({} KB) is larger then the maximum supported ({} KB)",
                    value_size / kb,
                    bucket_max_bytes / kb));
    }

    occasional_cleanup_(dest_dir, value_size);

    const std::filesystem::path temp_path =
      dest_dir /
      (dest_path.filename().string() +
       std::format("-{:08x}.tmp", std::uniform_int_distribution<uint32_t>{}(random_())));

    util::scope_exit on_exit(
      [temp_path]()
      {
        std::error_code ec;
        std::filesystem::remove(temp_path, ec);
      });

    std::ofstream ofs(temp_path, std::ios::binary | std::ios::noreplace);
    if (!ofs)
    {
      return std::unexpected(
        std::format("Failed to write {}. Open tmp file failed.\n", util::to_string(key)));
    }

    write_(ofs, magic_);
    write_(ofs, version_);
    write_(ofs, value);
    write_(ofs, hash(value).bytes);

    ofs.close();
    if (!ofs)
    {
      return std::unexpected(
        std::format("Failed to write {}. Write to tmp file failed.\n", util::to_string(key)));
    }

    std::error_code ec;
    std::filesystem::rename(temp_path, dest_path, ec);
    if (ec)
    {
      return std::unexpected(
        std::format("Failed to write {}. Rename tmp file failed.\n", util::to_string(key)));
    }

    return {};
  }

  [[nodiscard]] std::optional<std::vector<std::byte>> read(Hash_value key) const override
  {
    std::filesystem::path path = cache_dir_ / bucket_strategy_.relative_path(key);

    std::ifstream ifs(path, std::ios::binary | std::ios::ate);
    if (!ifs.is_open() || ifs.fail())
    {
      return std::nullopt;
    }

    const auto file_size = ifs.tellg();
    ifs.seekg(0, std::ios::beg);

    std::array<std::byte, 4> magic{};
    uint32_t version = std::numeric_limits<uint32_t>::max();
    util::Hash_value payload_hash{};
    const auto header_footer_size = sizeof(magic) + sizeof(version) + sizeof(payload_hash);

    if (file_size < static_cast<std::streamsize>(header_footer_size))
    {
      // Inadequate file size
      return std::nullopt;
    }

    read_(ifs, magic);
    read_(ifs, version);

    if (!ifs || magic != magic_)
    {
      // Invalid content
      return std::nullopt;
    }

    if (version != version_)
    {
      return {};
    }

    const auto payload_size = static_cast<size_t>(file_size) - header_footer_size;
    std::vector<std::byte> payload(payload_size);
    read_(ifs, payload);
    read_(ifs, payload_hash.bytes);

    if (!ifs)
    {
      // Failed to read
      return std::nullopt;
    }

    if (hash(payload.data(), payload.size()) != payload_hash)
    {
      // Corrupted file
      return std::nullopt;
    }

    // update file mtime to mark it used
    bool do_touch = true;
    const auto now = std::filesystem::file_time_type::clock::now();
    if (std::chrono::seconds(0) < bucket_strategy_.mtime_threshold())
    {
      std::error_code ec;
      const auto mtime = last_write_time(path, ec);
      if (ec || now - mtime <
                  bucket_strategy_.mtime_threshold())
      {
        do_touch = false;
      }
    }
    if (do_touch)
    {
      std::error_code ec;
      last_write_time(path, now, ec);
    }

    return payload;
  }

private:
  std::mt19937& random_()
  {
    static thread_local std::mt19937 gen(std::random_device{}());
    return gen;
  }

  void occasional_cleanup_(const std::filesystem::path& bucket_dir, size_t value_size)
  {
    const size_t bucket_max_bytes = max_bytes_ / bucket_strategy_.bucket_count();
    const size_t headroom = (bucket_max_bytes * 15U) / 100U; // 15% headroom

    assert(value_size < bucket_max_bytes);

    // Only proceed randomly such that we expect it to happen on average once after we have written enough bytes to fill
    // half of the headroom.
    const double prob = static_cast<double>(value_size) /
                        (0.5 * static_cast<double>(headroom));
    if (prob < std::uniform_real_distribution<double>{}(random_()))
    {
      return;
    }

    std::error_code ec;
    std::filesystem::directory_iterator it(bucket_dir,
                                           std::filesystem::directory_options::skip_permission_denied,
                                           ec);
    if (ec)
    {
      // TODO: what to do here?
      return;
    }

    struct CacheEntry
    {
      std::filesystem::path path;
      std::filesystem::file_time_type mtime;
      size_t size;
    };
    std::vector<CacheEntry> entries;
    constexpr size_t reasonable_expected_size = 1024;
    entries.reserve(reasonable_expected_size);

    const auto now = std::filesystem::file_time_type::clock::now();

    size_t bucket_bytes = 0;
    for (const auto& dir_entry : it)
    {
      if (!dir_entry.is_regular_file(ec) || ec)
      {
        ec.clear();
        continue;
      }

      const auto mtime = dir_entry.last_write_time(ec);
      if (ec)
      {
        ec.clear();
        continue;
      }

      // Remove orphaned *.tmp files left behind by crashed processes
      if (dir_entry.path().filename().string().ends_with(".tmp"))
      {
        constexpr std::chrono::hours stale_tmp_age = std::chrono::hours{24};
        if (stale_tmp_age < now - mtime)
        {
          std::filesystem::remove(dir_entry.path(), ec);
          ec.clear();
        }
        continue;
      }

      const size_t file_size = dir_entry.file_size(ec);
      if (ec)
      {
        ec.clear();
        continue;
      }

      bucket_bytes += file_size;

      entries.emplace_back(dir_entry.path().lexically_relative(cache_dir_), mtime, file_size);
    }

    if (bucket_bytes <= bucket_max_bytes)
    {
      return;
    }

    std::ranges::sort(entries, {}, &CacheEntry::mtime);

    for (const auto& entry : entries)
    {
      if (std::filesystem::remove(entry.path, ec) || ec == std::errc::no_such_file_or_directory)
      {
        bucket_bytes -= std::min(bucket_bytes, entry.size);
      }

      if (bucket_bytes + value_size + headroom <= bucket_max_bytes)
      {
        break;
      }
    }
  }

  std::filesystem::path cache_dir_;
  Bucket_strategy bucket_strategy_;
  size_t max_bytes_;
};

class Composite_store : public Key_value_store
{
public:
  explicit Composite_store(File_store l1, File_store l2) :
    l1_(std::move(l1)),
    l2_(std::move(l2))
  {
  }

  [[nodiscard]] std::optional<std::vector<std::byte>> read(Hash_value key) const override
  {
    if (auto result = l1_.read(key))
    {
      return result;
    }

    auto result = l2_.read(key);

    if (result)
    {
      std::ignore = l1_.write(key, *result);
    }

    return result;
  }

  std::expected<void, std::string> write(Hash_value key, std::span<const std::byte> value) override
  {
    const auto result = l1_.write(key, value);
    std::ignore = l2_.write(key, value);
    return result;
  }

private:
  mutable File_store l1_;
  File_store l2_;
};

constexpr size_t one_gib{1024 * 1024 * 1024};
} // namespace

std::unique_ptr<Key_value_store> single_layer_key_value_store(std::filesystem::path dir,
                                                              double size_gib)
{
  return std::make_unique<File_store>(std::move(dir),
                                      Bucket_strategy{2, 0, std::chrono::seconds(0)},
                                      static_cast<size_t>(size_gib * one_gib));
}

std::unique_ptr<Key_value_store> double_layer_key_value_store(std::filesystem::path l1_dir,
                                                              double l1_size_gib,
                                                              std::filesystem::path l2_dir,
                                                              double l2_size_gib)
{
  return std::make_unique<Composite_store>(
    File_store(std::move(l1_dir),
               Bucket_strategy{2, 0, std::chrono::seconds(0)},
               static_cast<size_t>(l1_size_gib * one_gib)),
    File_store(std::move(l2_dir),
               Bucket_strategy{2, 1, std::chrono::hours(4)},
               static_cast<size_t>(l2_size_gib * one_gib)));
}
} // namespace util
