/*
 * @Author: victorika
 * @Date: 2026-12-10 10:47:24
 * @Last Modified by:   victorika
 * @Last Modified time: 2026-12-10 10:47:24
 */
#pragma once

#include <charconv>
#include <system_error>
#include <type_traits>

#include "type.h"

namespace jitfusion {

template <typename T>
std::errc ParseStringToInteger(StringStruct input, T* value) {
  static_assert(std::is_integral_v<T>);
  if (input.len == 0) {
    return std::errc::invalid_argument;
  }

  const char* end = input.data + input.len;
  const auto [ptr, ec] = std::from_chars(input.data, end, *value);
  if (ec != std::errc{}) {
    return ec;
  }
  return ptr == end ? std::errc{} : std::errc::invalid_argument;
}

inline const char* StringToIntegerErrorMessage(std::errc error) {
  return error == std::errc::result_out_of_range ? "string-to-integer cast is out of range"
                                                 : "invalid string-to-integer cast";
}

}  // namespace jitfusion
