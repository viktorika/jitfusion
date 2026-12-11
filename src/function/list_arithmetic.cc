/*
 * @Author: victorika
 * @Date: 2026-02-09 14:30:21
 * @Last Modified by: victorika
 * @Last Modified time: 2026-12-11 17:29:45
 */
#include <cmath>
#include <cstring>
#include <type_traits>
#include "exec_engine.h"
#include "function_init.h"
#include "function_registry.h"
#include "status.h"
#include "type.h"

#ifdef HAS_XSIMD
#  include <xsimd/xsimd.hpp>
namespace xs = xsimd;
#endif

namespace jitfusion {

namespace {

template <typename ListType>
ListType ListAdd(ListType a, typename ListType::CElementType b, void *exec_context) {
  auto *exec_ctx = reinterpret_cast<ExecContext *>(exec_context);
  ListType result;
  result.data = reinterpret_cast<typename ListType::CElementType *>(
      exec_ctx->arena.Allocate((a.len) * sizeof(typename ListType::CElementType)));
  result.len = a.len;
  for (uint64_t i = 0; i < a.len; i++) {
    result.data[i] = a.data[i] + b;
  }
  return result;
}

template <typename ListType>
ListType ListAddList(ListType a, ListType b, void *exec_context) {
  auto *exec_ctx = reinterpret_cast<ExecContext *>(exec_context);
  if (a.len != b.len) {
    exec_ctx->AddError("ListAddList: lhs and rhs len mismatch, lhs len: " + std::to_string(a.len) +
                       ", rhs len: " + std::to_string(b.len));
    return {nullptr, 0};
  }
  ListType result;
  result.len = a.len;
  result.data = reinterpret_cast<typename ListType::CElementType *>(
      exec_ctx->arena.Allocate((result.len) * sizeof(typename ListType::CElementType)));
#ifdef HAS_XSIMD
  using batch_type = xs::batch<typename ListType::CElementType, xs::default_arch>;
  constexpr std::size_t kBatchSize = batch_type::size;
  auto vec_size = result.len - (result.len % kBatchSize);
  for (std::size_t i = 0; i < vec_size; i += kBatchSize) {
    auto a_vec = batch_type::load_unaligned(a.data + i);
    auto b_vec = batch_type::load_unaligned(b.data + i);
    auto add_vec = a_vec + b_vec;
    add_vec.store_unaligned(result.data + i);
  }
  for (std::size_t i = vec_size; i < result.len; ++i) {
    result.data[i] = a.data[i] + b.data[i];
  }
#else
  for (uint64_t i = 0; i < result.len; i++) {
    result.data[i] = a.data[i] + b.data[i];
  }
#endif
  return result;
}

template <typename ListType>
ListType ListSub(ListType a, typename ListType::CElementType b, void *exec_context) {
  auto *exec_ctx = reinterpret_cast<ExecContext *>(exec_context);
  ListType result;
  result.data = reinterpret_cast<typename ListType::CElementType *>(
      exec_ctx->arena.Allocate((a.len) * sizeof(typename ListType::CElementType)));
  result.len = a.len;
  for (uint64_t i = 0; i < a.len; i++) {
    result.data[i] = a.data[i] - b;
  }
  return result;
}

template <typename ListType>
ListType ListSubList(ListType a, ListType b, void *exec_context) {
  auto *exec_ctx = reinterpret_cast<ExecContext *>(exec_context);
  if (a.len != b.len) {
    exec_ctx->AddError("ListSubList: lhs and rhs len mismatch, lhs len: " + std::to_string(a.len) +
                       ", rhs len: " + std::to_string(b.len));
    return {nullptr, 0};
  }
  ListType result;
  result.len = a.len;
  result.data = reinterpret_cast<typename ListType::CElementType *>(
      exec_ctx->arena.Allocate((result.len) * sizeof(typename ListType::CElementType)));
#ifdef HAS_XSIMD
  using batch_type = xs::batch<typename ListType::CElementType, xs::default_arch>;
  constexpr std::size_t kBatchSize = batch_type::size;
  auto vec_size = result.len - (result.len % kBatchSize);
  for (std::size_t i = 0; i < vec_size; i += kBatchSize) {
    auto a_vec = batch_type::load_unaligned(a.data + i);
    auto b_vec = batch_type::load_unaligned(b.data + i);
    auto add_vec = a_vec - b_vec;
    add_vec.store_unaligned(result.data + i);
  }
  for (std::size_t i = vec_size; i < result.len; ++i) {
    result.data[i] = a.data[i] - b.data[i];
  }
#else
  for (uint64_t i = 0; i < result.len; i++) {
    result.data[i] = a.data[i] - b.data[i];
  }
#endif
  return result;
}

template <typename ListType>
ListType ListMul(ListType a, typename ListType::CElementType b, void *exec_context) {
  auto *exec_ctx = reinterpret_cast<ExecContext *>(exec_context);
  ListType result;
  result.data = reinterpret_cast<typename ListType::CElementType *>(
      exec_ctx->arena.Allocate((a.len) * sizeof(typename ListType::CElementType)));
  result.len = a.len;
  for (uint64_t i = 0; i < a.len; i++) {
    result.data[i] = a.data[i] * b;
  }
  return result;
}

template <typename ListType>
ListType ListMulList(ListType a, ListType b, void *exec_context) {
  auto *exec_ctx = reinterpret_cast<ExecContext *>(exec_context);
  if (a.len != b.len) {
    exec_ctx->AddError("ListMulList: lhs and rhs len mismatch, lhs len: " + std::to_string(a.len) +
                       ", rhs len: " + std::to_string(b.len));
    return {nullptr, 0};
  }
  ListType result;
  result.len = a.len;
  result.data = reinterpret_cast<typename ListType::CElementType *>(
      exec_ctx->arena.Allocate((result.len) * sizeof(typename ListType::CElementType)));
#ifdef HAS_XSIMD
  using batch_type = xs::batch<typename ListType::CElementType, xs::default_arch>;
  constexpr std::size_t kBatchSize = batch_type::size;
  auto vec_size = result.len - (result.len % kBatchSize);
  for (std::size_t i = 0; i < vec_size; i += kBatchSize) {
    auto a_vec = batch_type::load_unaligned(a.data + i);
    auto b_vec = batch_type::load_unaligned(b.data + i);
    auto add_vec = a_vec * b_vec;
    add_vec.store_unaligned(result.data + i);
  }
  for (std::size_t i = vec_size; i < result.len; ++i) {
    result.data[i] = a.data[i] * b.data[i];
  }
#else
  for (uint64_t i = 0; i < result.len; i++) {
    result.data[i] = a.data[i] * b.data[i];
  }
#endif
  return result;
}

template <typename ListType>
ListType ListDiv(ListType a, typename ListType::CElementType b, void *exec_context) {
  auto *exec_ctx = reinterpret_cast<ExecContext *>(exec_context);
  ListType result;
  result.data = reinterpret_cast<typename ListType::CElementType *>(
      exec_ctx->arena.Allocate((a.len) * sizeof(typename ListType::CElementType)));
  result.len = a.len;
  for (uint64_t i = 0; i < a.len; i++) {
    result.data[i] = a.data[i] / b;
  }
  return result;
}

template <typename ListType>
ListType ListDivList(ListType a, ListType b, void *exec_context) {
  auto *exec_ctx = reinterpret_cast<ExecContext *>(exec_context);
  if (a.len != b.len) {
    exec_ctx->AddError("ListDivList: lhs and rhs len mismatch, lhs len: " + std::to_string(a.len) +
                       ", rhs len: " + std::to_string(b.len));
    return {nullptr, 0};
  }
  ListType result;
  result.len = a.len;
  result.data = reinterpret_cast<typename ListType::CElementType *>(
      exec_ctx->arena.Allocate((result.len) * sizeof(typename ListType::CElementType)));
#ifdef HAS_XSIMD
  using batch_type = xs::batch<typename ListType::CElementType, xs::default_arch>;
  constexpr std::size_t kBatchSize = batch_type::size;
  auto vec_size = result.len - (result.len % kBatchSize);
  for (std::size_t i = 0; i < vec_size; i += kBatchSize) {
    auto a_vec = batch_type::load_unaligned(a.data + i);
    auto b_vec = batch_type::load_unaligned(b.data + i);
    auto add_vec = a_vec / b_vec;
    add_vec.store_unaligned(result.data + i);
  }
  for (std::size_t i = vec_size; i < result.len; ++i) {
    result.data[i] = a.data[i] / b.data[i];
  }
#else
  for (uint64_t i = 0; i < result.len; i++) {
    result.data[i] = a.data[i] / b.data[i];
  }
#endif
  return result;
}

template <typename ListType>
ListType ListMod(ListType a, typename ListType::CElementType b, void *exec_context) {
  auto *exec_ctx = reinterpret_cast<ExecContext *>(exec_context);
  ListType result;
  result.data = reinterpret_cast<typename ListType::CElementType *>(
      exec_ctx->arena.Allocate((a.len) * sizeof(typename ListType::CElementType)));
  result.len = a.len;
  for (uint64_t i = 0; i < a.len; i++) {
    result.data[i] = a.data[i] % b;
  }
  return result;
}

template <typename ListType>
ListType ListModList(ListType a, ListType b, void *exec_context) {
  auto *exec_ctx = reinterpret_cast<ExecContext *>(exec_context);
  if (a.len != b.len) {
    exec_ctx->AddError("ListModList: lhs and rhs len mismatch, lhs len: " + std::to_string(a.len) +
                       ", rhs len: " + std::to_string(b.len));
    return {nullptr, 0};
  }
  ListType result;
  result.len = a.len;
  result.data = reinterpret_cast<typename ListType::CElementType *>(
      exec_ctx->arena.Allocate((result.len) * sizeof(typename ListType::CElementType)));
#ifdef HAS_XSIMD
  using batch_type = xs::batch<typename ListType::CElementType, xs::default_arch>;
  constexpr std::size_t kBatchSize = batch_type::size;
  auto vec_size = result.len - (result.len % kBatchSize);
  for (std::size_t i = 0; i < vec_size; i += kBatchSize) {
    auto a_vec = batch_type::load_unaligned(a.data + i);
    auto b_vec = batch_type::load_unaligned(b.data + i);
    auto add_vec = a_vec % b_vec;
    add_vec.store_unaligned(result.data + i);
  }
  for (std::size_t i = vec_size; i < result.len; ++i) {
    result.data[i] = a.data[i] % b.data[i];
  }
#else
  for (uint64_t i = 0; i < result.len; i++) {
    result.data[i] = a.data[i] % b.data[i];
  }
#endif
  return result;
}

template <typename ListType>
ListType ListBitwiseAnd(ListType a, typename ListType::CElementType b, void *exec_context) {
  auto *exec_ctx = reinterpret_cast<ExecContext *>(exec_context);
  ListType result;
  result.data = reinterpret_cast<typename ListType::CElementType *>(
      exec_ctx->arena.Allocate((a.len) * sizeof(typename ListType::CElementType)));
  result.len = a.len;
  for (uint64_t i = 0; i < a.len; i++) {
    result.data[i] = a.data[i] & b;
  }
  return result;
}

template <typename ListType>
ListType ListBitwiseAndList(ListType a, ListType b, void *exec_context) {
  auto *exec_ctx = reinterpret_cast<ExecContext *>(exec_context);
  if (a.len != b.len) {
    exec_ctx->AddError("ListBitwiseAndList: lhs and rhs len mismatch, lhs len: " + std::to_string(a.len) +
                       ", rhs len: " + std::to_string(b.len));
    return {nullptr, 0};
  }
  ListType result;
  result.len = a.len;
  result.data = reinterpret_cast<typename ListType::CElementType *>(
      exec_ctx->arena.Allocate((result.len) * sizeof(typename ListType::CElementType)));
#ifdef HAS_XSIMD
  using batch_type = xs::batch<typename ListType::CElementType, xs::default_arch>;
  constexpr std::size_t kBatchSize = batch_type::size;
  auto vec_size = result.len - (result.len % kBatchSize);
  for (std::size_t i = 0; i < vec_size; i += kBatchSize) {
    auto a_vec = batch_type::load_unaligned(a.data + i);
    auto b_vec = batch_type::load_unaligned(b.data + i);
    auto add_vec = a_vec & b_vec;
    add_vec.store_unaligned(result.data + i);
  }
  for (std::size_t i = vec_size; i < result.len; ++i) {
    result.data[i] = a.data[i] & b.data[i];
  }
#else
  for (uint64_t i = 0; i < result.len; i++) {
    result.data[i] = a.data[i] & b.data[i];
  }
#endif
  return result;
}

template <typename ListType>
ListType ListBitwiseOr(ListType a, typename ListType::CElementType b, void *exec_context) {
  auto *exec_ctx = reinterpret_cast<ExecContext *>(exec_context);
  ListType result;
  result.data = reinterpret_cast<typename ListType::CElementType *>(
      exec_ctx->arena.Allocate((a.len) * sizeof(typename ListType::CElementType)));
  result.len = a.len;
  for (uint64_t i = 0; i < a.len; i++) {
    result.data[i] = a.data[i] | b;
  }
  return result;
}

template <typename ListType>
ListType ListBitwiseOrList(ListType a, ListType b, void *exec_context) {
  auto *exec_ctx = reinterpret_cast<ExecContext *>(exec_context);
  if (a.len != b.len) {
    exec_ctx->AddError("ListBitwiseOrList: lhs and rhs len mismatch, lhs len: " + std::to_string(a.len) +
                       ", rhs len: " + std::to_string(b.len));
    return {nullptr, 0};
  }
  ListType result;
  result.len = a.len;
  result.data = reinterpret_cast<typename ListType::CElementType *>(
      exec_ctx->arena.Allocate((result.len) * sizeof(typename ListType::CElementType)));
#ifdef HAS_XSIMD
  using batch_type = xs::batch<typename ListType::CElementType, xs::default_arch>;
  constexpr std::size_t kBatchSize = batch_type::size;
  auto vec_size = result.len - (result.len % kBatchSize);
  for (std::size_t i = 0; i < vec_size; i += kBatchSize) {
    auto a_vec = batch_type::load_unaligned(a.data + i);
    auto b_vec = batch_type::load_unaligned(b.data + i);
    auto add_vec = a_vec | b_vec;
    add_vec.store_unaligned(result.data + i);
  }
  for (std::size_t i = vec_size; i < result.len; ++i) {
    result.data[i] = a.data[i] | b.data[i];
  }
#else
  for (uint64_t i = 0; i < result.len; i++) {
    result.data[i] = a.data[i] | b.data[i];
  }
#endif
  return result;
}

template <typename ListType>
ListType ListBitwiseXor(ListType a, typename ListType::CElementType b, void *exec_context) {
  auto *exec_ctx = reinterpret_cast<ExecContext *>(exec_context);
  ListType result;
  result.data = reinterpret_cast<typename ListType::CElementType *>(
      exec_ctx->arena.Allocate((a.len) * sizeof(typename ListType::CElementType)));
  result.len = a.len;
  for (uint64_t i = 0; i < a.len; i++) {
    result.data[i] = a.data[i] ^ b;
  }
  return result;
}

template <typename ListType>
ListType ListBitwiseXorList(ListType a, ListType b, void *exec_context) {
  auto *exec_ctx = reinterpret_cast<ExecContext *>(exec_context);
  if (a.len != b.len) {
    exec_ctx->AddError("ListBitwiseXorList: lhs and rhs len mismatch, lhs len: " + std::to_string(a.len) +
                       ", rhs len: " + std::to_string(b.len));
    return {nullptr, 0};
  }
  ListType result;
  result.len = a.len;
  result.data = reinterpret_cast<typename ListType::CElementType *>(
      exec_ctx->arena.Allocate((result.len) * sizeof(typename ListType::CElementType)));
#ifdef HAS_XSIMD
  using batch_type = xs::batch<typename ListType::CElementType, xs::default_arch>;
  constexpr std::size_t kBatchSize = batch_type::size;
  auto vec_size = result.len - (result.len % kBatchSize);
  for (std::size_t i = 0; i < vec_size; i += kBatchSize) {
    auto a_vec = batch_type::load_unaligned(a.data + i);
    auto b_vec = batch_type::load_unaligned(b.data + i);
    auto add_vec = a_vec ^ b_vec;
    add_vec.store_unaligned(result.data + i);
  }
  for (std::size_t i = vec_size; i < result.len; ++i) {
    result.data[i] = a.data[i] ^ b.data[i];
  }
#else
  for (uint64_t i = 0; i < result.len; i++) {
    result.data[i] = a.data[i] ^ b.data[i];
  }
#endif
  return result;
}

template <typename ListType, typename ResultType>
ResultType ListExp(ListType a, void *exec_context) {
  auto *exec_ctx = reinterpret_cast<ExecContext *>(exec_context);
  ResultType result;
  result.data = reinterpret_cast<typename ResultType::CElementType *>(
      exec_ctx->arena.Allocate((a.len) * sizeof(typename ResultType::CElementType)));
  result.len = a.len;
#ifdef HAS_XSIMD
  using batch_type = xs::batch<typename ResultType::CElementType, xs::default_arch>;
  constexpr std::size_t kBatchSize = batch_type::size;
  const auto limit = xs::constants::maxlog<batch_type>();
  auto vec_size = a.len - (a.len % kBatchSize);
  for (std::size_t i = 0; i < vec_size; i += kBatchSize) {
    auto a_vec = batch_type::load_unaligned(a.data + i);
    batch_type exp_vec;
    if (xs::all(xs::abs(a_vec) <= limit)) {
      exp_vec = xs::exp(a_vec);
    } else {
      // Bound inputs before xsimd's internal floating-point-to-integer conversion.
      const auto nan = xs::isnan(a_vec);
      auto bounded = xs::min(xs::max(a_vec, -limit), limit);
      bounded = xs::select(nan, batch_type(0), bounded);
      exp_vec = xs::exp(bounded);
      exp_vec = xs::select(nan, a_vec, exp_vec);
    }
    exp_vec.store_unaligned(result.data + i);
  }
  for (std::size_t i = vec_size; i < a.len; ++i) {
    result.data[i] = std::exp(a.data[i]);
  }
#else
  for (uint64_t i = 0; i < a.len; i++) {
    result.data[i] = std::exp(a.data[i]);
  }
#endif
  return result;
}

template <typename ListType, typename ResultType>
ResultType ListLog(ListType a, void *exec_context) {
  auto *exec_ctx = reinterpret_cast<ExecContext *>(exec_context);
  ResultType result;
  result.data = reinterpret_cast<typename ResultType::CElementType *>(
      exec_ctx->arena.Allocate((a.len) * sizeof(typename ResultType::CElementType)));
  result.len = a.len;
#ifdef HAS_XSIMD
  using batch_type = xs::batch<typename ResultType::CElementType, xs::default_arch>;
  constexpr std::size_t kBatchSize = batch_type::size;
  auto vec_size = a.len - (a.len % kBatchSize);
  for (std::size_t i = 0; i < vec_size; i += kBatchSize) {
    auto a_vec = batch_type::load_unaligned(a.data + i);
    auto log_vec = xs::log(a_vec);
    log_vec.store_unaligned(result.data + i);
  }
  for (std::size_t i = vec_size; i < a.len; ++i) {
    result.data[i] = std::log(a.data[i]);
  }
#else
  for (uint64_t i = 0; i < a.len; i++) {
    result.data[i] = std::log(a.data[i]);
  }
#endif
  return result;
}

template <typename ListType, typename ResultType>
ResultType ListLog2(ListType a, void *exec_context) {
  auto *exec_ctx = reinterpret_cast<ExecContext *>(exec_context);
  ResultType result;
  result.data = reinterpret_cast<typename ResultType::CElementType *>(
      exec_ctx->arena.Allocate((a.len) * sizeof(typename ResultType::CElementType)));
  result.len = a.len;
#ifdef HAS_XSIMD
  using batch_type = xs::batch<typename ResultType::CElementType, xs::default_arch>;
  constexpr std::size_t kBatchSize = batch_type::size;
  auto vec_size = a.len - (a.len % kBatchSize);
  for (std::size_t i = 0; i < vec_size; i += kBatchSize) {
    auto a_vec = batch_type::load_unaligned(a.data + i);
    auto log_vec = xs::log2(a_vec);
    log_vec.store_unaligned(result.data + i);
  }
  for (std::size_t i = vec_size; i < a.len; ++i) {
    result.data[i] = std::log2(a.data[i]);
  }
#else
  for (uint64_t i = 0; i < a.len; i++) {
    result.data[i] = std::log2(a.data[i]);
  }
#endif
  return result;
}

template <typename ListType, typename ResultType>
ResultType ListLog10(ListType a, void *exec_context) {
  auto *exec_ctx = reinterpret_cast<ExecContext *>(exec_context);
  ResultType result;
  result.data = reinterpret_cast<typename ResultType::CElementType *>(
      exec_ctx->arena.Allocate((a.len) * sizeof(typename ResultType::CElementType)));
  result.len = a.len;
#ifdef HAS_XSIMD
  using batch_type = xs::batch<typename ResultType::CElementType, xs::default_arch>;
  constexpr std::size_t kBatchSize = batch_type::size;
  auto vec_size = a.len - (a.len % kBatchSize);
  for (std::size_t i = 0; i < vec_size; i += kBatchSize) {
    auto a_vec = batch_type::load_unaligned(a.data + i);
    auto log_vec = xs::log10(a_vec);
    log_vec.store_unaligned(result.data + i);
  }
  for (std::size_t i = vec_size; i < a.len; ++i) {
    result.data[i] = std::log10(a.data[i]);
  }
#else
  for (uint64_t i = 0; i < a.len; i++) {
    result.data[i] = std::log10(a.data[i]);
  }
#endif
  return result;
}

template <typename ListType>
ListType ListCeil(ListType a, void *exec_context) {
  auto *exec_ctx = reinterpret_cast<ExecContext *>(exec_context);
  ListType result;
  result.data = reinterpret_cast<typename ListType::CElementType *>(
      exec_ctx->arena.Allocate((a.len) * sizeof(typename ListType::CElementType)));
  result.len = a.len;
#ifdef HAS_XSIMD
  using batch_type = xs::batch<typename ListType::CElementType, xs::default_arch>;
  constexpr std::size_t kBatchSize = batch_type::size;
  auto vec_size = a.len - (a.len % kBatchSize);
  for (std::size_t i = 0; i < vec_size; i += kBatchSize) {
    auto a_vec = batch_type::load_unaligned(a.data + i);
    auto log_vec = xs::ceil(a_vec);
    log_vec.store_unaligned(result.data + i);
  }
  for (std::size_t i = vec_size; i < a.len; ++i) {
    result.data[i] = std::ceil(a.data[i]);
  }
#else
  for (uint64_t i = 0; i < a.len; i++) {
    result.data[i] = std::ceil(a.data[i]);
  }
#endif
  return result;
}

template <typename ListType>
ListType ListFloor(ListType a, void *exec_context) {
  auto *exec_ctx = reinterpret_cast<ExecContext *>(exec_context);
  ListType result;
  result.data = reinterpret_cast<typename ListType::CElementType *>(
      exec_ctx->arena.Allocate((a.len) * sizeof(typename ListType::CElementType)));
  result.len = a.len;
#ifdef HAS_XSIMD
  using batch_type = xs::batch<typename ListType::CElementType, xs::default_arch>;
  constexpr std::size_t kBatchSize = batch_type::size;
  auto vec_size = a.len - (a.len % kBatchSize);
  for (std::size_t i = 0; i < vec_size; i += kBatchSize) {
    auto a_vec = batch_type::load_unaligned(a.data + i);
    auto log_vec = xs::floor(a_vec);
    log_vec.store_unaligned(result.data + i);
  }
  for (std::size_t i = vec_size; i < a.len; ++i) {
    result.data[i] = std::floor(a.data[i]);
  }
#else
  for (uint64_t i = 0; i < a.len; i++) {
    result.data[i] = std::floor(a.data[i]);
  }
#endif
  return result;
}

template <typename ListType>
ListType ListRound(ListType a, void *exec_context) {
  auto *exec_ctx = reinterpret_cast<ExecContext *>(exec_context);
  ListType result;
  result.data = reinterpret_cast<typename ListType::CElementType *>(
      exec_ctx->arena.Allocate((a.len) * sizeof(typename ListType::CElementType)));
  result.len = a.len;
#ifdef HAS_XSIMD
  using batch_type = xs::batch<typename ListType::CElementType, xs::default_arch>;
  constexpr std::size_t kBatchSize = batch_type::size;
  auto vec_size = a.len - (a.len % kBatchSize);
  for (std::size_t i = 0; i < vec_size; i += kBatchSize) {
    auto a_vec = batch_type::load_unaligned(a.data + i);
    auto log_vec = xs::round(a_vec);
    log_vec.store_unaligned(result.data + i);
  }
  for (std::size_t i = vec_size; i < a.len; ++i) {
    result.data[i] = std::round(a.data[i]);
  }
#else
  for (uint64_t i = 0; i < a.len; i++) {
    result.data[i] = std::round(a.data[i]);
  }
#endif
  return result;
}

template <typename ListType>
ListType ListMin(ListType a, typename ListType::CElementType b, void *exec_context) {
  auto *exec_ctx = reinterpret_cast<ExecContext *>(exec_context);
  ListType result;
  result.data = reinterpret_cast<typename ListType::CElementType *>(
      exec_ctx->arena.Allocate((a.len) * sizeof(typename ListType::CElementType)));
  result.len = a.len;
#ifdef HAS_XSIMD
  using batch_type = xs::batch<typename ListType::CElementType, xs::default_arch>;
  constexpr std::size_t kBatchSize = batch_type::size;
  auto vec_size = a.len - (a.len % kBatchSize);
  auto b_vec = batch_type(b);
  for (std::size_t i = 0; i < vec_size; i += kBatchSize) {
    auto a_vec = batch_type::load_unaligned(a.data + i);
    batch_type min_vec;
    if constexpr (std::is_floating_point_v<typename ListType::CElementType>) {
      // Match std::min's operand order for NaN and signed zero.
      min_vec = xs::select(b_vec < a_vec, b_vec, a_vec);
    } else {
      min_vec = xs::min(a_vec, b_vec);
    }
    min_vec.store_unaligned(result.data + i);
  }
  for (std::size_t i = vec_size; i < a.len; ++i) {
    result.data[i] = std::min(a.data[i], b);
  }
#else
  for (uint64_t i = 0; i < a.len; i++) {
    result.data[i] = std::min(a.data[i], b);
  }
#endif
  return result;
}

template <typename ListType>
ListType ListMax(ListType a, typename ListType::CElementType b, void *exec_context) {
  auto *exec_ctx = reinterpret_cast<ExecContext *>(exec_context);
  ListType result;
  result.data = reinterpret_cast<typename ListType::CElementType *>(
      exec_ctx->arena.Allocate((a.len) * sizeof(typename ListType::CElementType)));
  result.len = a.len;
#ifdef HAS_XSIMD
  using batch_type = xs::batch<typename ListType::CElementType, xs::default_arch>;
  constexpr std::size_t kBatchSize = batch_type::size;
  auto vec_size = a.len - (a.len % kBatchSize);
  auto b_vec = batch_type(b);
  for (std::size_t i = 0; i < vec_size; i += kBatchSize) {
    auto a_vec = batch_type::load_unaligned(a.data + i);
    batch_type max_vec;
    if constexpr (std::is_floating_point_v<typename ListType::CElementType>) {
      // Match std::max's operand order for NaN and signed zero.
      max_vec = xs::select(a_vec < b_vec, b_vec, a_vec);
    } else {
      max_vec = xs::max(a_vec, b_vec);
    }
    max_vec.store_unaligned(result.data + i);
  }
  for (std::size_t i = vec_size; i < a.len; ++i) {
    result.data[i] = std::max(a.data[i], b);
  }
#else
  for (uint64_t i = 0; i < a.len; i++) {
    result.data[i] = std::max(a.data[i], b);
  }
#endif
  return result;
}

Status InitListAddFunc(FunctionRegistry *reg) {
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListAdd", {ValueType::kU8List, ValueType::kU8}, ValueType::kU8List),
      reinterpret_cast<void *>(ListAdd<U8ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListAdd", {ValueType::kU16List, ValueType::kU16}, ValueType::kU16List),
      reinterpret_cast<void *>(ListAdd<U16ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListAdd", {ValueType::kU32List, ValueType::kU32}, ValueType::kU32List),
      reinterpret_cast<void *>(ListAdd<U32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListAdd", {ValueType::kU64List, ValueType::kU64}, ValueType::kU64List),
      reinterpret_cast<void *>(ListAdd<U64ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListAdd", {ValueType::kI8List, ValueType::kI8}, ValueType::kI8List),
      reinterpret_cast<void *>(ListAdd<I8ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListAdd", {ValueType::kI16List, ValueType::kI16}, ValueType::kI16List),
      reinterpret_cast<void *>(ListAdd<I16ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListAdd", {ValueType::kI32List, ValueType::kI32}, ValueType::kI32List),
      reinterpret_cast<void *>(ListAdd<I32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListAdd", {ValueType::kI64List, ValueType::kI64}, ValueType::kI64List),
      reinterpret_cast<void *>(ListAdd<I64ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListAdd", {ValueType::kF32List, ValueType::kF32}, ValueType::kF32List),
      reinterpret_cast<void *>(ListAdd<F32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListAdd", {ValueType::kF64List, ValueType::kF64}, ValueType::kF64List),
      reinterpret_cast<void *>(ListAdd<F64ListStruct>)));

  JF_RETURN_NOT_OK(reg->RegisterCommutativeCFuncWithExecCtx(
      FunctionSignature("ListAdd", {ValueType::kU8List, ValueType::kU8List}, ValueType::kU8List),
      reinterpret_cast<void *>(ListAddList<U8ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterCommutativeCFuncWithExecCtx(
      FunctionSignature("ListAdd", {ValueType::kU16List, ValueType::kU16List}, ValueType::kU16List),
      reinterpret_cast<void *>(ListAddList<U16ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterCommutativeCFuncWithExecCtx(
      FunctionSignature("ListAdd", {ValueType::kU32List, ValueType::kU32List}, ValueType::kU32List),
      reinterpret_cast<void *>(ListAddList<U32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterCommutativeCFuncWithExecCtx(
      FunctionSignature("ListAdd", {ValueType::kU64List, ValueType::kU64List}, ValueType::kU64List),
      reinterpret_cast<void *>(ListAddList<U64ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterCommutativeCFuncWithExecCtx(
      FunctionSignature("ListAdd", {ValueType::kI8List, ValueType::kI8List}, ValueType::kI8List),
      reinterpret_cast<void *>(ListAddList<I8ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterCommutativeCFuncWithExecCtx(
      FunctionSignature("ListAdd", {ValueType::kI16List, ValueType::kI16List}, ValueType::kI16List),
      reinterpret_cast<void *>(ListAddList<I16ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterCommutativeCFuncWithExecCtx(
      FunctionSignature("ListAdd", {ValueType::kI32List, ValueType::kI32List}, ValueType::kI32List),
      reinterpret_cast<void *>(ListAddList<I32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterCommutativeCFuncWithExecCtx(
      FunctionSignature("ListAdd", {ValueType::kI64List, ValueType::kI64List}, ValueType::kI64List),
      reinterpret_cast<void *>(ListAddList<I64ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterCommutativeCFuncWithExecCtx(
      FunctionSignature("ListAdd", {ValueType::kF32List, ValueType::kF32List}, ValueType::kF32List),
      reinterpret_cast<void *>(ListAddList<F32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterCommutativeCFuncWithExecCtx(
      FunctionSignature("ListAdd", {ValueType::kF64List, ValueType::kF64List}, ValueType::kF64List),
      reinterpret_cast<void *>(ListAddList<F64ListStruct>)));
  return Status::OK();
}

Status InitListSubFunc(FunctionRegistry *reg) {
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListSub", {ValueType::kU8List, ValueType::kU8}, ValueType::kU8List),
      reinterpret_cast<void *>(ListSub<U8ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListSub", {ValueType::kU16List, ValueType::kU16}, ValueType::kU16List),
      reinterpret_cast<void *>(ListSub<U16ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListSub", {ValueType::kU32List, ValueType::kU32}, ValueType::kU32List),
      reinterpret_cast<void *>(ListSub<U32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListSub", {ValueType::kU64List, ValueType::kU64}, ValueType::kU64List),
      reinterpret_cast<void *>(ListSub<U64ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListSub", {ValueType::kI8List, ValueType::kI8}, ValueType::kI8List),
      reinterpret_cast<void *>(ListSub<I8ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListSub", {ValueType::kI16List, ValueType::kI16}, ValueType::kI16List),
      reinterpret_cast<void *>(ListSub<I16ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListSub", {ValueType::kI32List, ValueType::kI32}, ValueType::kI32List),
      reinterpret_cast<void *>(ListSub<I32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListSub", {ValueType::kI64List, ValueType::kI64}, ValueType::kI64List),
      reinterpret_cast<void *>(ListSub<I64ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListSub", {ValueType::kF32List, ValueType::kF32}, ValueType::kF32List),
      reinterpret_cast<void *>(ListSub<F32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListSub", {ValueType::kF64List, ValueType::kF64}, ValueType::kF64List),
      reinterpret_cast<void *>(ListSub<F64ListStruct>)));

  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListSub", {ValueType::kU8List, ValueType::kU8List}, ValueType::kU8List),
      reinterpret_cast<void *>(ListSubList<U8ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListSub", {ValueType::kU16List, ValueType::kU16List}, ValueType::kU16List),
      reinterpret_cast<void *>(ListSubList<U16ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListSub", {ValueType::kU32List, ValueType::kU32List}, ValueType::kU32List),
      reinterpret_cast<void *>(ListSubList<U32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListSub", {ValueType::kU64List, ValueType::kU64List}, ValueType::kU64List),
      reinterpret_cast<void *>(ListSubList<U64ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListSub", {ValueType::kI8List, ValueType::kI8List}, ValueType::kI8List),
      reinterpret_cast<void *>(ListSubList<I8ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListSub", {ValueType::kI16List, ValueType::kI16List}, ValueType::kI16List),
      reinterpret_cast<void *>(ListSubList<I16ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListSub", {ValueType::kI32List, ValueType::kI32List}, ValueType::kI32List),
      reinterpret_cast<void *>(ListSubList<I32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListSub", {ValueType::kI64List, ValueType::kI64List}, ValueType::kI64List),
      reinterpret_cast<void *>(ListSubList<I64ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListSub", {ValueType::kF32List, ValueType::kF32List}, ValueType::kF32List),
      reinterpret_cast<void *>(ListSubList<F32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListSub", {ValueType::kF64List, ValueType::kF64List}, ValueType::kF64List),
      reinterpret_cast<void *>(ListSubList<F64ListStruct>)));
  return Status::OK();
}

Status InitListMulFunc(FunctionRegistry *reg) {
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListMul", {ValueType::kU8List, ValueType::kU8}, ValueType::kU8List),
      reinterpret_cast<void *>(ListMul<U8ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListMul", {ValueType::kU16List, ValueType::kU16}, ValueType::kU16List),
      reinterpret_cast<void *>(ListMul<U16ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListMul", {ValueType::kU32List, ValueType::kU32}, ValueType::kU32List),
      reinterpret_cast<void *>(ListMul<U32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListMul", {ValueType::kU64List, ValueType::kU64}, ValueType::kU64List),
      reinterpret_cast<void *>(ListMul<U64ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListMul", {ValueType::kI8List, ValueType::kI8}, ValueType::kI8List),
      reinterpret_cast<void *>(ListMul<I8ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListMul", {ValueType::kI16List, ValueType::kI16}, ValueType::kI16List),
      reinterpret_cast<void *>(ListMul<I16ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListMul", {ValueType::kI32List, ValueType::kI32}, ValueType::kI32List),
      reinterpret_cast<void *>(ListMul<I32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListMul", {ValueType::kI64List, ValueType::kI64}, ValueType::kI64List),
      reinterpret_cast<void *>(ListMul<I64ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListMul", {ValueType::kF32List, ValueType::kF32}, ValueType::kF32List),
      reinterpret_cast<void *>(ListMul<F32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListMul", {ValueType::kF64List, ValueType::kF64}, ValueType::kF64List),
      reinterpret_cast<void *>(ListMul<F64ListStruct>)));

  JF_RETURN_NOT_OK(reg->RegisterCommutativeCFuncWithExecCtx(
      FunctionSignature("ListMul", {ValueType::kU8List, ValueType::kU8List}, ValueType::kU8List),
      reinterpret_cast<void *>(ListMulList<U8ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterCommutativeCFuncWithExecCtx(
      FunctionSignature("ListMul", {ValueType::kU16List, ValueType::kU16List}, ValueType::kU16List),
      reinterpret_cast<void *>(ListMulList<U16ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterCommutativeCFuncWithExecCtx(
      FunctionSignature("ListMul", {ValueType::kU32List, ValueType::kU32List}, ValueType::kU32List),
      reinterpret_cast<void *>(ListMulList<U32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterCommutativeCFuncWithExecCtx(
      FunctionSignature("ListMul", {ValueType::kU64List, ValueType::kU64List}, ValueType::kU64List),
      reinterpret_cast<void *>(ListMulList<U64ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterCommutativeCFuncWithExecCtx(
      FunctionSignature("ListMul", {ValueType::kI8List, ValueType::kI8List}, ValueType::kI8List),
      reinterpret_cast<void *>(ListMulList<I8ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterCommutativeCFuncWithExecCtx(
      FunctionSignature("ListMul", {ValueType::kI16List, ValueType::kI16List}, ValueType::kI16List),
      reinterpret_cast<void *>(ListMulList<I16ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterCommutativeCFuncWithExecCtx(
      FunctionSignature("ListMul", {ValueType::kI32List, ValueType::kI32List}, ValueType::kI32List),
      reinterpret_cast<void *>(ListMulList<I32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterCommutativeCFuncWithExecCtx(
      FunctionSignature("ListMul", {ValueType::kI64List, ValueType::kI64List}, ValueType::kI64List),
      reinterpret_cast<void *>(ListMulList<I64ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterCommutativeCFuncWithExecCtx(
      FunctionSignature("ListMul", {ValueType::kF32List, ValueType::kF32List}, ValueType::kF32List),
      reinterpret_cast<void *>(ListMulList<F32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterCommutativeCFuncWithExecCtx(
      FunctionSignature("ListMul", {ValueType::kF64List, ValueType::kF64List}, ValueType::kF64List),
      reinterpret_cast<void *>(ListMulList<F64ListStruct>)));
  return Status::OK();
}

Status InitListDivFunc(FunctionRegistry *reg) {
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListDiv", {ValueType::kU8List, ValueType::kU8}, ValueType::kU8List),
      reinterpret_cast<void *>(ListDiv<U8ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListDiv", {ValueType::kU16List, ValueType::kU16}, ValueType::kU16List),
      reinterpret_cast<void *>(ListDiv<U16ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListDiv", {ValueType::kU32List, ValueType::kU32}, ValueType::kU32List),
      reinterpret_cast<void *>(ListDiv<U32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListDiv", {ValueType::kU64List, ValueType::kU64}, ValueType::kU64List),
      reinterpret_cast<void *>(ListDiv<U64ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListDiv", {ValueType::kI8List, ValueType::kI8}, ValueType::kI8List),
      reinterpret_cast<void *>(ListDiv<I8ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListDiv", {ValueType::kI16List, ValueType::kI16}, ValueType::kI16List),
      reinterpret_cast<void *>(ListDiv<I16ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListDiv", {ValueType::kI32List, ValueType::kI32}, ValueType::kI32List),
      reinterpret_cast<void *>(ListDiv<I32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListDiv", {ValueType::kI64List, ValueType::kI64}, ValueType::kI64List),
      reinterpret_cast<void *>(ListDiv<I64ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListDiv", {ValueType::kF32List, ValueType::kF32}, ValueType::kF32List),
      reinterpret_cast<void *>(ListDiv<F32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListDiv", {ValueType::kF64List, ValueType::kF64}, ValueType::kF64List),
      reinterpret_cast<void *>(ListDiv<F64ListStruct>)));

  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListDiv", {ValueType::kU8List, ValueType::kU8List}, ValueType::kU8List),
      reinterpret_cast<void *>(ListDivList<U8ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListDiv", {ValueType::kU16List, ValueType::kU16List}, ValueType::kU16List),
      reinterpret_cast<void *>(ListDivList<U16ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListDiv", {ValueType::kU32List, ValueType::kU32List}, ValueType::kU32List),
      reinterpret_cast<void *>(ListDivList<U32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListDiv", {ValueType::kU64List, ValueType::kU64List}, ValueType::kU64List),
      reinterpret_cast<void *>(ListDivList<U64ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListDiv", {ValueType::kI8List, ValueType::kI8List}, ValueType::kI8List),
      reinterpret_cast<void *>(ListDivList<I8ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListDiv", {ValueType::kI16List, ValueType::kI16List}, ValueType::kI16List),
      reinterpret_cast<void *>(ListDivList<I16ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListDiv", {ValueType::kI32List, ValueType::kI32List}, ValueType::kI32List),
      reinterpret_cast<void *>(ListDivList<I32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListDiv", {ValueType::kI64List, ValueType::kI64List}, ValueType::kI64List),
      reinterpret_cast<void *>(ListDivList<I64ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListDiv", {ValueType::kF32List, ValueType::kF32List}, ValueType::kF32List),
      reinterpret_cast<void *>(ListDivList<F32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListDiv", {ValueType::kF64List, ValueType::kF64List}, ValueType::kF64List),
      reinterpret_cast<void *>(ListDivList<F64ListStruct>)));
  return Status::OK();
}

Status InitListModFunc(FunctionRegistry *reg) {
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListMod", {ValueType::kU8List, ValueType::kU8}, ValueType::kU8List),
      reinterpret_cast<void *>(ListMod<U8ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListMod", {ValueType::kU16List, ValueType::kU16}, ValueType::kU16List),
      reinterpret_cast<void *>(ListMod<U16ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListMod", {ValueType::kU32List, ValueType::kU32}, ValueType::kU32List),
      reinterpret_cast<void *>(ListMod<U32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListMod", {ValueType::kU64List, ValueType::kU64}, ValueType::kU64List),
      reinterpret_cast<void *>(ListMod<U64ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListMod", {ValueType::kI8List, ValueType::kI8}, ValueType::kI8List),
      reinterpret_cast<void *>(ListMod<I8ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListMod", {ValueType::kI16List, ValueType::kI16}, ValueType::kI16List),
      reinterpret_cast<void *>(ListMod<I16ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListMod", {ValueType::kI32List, ValueType::kI32}, ValueType::kI32List),
      reinterpret_cast<void *>(ListMod<I32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListMod", {ValueType::kI64List, ValueType::kI64}, ValueType::kI64List),
      reinterpret_cast<void *>(ListMod<I64ListStruct>)));

  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListMod", {ValueType::kU8List, ValueType::kU8List}, ValueType::kU8List),
      reinterpret_cast<void *>(ListModList<U8ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListMod", {ValueType::kU16List, ValueType::kU16List}, ValueType::kU16List),
      reinterpret_cast<void *>(ListModList<U16ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListMod", {ValueType::kU32List, ValueType::kU32List}, ValueType::kU32List),
      reinterpret_cast<void *>(ListModList<U32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListMod", {ValueType::kU64List, ValueType::kU64List}, ValueType::kU64List),
      reinterpret_cast<void *>(ListModList<U64ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListMod", {ValueType::kI8List, ValueType::kI8List}, ValueType::kI8List),
      reinterpret_cast<void *>(ListModList<I8ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListMod", {ValueType::kI16List, ValueType::kI16List}, ValueType::kI16List),
      reinterpret_cast<void *>(ListModList<I16ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListMod", {ValueType::kI32List, ValueType::kI32List}, ValueType::kI32List),
      reinterpret_cast<void *>(ListModList<I32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListMod", {ValueType::kI64List, ValueType::kI64List}, ValueType::kI64List),
      reinterpret_cast<void *>(ListModList<I64ListStruct>)));
  return Status::OK();
}

Status InitListBitwiseAndFunc(FunctionRegistry *reg) {
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListBitwiseAnd", {ValueType::kU8List, ValueType::kU8}, ValueType::kU8List),
      reinterpret_cast<void *>(ListBitwiseAnd<U8ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListBitwiseAnd", {ValueType::kU16List, ValueType::kU16}, ValueType::kU16List),
      reinterpret_cast<void *>(ListBitwiseAnd<U16ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListBitwiseAnd", {ValueType::kU32List, ValueType::kU32}, ValueType::kU32List),
      reinterpret_cast<void *>(ListBitwiseAnd<U32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListBitwiseAnd", {ValueType::kU64List, ValueType::kU64}, ValueType::kU64List),
      reinterpret_cast<void *>(ListBitwiseAnd<U64ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListBitwiseAnd", {ValueType::kI8List, ValueType::kI8}, ValueType::kI8List),
      reinterpret_cast<void *>(ListBitwiseAnd<I8ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListBitwiseAnd", {ValueType::kI16List, ValueType::kI16}, ValueType::kI16List),
      reinterpret_cast<void *>(ListBitwiseAnd<I16ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListBitwiseAnd", {ValueType::kI32List, ValueType::kI32}, ValueType::kI32List),
      reinterpret_cast<void *>(ListBitwiseAnd<I32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListBitwiseAnd", {ValueType::kI64List, ValueType::kI64}, ValueType::kI64List),
      reinterpret_cast<void *>(ListBitwiseAnd<I64ListStruct>)));

  JF_RETURN_NOT_OK(reg->RegisterCommutativeCFuncWithExecCtx(
      FunctionSignature("ListBitwiseAnd", {ValueType::kU8List, ValueType::kU8List}, ValueType::kU8List),
      reinterpret_cast<void *>(ListBitwiseAndList<U8ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterCommutativeCFuncWithExecCtx(
      FunctionSignature("ListBitwiseAnd", {ValueType::kU16List, ValueType::kU16List}, ValueType::kU16List),
      reinterpret_cast<void *>(ListBitwiseAndList<U16ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterCommutativeCFuncWithExecCtx(
      FunctionSignature("ListBitwiseAnd", {ValueType::kU32List, ValueType::kU32List}, ValueType::kU32List),
      reinterpret_cast<void *>(ListBitwiseAndList<U32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterCommutativeCFuncWithExecCtx(
      FunctionSignature("ListBitwiseAnd", {ValueType::kU64List, ValueType::kU64List}, ValueType::kU64List),
      reinterpret_cast<void *>(ListBitwiseAndList<U64ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterCommutativeCFuncWithExecCtx(
      FunctionSignature("ListBitwiseAnd", {ValueType::kI8List, ValueType::kI8List}, ValueType::kI8List),
      reinterpret_cast<void *>(ListBitwiseAndList<I8ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterCommutativeCFuncWithExecCtx(
      FunctionSignature("ListBitwiseAnd", {ValueType::kI16List, ValueType::kI16List}, ValueType::kI16List),
      reinterpret_cast<void *>(ListBitwiseAndList<I16ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterCommutativeCFuncWithExecCtx(
      FunctionSignature("ListBitwiseAnd", {ValueType::kI32List, ValueType::kI32List}, ValueType::kI32List),
      reinterpret_cast<void *>(ListBitwiseAndList<I32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterCommutativeCFuncWithExecCtx(
      FunctionSignature("ListBitwiseAnd", {ValueType::kI64List, ValueType::kI64List}, ValueType::kI64List),
      reinterpret_cast<void *>(ListBitwiseAndList<I64ListStruct>)));
  return Status::OK();
}

Status InitListBitwiseOrFunc(FunctionRegistry *reg) {
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListBitwiseOr", {ValueType::kU8List, ValueType::kU8}, ValueType::kU8List),
      reinterpret_cast<void *>(ListBitwiseOr<U8ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListBitwiseOr", {ValueType::kU16List, ValueType::kU16}, ValueType::kU16List),
      reinterpret_cast<void *>(ListBitwiseOr<U16ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListBitwiseOr", {ValueType::kU32List, ValueType::kU32}, ValueType::kU32List),
      reinterpret_cast<void *>(ListBitwiseOr<U32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListBitwiseOr", {ValueType::kU64List, ValueType::kU64}, ValueType::kU64List),
      reinterpret_cast<void *>(ListBitwiseOr<U64ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListBitwiseOr", {ValueType::kI8List, ValueType::kI8}, ValueType::kI8List),
      reinterpret_cast<void *>(ListBitwiseOr<I8ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListBitwiseOr", {ValueType::kI16List, ValueType::kI16}, ValueType::kI16List),
      reinterpret_cast<void *>(ListBitwiseOr<I16ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListBitwiseOr", {ValueType::kI32List, ValueType::kI32}, ValueType::kI32List),
      reinterpret_cast<void *>(ListBitwiseOr<I32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListBitwiseOr", {ValueType::kI64List, ValueType::kI64}, ValueType::kI64List),
      reinterpret_cast<void *>(ListBitwiseOr<I64ListStruct>)));

  JF_RETURN_NOT_OK(reg->RegisterCommutativeCFuncWithExecCtx(
      FunctionSignature("ListBitwiseOr", {ValueType::kU8List, ValueType::kU8List}, ValueType::kU8List),
      reinterpret_cast<void *>(ListBitwiseOrList<U8ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterCommutativeCFuncWithExecCtx(
      FunctionSignature("ListBitwiseOr", {ValueType::kU16List, ValueType::kU16List}, ValueType::kU16List),
      reinterpret_cast<void *>(ListBitwiseOrList<U16ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterCommutativeCFuncWithExecCtx(
      FunctionSignature("ListBitwiseOr", {ValueType::kU32List, ValueType::kU32List}, ValueType::kU32List),
      reinterpret_cast<void *>(ListBitwiseOrList<U32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterCommutativeCFuncWithExecCtx(
      FunctionSignature("ListBitwiseOr", {ValueType::kU64List, ValueType::kU64List}, ValueType::kU64List),
      reinterpret_cast<void *>(ListBitwiseOrList<U64ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterCommutativeCFuncWithExecCtx(
      FunctionSignature("ListBitwiseOr", {ValueType::kI8List, ValueType::kI8List}, ValueType::kI8List),
      reinterpret_cast<void *>(ListBitwiseOrList<I8ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterCommutativeCFuncWithExecCtx(
      FunctionSignature("ListBitwiseOr", {ValueType::kI16List, ValueType::kI16List}, ValueType::kI16List),
      reinterpret_cast<void *>(ListBitwiseOrList<I16ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterCommutativeCFuncWithExecCtx(
      FunctionSignature("ListBitwiseOr", {ValueType::kI32List, ValueType::kI32List}, ValueType::kI32List),
      reinterpret_cast<void *>(ListBitwiseOrList<I32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterCommutativeCFuncWithExecCtx(
      FunctionSignature("ListBitwiseOr", {ValueType::kI64List, ValueType::kI64List}, ValueType::kI64List),
      reinterpret_cast<void *>(ListBitwiseOrList<I64ListStruct>)));
  return Status::OK();
}

Status InitListBitwiseXorFunc(FunctionRegistry *reg) {
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListBitwiseXor", {ValueType::kU8List, ValueType::kU8}, ValueType::kU8List),
      reinterpret_cast<void *>(ListBitwiseXor<U8ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListBitwiseXor", {ValueType::kU16List, ValueType::kU16}, ValueType::kU16List),
      reinterpret_cast<void *>(ListBitwiseXor<U16ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListBitwiseXor", {ValueType::kU32List, ValueType::kU32}, ValueType::kU32List),
      reinterpret_cast<void *>(ListBitwiseXor<U32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListBitwiseXor", {ValueType::kU64List, ValueType::kU64}, ValueType::kU64List),
      reinterpret_cast<void *>(ListBitwiseXor<U64ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListBitwiseXor", {ValueType::kI8List, ValueType::kI8}, ValueType::kI8List),
      reinterpret_cast<void *>(ListBitwiseXor<I8ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListBitwiseXor", {ValueType::kI16List, ValueType::kI16}, ValueType::kI16List),
      reinterpret_cast<void *>(ListBitwiseXor<I16ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListBitwiseXor", {ValueType::kI32List, ValueType::kI32}, ValueType::kI32List),
      reinterpret_cast<void *>(ListBitwiseXor<I32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListBitwiseXor", {ValueType::kI64List, ValueType::kI64}, ValueType::kI64List),
      reinterpret_cast<void *>(ListBitwiseXor<I64ListStruct>)));

  JF_RETURN_NOT_OK(reg->RegisterCommutativeCFuncWithExecCtx(
      FunctionSignature("ListBitwiseXor", {ValueType::kU8List, ValueType::kU8List}, ValueType::kU8List),
      reinterpret_cast<void *>(ListBitwiseXorList<U8ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterCommutativeCFuncWithExecCtx(
      FunctionSignature("ListBitwiseXor", {ValueType::kU16List, ValueType::kU16List}, ValueType::kU16List),
      reinterpret_cast<void *>(ListBitwiseXorList<U16ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterCommutativeCFuncWithExecCtx(
      FunctionSignature("ListBitwiseXor", {ValueType::kU32List, ValueType::kU32List}, ValueType::kU32List),
      reinterpret_cast<void *>(ListBitwiseXorList<U32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterCommutativeCFuncWithExecCtx(
      FunctionSignature("ListBitwiseXor", {ValueType::kU64List, ValueType::kU64List}, ValueType::kU64List),
      reinterpret_cast<void *>(ListBitwiseXorList<U64ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterCommutativeCFuncWithExecCtx(
      FunctionSignature("ListBitwiseXor", {ValueType::kI8List, ValueType::kI8List}, ValueType::kI8List),
      reinterpret_cast<void *>(ListBitwiseXorList<I8ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterCommutativeCFuncWithExecCtx(
      FunctionSignature("ListBitwiseXor", {ValueType::kI16List, ValueType::kI16List}, ValueType::kI16List),
      reinterpret_cast<void *>(ListBitwiseXorList<I16ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterCommutativeCFuncWithExecCtx(
      FunctionSignature("ListBitwiseXor", {ValueType::kI32List, ValueType::kI32List}, ValueType::kI32List),
      reinterpret_cast<void *>(ListBitwiseXorList<I32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterCommutativeCFuncWithExecCtx(
      FunctionSignature("ListBitwiseXor", {ValueType::kI64List, ValueType::kI64List}, ValueType::kI64List),
      reinterpret_cast<void *>(ListBitwiseXorList<I64ListStruct>)));
  return Status::OK();
}

Status InitListExpFunc(FunctionRegistry *reg) {
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("ListExp", {ValueType::kU8List}, ValueType::kF64List),
                                            reinterpret_cast<void *>(ListExp<U8ListStruct, F64ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("ListExp", {ValueType::kU16List}, ValueType::kF64List),
                                            reinterpret_cast<void *>(ListExp<U16ListStruct, F64ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("ListExp", {ValueType::kU32List}, ValueType::kF64List),
                                            reinterpret_cast<void *>(ListExp<U32ListStruct, F64ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("ListExp", {ValueType::kU64List}, ValueType::kF64List),
                                            reinterpret_cast<void *>(ListExp<U64ListStruct, F64ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("ListExp", {ValueType::kI8List}, ValueType::kF64List),
                                            reinterpret_cast<void *>(ListExp<I8ListStruct, F64ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("ListExp", {ValueType::kI16List}, ValueType::kF64List),
                                            reinterpret_cast<void *>(ListExp<I16ListStruct, F64ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("ListExp", {ValueType::kI32List}, ValueType::kF64List),
                                            reinterpret_cast<void *>(ListExp<I32ListStruct, F64ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("ListExp", {ValueType::kI64List}, ValueType::kF64List),
                                            reinterpret_cast<void *>(ListExp<I64ListStruct, F64ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("ListExp", {ValueType::kF32List}, ValueType::kF32List),
                                            reinterpret_cast<void *>(ListExp<F32ListStruct, F32ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("ListExp", {ValueType::kF64List}, ValueType::kF64List),
                                            reinterpret_cast<void *>(ListExp<F64ListStruct, F64ListStruct>)));
  return Status::OK();
}

Status InitListLogFunc(FunctionRegistry *reg) {
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("ListLog", {ValueType::kU8List}, ValueType::kF64List),
                                            reinterpret_cast<void *>(ListLog<U8ListStruct, F64ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("ListLog", {ValueType::kU16List}, ValueType::kF64List),
                                            reinterpret_cast<void *>(ListLog<U16ListStruct, F64ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("ListLog", {ValueType::kU32List}, ValueType::kF64List),
                                            reinterpret_cast<void *>(ListLog<U32ListStruct, F64ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("ListLog", {ValueType::kU64List}, ValueType::kF64List),
                                            reinterpret_cast<void *>(ListLog<U64ListStruct, F64ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("ListLog", {ValueType::kI8List}, ValueType::kF64List),
                                            reinterpret_cast<void *>(ListLog<I8ListStruct, F64ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("ListLog", {ValueType::kI16List}, ValueType::kF64List),
                                            reinterpret_cast<void *>(ListLog<I16ListStruct, F64ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("ListLog", {ValueType::kI32List}, ValueType::kF64List),
                                            reinterpret_cast<void *>(ListLog<I32ListStruct, F64ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("ListLog", {ValueType::kI64List}, ValueType::kF64List),
                                            reinterpret_cast<void *>(ListLog<I64ListStruct, F64ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("ListLog", {ValueType::kF32List}, ValueType::kF32List),
                                            reinterpret_cast<void *>(ListLog<F32ListStruct, F32ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("ListLog", {ValueType::kF64List}, ValueType::kF64List),
                                            reinterpret_cast<void *>(ListLog<F64ListStruct, F64ListStruct>)));
  return Status::OK();
}

Status InitListLog2Func(FunctionRegistry *reg) {
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("ListLog2", {ValueType::kU8List}, ValueType::kF64List),
                                            reinterpret_cast<void *>(ListLog2<U8ListStruct, F64ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("ListLog2", {ValueType::kU16List}, ValueType::kF64List),
                                            reinterpret_cast<void *>(ListLog2<U16ListStruct, F64ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("ListLog2", {ValueType::kU32List}, ValueType::kF64List),
                                            reinterpret_cast<void *>(ListLog2<U32ListStruct, F64ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("ListLog2", {ValueType::kU64List}, ValueType::kF64List),
                                            reinterpret_cast<void *>(ListLog2<U64ListStruct, F64ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("ListLog2", {ValueType::kI8List}, ValueType::kF64List),
                                            reinterpret_cast<void *>(ListLog2<I8ListStruct, F64ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("ListLog2", {ValueType::kI16List}, ValueType::kF64List),
                                            reinterpret_cast<void *>(ListLog2<I16ListStruct, F64ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("ListLog2", {ValueType::kI32List}, ValueType::kF64List),
                                            reinterpret_cast<void *>(ListLog2<I32ListStruct, F64ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("ListLog2", {ValueType::kI64List}, ValueType::kF64List),
                                            reinterpret_cast<void *>(ListLog2<I64ListStruct, F64ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("ListLog2", {ValueType::kF32List}, ValueType::kF32List),
                                            reinterpret_cast<void *>(ListLog2<F32ListStruct, F32ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("ListLog2", {ValueType::kF64List}, ValueType::kF64List),
                                            reinterpret_cast<void *>(ListLog2<F64ListStruct, F64ListStruct>)));
  return Status::OK();
}

Status InitListLog10Func(FunctionRegistry *reg) {
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("ListLog10", {ValueType::kU8List}, ValueType::kF64List),
                                            reinterpret_cast<void *>(ListLog10<U8ListStruct, F64ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("ListLog10", {ValueType::kU16List}, ValueType::kF64List),
                                            reinterpret_cast<void *>(ListLog10<U16ListStruct, F64ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("ListLog10", {ValueType::kU32List}, ValueType::kF64List),
                                            reinterpret_cast<void *>(ListLog10<U32ListStruct, F64ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("ListLog10", {ValueType::kU64List}, ValueType::kF64List),
                                            reinterpret_cast<void *>(ListLog10<U64ListStruct, F64ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("ListLog10", {ValueType::kI8List}, ValueType::kF64List),
                                            reinterpret_cast<void *>(ListLog10<I8ListStruct, F64ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("ListLog10", {ValueType::kI16List}, ValueType::kF64List),
                                            reinterpret_cast<void *>(ListLog10<I16ListStruct, F64ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("ListLog10", {ValueType::kI32List}, ValueType::kF64List),
                                            reinterpret_cast<void *>(ListLog10<I32ListStruct, F64ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("ListLog10", {ValueType::kI64List}, ValueType::kF64List),
                                            reinterpret_cast<void *>(ListLog10<I64ListStruct, F64ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("ListLog10", {ValueType::kF32List}, ValueType::kF32List),
                                            reinterpret_cast<void *>(ListLog10<F32ListStruct, F32ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("ListLog10", {ValueType::kF64List}, ValueType::kF64List),
                                            reinterpret_cast<void *>(ListLog10<F64ListStruct, F64ListStruct>)));
  return Status::OK();
}

Status InitListCeilFunc(FunctionRegistry *reg) {
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("ListCeil", {ValueType::kF32List}, ValueType::kF32List),
                                            reinterpret_cast<void *>(ListCeil<F32ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("ListCeil", {ValueType::kF64List}, ValueType::kF64List),
                                            reinterpret_cast<void *>(ListCeil<F64ListStruct>)));
  return Status::OK();
}

Status InitListFloorFunc(FunctionRegistry *reg) {
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("ListFloor", {ValueType::kF32List}, ValueType::kF32List),
                                            reinterpret_cast<void *>(ListFloor<F32ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("ListFloor", {ValueType::kF64List}, ValueType::kF64List),
                                            reinterpret_cast<void *>(ListFloor<F64ListStruct>)));
  return Status::OK();
}

Status InitListRoundFunc(FunctionRegistry *reg) {
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("ListRound", {ValueType::kF32List}, ValueType::kF32List),
                                            reinterpret_cast<void *>(ListRound<F32ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("ListRound", {ValueType::kF64List}, ValueType::kF64List),
                                            reinterpret_cast<void *>(ListRound<F64ListStruct>)));
  return Status::OK();
}

Status InitListMinFunc(FunctionRegistry *reg) {
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListMin", {ValueType::kU8List, ValueType::kU8}, ValueType::kU8List),
      reinterpret_cast<void *>(ListMin<U8ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListMin", {ValueType::kU16List, ValueType::kU16}, ValueType::kU16List),
      reinterpret_cast<void *>(ListMin<U16ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListMin", {ValueType::kU32List, ValueType::kU32}, ValueType::kU32List),
      reinterpret_cast<void *>(ListMin<U32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListMin", {ValueType::kU64List, ValueType::kU64}, ValueType::kU64List),
      reinterpret_cast<void *>(ListMin<U64ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListMin", {ValueType::kI8List, ValueType::kI8}, ValueType::kI8List),
      reinterpret_cast<void *>(ListMin<I8ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListMin", {ValueType::kI16List, ValueType::kI16}, ValueType::kI16List),
      reinterpret_cast<void *>(ListMin<I16ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListMin", {ValueType::kI32List, ValueType::kI32}, ValueType::kI32List),
      reinterpret_cast<void *>(ListMin<I32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListMin", {ValueType::kI64List, ValueType::kI64}, ValueType::kI64List),
      reinterpret_cast<void *>(ListMin<I64ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListMin", {ValueType::kF32List, ValueType::kF32}, ValueType::kF32List),
      reinterpret_cast<void *>(ListMin<F32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListMin", {ValueType::kF64List, ValueType::kF64}, ValueType::kF64List),
      reinterpret_cast<void *>(ListMin<F64ListStruct>)));
  return Status::OK();
}

Status InitListMaxFunc(FunctionRegistry *reg) {
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListMax", {ValueType::kU8List, ValueType::kU8}, ValueType::kU8List),
      reinterpret_cast<void *>(ListMax<U8ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListMax", {ValueType::kU16List, ValueType::kU16}, ValueType::kU16List),
      reinterpret_cast<void *>(ListMax<U16ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListMax", {ValueType::kU32List, ValueType::kU32}, ValueType::kU32List),
      reinterpret_cast<void *>(ListMax<U32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListMax", {ValueType::kU64List, ValueType::kU64}, ValueType::kU64List),
      reinterpret_cast<void *>(ListMax<U64ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListMax", {ValueType::kI8List, ValueType::kI8}, ValueType::kI8List),
      reinterpret_cast<void *>(ListMax<I8ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListMax", {ValueType::kI16List, ValueType::kI16}, ValueType::kI16List),
      reinterpret_cast<void *>(ListMax<I16ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListMax", {ValueType::kI32List, ValueType::kI32}, ValueType::kI32List),
      reinterpret_cast<void *>(ListMax<I32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListMax", {ValueType::kI64List, ValueType::kI64}, ValueType::kI64List),
      reinterpret_cast<void *>(ListMax<I64ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListMax", {ValueType::kF32List, ValueType::kF32}, ValueType::kF32List),
      reinterpret_cast<void *>(ListMax<F32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListMax", {ValueType::kF64List, ValueType::kF64}, ValueType::kF64List),
      reinterpret_cast<void *>(ListMax<F64ListStruct>)));
  return Status::OK();
}

}  // namespace

Status InitListArithmeticFunc(FunctionRegistry *reg) {
  JF_RETURN_NOT_OK(InitListAddFunc(reg));
  JF_RETURN_NOT_OK(InitListSubFunc(reg));
  JF_RETURN_NOT_OK(InitListMulFunc(reg));
  JF_RETURN_NOT_OK(InitListDivFunc(reg));
  JF_RETURN_NOT_OK(InitListModFunc(reg));
  JF_RETURN_NOT_OK(InitListBitwiseAndFunc(reg));
  JF_RETURN_NOT_OK(InitListBitwiseOrFunc(reg));
  JF_RETURN_NOT_OK(InitListBitwiseXorFunc(reg));
  JF_RETURN_NOT_OK(InitListExpFunc(reg));
  JF_RETURN_NOT_OK(InitListLogFunc(reg));
  JF_RETURN_NOT_OK(InitListLog2Func(reg));
  JF_RETURN_NOT_OK(InitListLog10Func(reg));
  JF_RETURN_NOT_OK(InitListCeilFunc(reg));
  JF_RETURN_NOT_OK(InitListFloorFunc(reg));
  JF_RETURN_NOT_OK(InitListRoundFunc(reg));
  JF_RETURN_NOT_OK(InitListMinFunc(reg));
  JF_RETURN_NOT_OK(InitListMaxFunc(reg));
  return Status::OK();
}

}  // namespace jitfusion
