/*
 * @Author: victorika
 * @Date: 2026-12-29 10:00:00
 * @Last Modified by: victorika
 * @Last Modified time: 2026-12-29 10:00:00
 */
#pragma once

#include <cstddef>
#include <functional>

namespace jitfusion {

// Returns `seed` with the hash of `value` mixed in, using the classic
// boost::hash_combine formula (Boost 1.33, after Hoad and Zobel). Fine for hash
// tables, which compare keys for equality anyway; not a strong hash.
template <typename T>
[[nodiscard]] std::size_t HashCombine(std::size_t seed, const T& value) {
  return seed ^ (std::hash<T>{}(value) + 0x9e3779b9 + (seed << 6) + (seed >> 2));
}

}  // namespace jitfusion
