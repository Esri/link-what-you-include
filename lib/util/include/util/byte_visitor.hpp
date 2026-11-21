// Copyright (c) 2025 Environmental Systems Research Institute, Inc.
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <util/hash.hpp>

#include <bit>
#include <cstdint>
#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace util
{
template <typename T>
concept Byte_source_visitor = requires(T obj, std::span<std::byte> span, size_t size) {
  obj(span);
  obj.set_error();
  { obj.can_read(size) } -> std::convertible_to<bool>;
  { T::is_source } -> std::convertible_to<bool>;
} && (T::is_source == true);

template <typename T>
concept Byte_sink_visitor = requires(T obj, std::span<const std::byte> s) {
  obj(s);
  { T::is_source } -> std::convertible_to<bool>;
} && (T::is_source == false);

template <typename V>
concept Byte_visitor = Byte_source_visitor<V> || Byte_sink_visitor<V>;

// integers
template <typename T>
  requires(std::is_integral_v<T>)
void visit(Byte_sink_visitor auto& v, T value)
{
  if constexpr (std::endian::native == std::endian::big)
  {
    value = std::byteswap(value);
  }
  v(std::as_bytes(std::span(&value, 1)));
}

template <typename T>
  requires(std::is_integral_v<T>)
void visit(Byte_source_visitor auto& v, T& value)
{
  v(std::as_writable_bytes(std::span(&value, 1)));

  if constexpr (std::endian::native == std::endian::big)
  {
    value = std::byteswap(value);
  }
}

// string
template <typename T>
  requires(std::is_convertible_v<T, std::string_view>)
void visit(Byte_sink_visitor auto& v, T&& value)
{
  const std::string_view view{
    std::forward<T>(value)}; // NOLINT(cppcoreguidelines-pro-bounds-array-to-pointer-decay)
  const auto length = static_cast<uint64_t>(view.size());
  v(length);
  if (0U < length)
  {
    v(std::as_bytes(std::span(view.data(), view.size())));
  }
}

inline void visit(Byte_source_visitor auto& v, std::string& value)
{
  uint64_t length = 0;
  v(length);
  if (!v)
  {
    return;
  }

  if (!v.can_read(static_cast<size_t>(length)))
  {
    v.set_error();
    return;
  }

  if (0 < length)
  {
    std::string str(static_cast<size_t>(length), '\0');
    v(std::as_writable_bytes(std::span(str.data(), str.size())));
    value.swap(str);
  }
}

// path
inline void visit(Byte_sink_visitor auto& v, const std::filesystem::path& path)
{
  v(path.string());
}

inline void visit(Byte_source_visitor auto& v, std::filesystem::path& path)
{
  std::string str;
  v(str);
  if (v)
  {
    path = str;
  }
}

// tuple like
template <typename T>
  requires requires { typename std::tuple_size<std::remove_cvref_t<T>>::type; }
void visit(Byte_visitor auto& v, T&& value)
{
  std::apply(
    [&v](auto&&... elems)
    {
      (visit(v, elems), ...);
    },
    value);
}

// Standard Containers (vector, string, list, deque, set, map, unordered_map, etc.)

template <typename T>
concept Visitable_container =
  std::regular<T> && std::swappable<T> && requires(T a, const T b) {
    typename T::value_type;
    typename T::iterator;
    typename T::const_iterator;
    typename T::size_type;

    requires std::default_initializable<typename T::value_type>;
    requires std::destructible<typename T::value_type>;
    requires std::forward_iterator<typename T::iterator>;
    requires std::forward_iterator<typename T::const_iterator>;
    requires std::unsigned_integral<typename T::size_type>;

    { a.begin() } -> std::same_as<typename T::iterator>;
    { a.end() } -> std::same_as<typename T::iterator>;
    { b.begin() } -> std::same_as<typename T::const_iterator>;
    { b.end() } -> std::same_as<typename T::const_iterator>;
    { b.empty() } -> std::convertible_to<bool>;
    { b.size() } -> std::same_as<typename T::size_type>;
  };

template <typename T>
concept Associative_container = Visitable_container<T> && requires {
  typename T::key_type;
  typename T::mapped_type;
};

template <typename T>
concept Set_container = Visitable_container<T> && !Associative_container<T> &&
                        requires { typename T::key_type; };

template <Visitable_container T>
void visit(Byte_sink_visitor auto& v, const T& value)
{
  v(static_cast<uint64_t>(value.size()));
  for (const auto& e : value)
  {
    v(e);
  }
}

template <Visitable_container T>
void visit(Byte_source_visitor auto& v, T& container)
{
  using Container = std::remove_cvref_t<T>;

  uint64_t length = 0U;
  v(length);
  if (!v || !v.can_read(length))
  {
    return;
  }
  const auto size = static_cast<size_t>(length);

  Container out;

  if constexpr (requires(Container& c, size_t n) { c.reserve(n); })
  {
    out.reserve(size);
  }

  // Maps (std::map, std::unordered_map, std::multimap)
  if constexpr (Associative_container<Container>)
  {
    using KeyT = std::remove_const_t<typename Container::key_type>;
    using ValueT = typename Container::mapped_type;
    for (size_t i = 0; i < size; ++i)
    {
      KeyT key;
      v(key);
      ValueT value;
      v(value);
      out.emplace(std::move(key), std::move(value));
    }
  }
  // Sets (std::set, std::unordered_set, std::multiset)
  else if constexpr (Set_container<Container>)
  {
    using KeyT = std::remove_const_t<typename Container::key_type>;
    for (size_t i = 0; i < size; ++i)
    {
      KeyT key;
      v(key);
      out.emplace(std::move(key));
    }
  }
  // Sequence containers (std::vector, std::list, std::deque)
  else
  {
    using ValueT = Container::value_type;
    for (size_t i = 0; i < size; ++i)
    {
      ValueT value;
      v(value);
      out.emplace_back(std::move(value));
    }
  }

  container.swap(out);
}

// util::Hash_value
template <class T>
  requires std::same_as<std::remove_cvref_t<T>, Hash_value>
void visit(util::Byte_visitor auto& v, T&& value)
{
  v(std::forward_like<T>(value.bytes));
}

} // namespace util
