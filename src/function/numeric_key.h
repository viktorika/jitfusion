/*
 * @Author: victorika
 * @Date: 2026-12-10 10:47:44
 * @Last Modified by:   victorika
 * @Last Modified time: 2026-12-10 10:47:44
 */
#pragma once

#include <cmath>
#include <cstddef>
#include <functional>
#include <type_traits>

namespace jitfusion {

// Hash-based list operations treat all NaNs as one key, unlike scalar ==.
template <typename T>
struct FloatingKeyHash {
  std::size_t operator()(T value) const noexcept { return std::isnan(value) ? std::size_t{0} : std::hash<T>{}(value); }
};

template <typename T>
struct FloatingKeyEqual {
  bool operator()(T left, T right) const noexcept { return left == right || (std::isnan(left) && std::isnan(right)); }
};

template <typename T>
using NumericKeyHash = std::conditional_t<std::is_floating_point_v<T>, FloatingKeyHash<T>, std::hash<T>>;

template <typename T>
using NumericKeyEqual = std::conditional_t<std::is_floating_point_v<T>, FloatingKeyEqual<T>, std::equal_to<>>;

}  // namespace jitfusion
