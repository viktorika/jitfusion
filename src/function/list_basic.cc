/*
 * @Author: victorika
 * @Date: 2026-02-09 15:09:08
 * @Last Modified by: victorika
 * @Last Modified time: 2026-12-10 16:19:33
 */
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstring>
#include <numeric>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <unordered_set>
#include "exec_engine.h"
#include "function_init.h"
#include "function_registry.h"
#include "ir_codegen_context.h"
#include "llvm/IR/Value.h"
#include "murmurhash3.h"
#include "numeric_key.h"
#include "status.h"
#include "string_integer_cast.h"
#include "type.h"

namespace jitfusion {

namespace {

template <typename ListType>
ListType ListConcat(ListType a, ListType b, void *exec_context) {
  auto *exec_ctx = reinterpret_cast<ExecContext *>(exec_context);
  ListType result;
  result.len = a.len + b.len;
  result.data = reinterpret_cast<typename ListType::CElementType *>(
      exec_ctx->arena.Allocate(result.len * sizeof(typename ListType::CElementType)));
  if (a.len != 0) {
    memcpy(result.data, a.data, a.len * sizeof(typename ListType::CElementType));
  }
  if (b.len != 0) {
    memcpy(result.data + a.len, b.data, b.len * sizeof(typename ListType::CElementType));
  }
  return result;
}

template <typename ListType>
uint8_t IsInList(typename ListType::CElementType a, ListType b) {
  for (std::size_t i = 0; i < b.len; ++i) {
    if (a == b.data[i]) {
      return 1;
    }
  }
  return 0;
}

inline uint8_t IsInStringList(StringStruct a, StringListStruct b) {
  std::string_view a_view(a.data, a.len);
  for (std::size_t i = 0; i < b.len; ++i) {
    std::string_view b_view(b.data[i].data, b.data[i].len);
    if (a_view == b_view) {
      return 1;
    }
  }
  return 0;
}

llvm::Value *CallBuiltinLenFunction(const FunctionSignature & /*sign*/,
                                    const std::vector<llvm::Type *> & /*arg_llvm_type_list*/,
                                    const std::vector<llvm::Value *> &arg_llvm_value_list, IRCodeGenContext &ctx) {
  llvm::Value *len_value = ctx.builder.CreateExtractValue(arg_llvm_value_list[0], {1}, "len_value");
  return len_value;
}

template <bool Descending, typename T>
bool SortKeyLess(const T &lhs, const T &rhs) {
  if constexpr (std::is_same_v<T, StringStruct>) {
    const auto lhs_view = lhs.len == 0 ? std::string_view{} : std::string_view(lhs.data, lhs.len);
    const auto rhs_view = rhs.len == 0 ? std::string_view{} : std::string_view(rhs.data, rhs.len);
    return Descending ? rhs_view < lhs_view : lhs_view < rhs_view;
  } else {
    if constexpr (std::is_floating_point_v<T>) {
      const bool lhs_nan = std::isnan(lhs);
      const bool rhs_nan = std::isnan(rhs);
      if (lhs_nan || rhs_nan) {
        return !lhs_nan && rhs_nan;
      }
    }
    return Descending ? rhs < lhs : lhs < rhs;
  }
}

template <typename ListType, bool Descending>
inline ListType Sort(ListType a, void *exec_context) {
  if (a.len == 0) {
    return {nullptr, 0};
  }
  auto *exec_ctx = reinterpret_cast<ExecContext *>(exec_context);
  ListType result;
  result.data = reinterpret_cast<typename ListType::CElementType *>(
      exec_ctx->arena.Allocate((a.len) * sizeof(typename ListType::CElementType)));
  result.len = a.len;
  memcpy(result.data, a.data, a.len * sizeof(typename ListType::CElementType));
  std::sort(result.data, result.data + result.len, SortKeyLess<Descending, typename ListType::CElementType>);
  return result;
}

template <typename ListType, bool Descending>
U64ListStruct ArgSort(ListType keys, void *exec_context) {
  if (keys.len == 0) {
    return {nullptr, 0};
  }
  auto *exec_ctx = static_cast<ExecContext *>(exec_context);
  auto *indices = reinterpret_cast<uint64_t *>(exec_ctx->arena.Allocate(keys.len * sizeof(uint64_t)));
  std::iota(indices, indices + keys.len, uint64_t{0});
  std::sort(indices, indices + keys.len, [keys](uint64_t lhs, uint64_t rhs) {
    if (SortKeyLess<Descending>(keys.data[lhs], keys.data[rhs])) {
      return true;
    }
    if (SortKeyLess<Descending>(keys.data[rhs], keys.data[lhs])) {
      return false;
    }
    return lhs < rhs;
  });
  return {indices, keys.len};
}

template <typename ListType, bool Descending>
U64ListStruct ArgSortWithOrder(ListType keys, U64ListStruct order, void *exec_context) {
  if (order.len == 0) {
    return {nullptr, 0};
  }
  auto *exec_ctx = static_cast<ExecContext *>(exec_context);
  // Validate the complete input before the comparator can access any key.
  for (uint64_t i = 0; i < order.len; ++i) {
    if (order.data[i] >= keys.len) {
      exec_ctx->AddError(std::string(Descending ? "ArgSortDesc" : "ArgSortAsc") +
                         ": order index out of range at position " + std::to_string(i) +
                         ", index: " + std::to_string(order.data[i]) + ", keys len: " + std::to_string(keys.len));
      return {nullptr, 0};
    }
  }
  auto *indices = reinterpret_cast<uint64_t *>(exec_ctx->arena.Allocate(order.len * sizeof(uint64_t)));
  memcpy(indices, order.data, order.len * sizeof(uint64_t));
  // Preserve earlier sorts within equal keys, enabling least-significant-key-first sorting.
  std::stable_sort(indices, indices + order.len, [keys](uint64_t lhs, uint64_t rhs) {
    return SortKeyLess<Descending>(keys.data[lhs], keys.data[rhs]);
  });
  return {indices, order.len};
}

llvm::Value *CallBuiltinTruncateFunction(const FunctionSignature & /*sign*/,
                                         const std::vector<llvm::Type *> & /*arg_llvm_type_list*/,
                                         const std::vector<llvm::Value *> &arg_llvm_value_list, IRCodeGenContext &ctx) {
  llvm::Value *new_len = ctx.builder.CreateZExt(arg_llvm_value_list[1], llvm::Type::getInt64Ty(ctx.context));
  llvm::Value *old_len = ctx.builder.CreateExtractValue(arg_llvm_value_list[0], {1}, "old_len");
  llvm::Value *cmp = ctx.builder.CreateICmpULT(new_len, old_len, "cmp_len");
  llvm::Value *final_len = ctx.builder.CreateSelect(cmp, new_len, old_len, "final_len");
  return ctx.builder.CreateInsertValue(arg_llvm_value_list[0], final_len, {1}, "result");
}

template <typename ListType, typename OffsetType, typename LengthType>
ListType ListSlice(ListType list, OffsetType offset, LengthType length) {
  if (offset >= list.len || length == 0) {
    return {nullptr, 0};
  }
  return {list.data + offset, std::min<uint64_t>(length, list.len - offset)};
}

template <typename ListType>
uint32_t MurmurHash3X8632(ListType a) {
  uint32_t result;
  // The upstream int-length interface requires the byte size to fit in INT_MAX.
  MurmurHash3_x86_32(a.data, static_cast<int>(a.len * sizeof(typename ListType::CElementType)), 0x9747b28c, &result);
  return result;
}

template <typename InputListType, typename OutputListType>
OutputListType ListCastNumericToNumeric(InputListType a, void *exec_context) {
  auto *exec_ctx = reinterpret_cast<ExecContext *>(exec_context);
  OutputListType result;
  result.data = reinterpret_cast<typename OutputListType::CElementType *>(
      exec_ctx->arena.Allocate(a.len * sizeof(typename OutputListType::CElementType)));
  result.len = a.len;
  for (uint64_t i = 0; i < a.len; i++) {
    result.data[i] = static_cast<typename OutputListType::CElementType>(a.data[i]);  // NOLINT
  }
  return result;
}

template <typename InputListType>
StringListStruct ListCastNumericToString(InputListType a, void *exec_context) {
  auto *exec_ctx = reinterpret_cast<ExecContext *>(exec_context);
  StringListStruct result;
  result.data = reinterpret_cast<StringStruct *>(exec_ctx->arena.Allocate(a.len * sizeof(StringStruct)));
  result.len = a.len;
  std::array<char, 64> buf;
  for (uint64_t i = 0; i < a.len; i++) {
    auto [ptr, ec] = std::to_chars(buf.data(), buf.data() + buf.size(), a.data[i]);
    int written = static_cast<int>(ptr - buf.data());
    result.data[i].data = reinterpret_cast<char *>(exec_ctx->arena.Allocate(written));
    memcpy(result.data[i].data, buf.data(), written);
    result.data[i].len = written;
  }
  return result;
}

template <typename OutputListType>
OutputListType ListCastStringToNumeric(StringListStruct a, void *exec_context) {
  if (a.len == 0) {
    return {nullptr, 0};
  }
  auto *exec_ctx = reinterpret_cast<ExecContext *>(exec_context);
  OutputListType result;
  result.data = reinterpret_cast<typename OutputListType::CElementType *>(
      exec_ctx->arena.Allocate(a.len * sizeof(typename OutputListType::CElementType)));
  result.len = a.len;
  for (uint64_t i = 0; i < a.len; i++) {
    typename OutputListType::CElementType val{};
    if (const auto error = ParseStringToInteger(a.data[i], &val); error != std::errc{}) {
      exec_ctx->AddError(std::string(StringToIntegerErrorMessage(error)) + " at index " + std::to_string(i));
      return {nullptr, 0};
    }
    result.data[i] = val;
  }
  return result;
}

template <typename ListType>
ListType Unique(ListType a, void *exec_context) {
  auto *exec_ctx = reinterpret_cast<ExecContext *>(exec_context);
  ListType result;
  result.data = reinterpret_cast<typename ListType::CElementType *>(
      exec_ctx->arena.Allocate(a.len * sizeof(typename ListType::CElementType)));
  using Key = typename ListType::CElementType;
  std::unordered_set<Key, NumericKeyHash<Key>, NumericKeyEqual<Key>> seen;
  seen.reserve(a.len);
  uint64_t idx = 0;
  for (uint64_t i = 0; i < a.len; ++i) {
    if (seen.emplace(a.data[i]).second) {
      result.data[idx++] = a.data[i];
    }
  }
  result.len = idx;
  return result;
}

inline StringListStruct CrossJoinString(StringListStruct a, StringListStruct b, StringStruct sep, void *exec_context) {
  auto *exec_ctx = reinterpret_cast<ExecContext *>(exec_context);
  uint64_t total_elems = a.len * b.len;
  if (total_elems == 0) {
    return {nullptr, 0};
  }
  uint64_t a_bytes = 0;
  for (uint64_t i = 0; i < a.len; ++i) {
    a_bytes += a.data[i].len;
  }
  uint64_t b_bytes = 0;
  for (uint64_t j = 0; j < b.len; ++j) {
    b_bytes += b.data[j].len;
  }
  // Each output element contributes (|a[i]| + |sep| + |b[j]|) bytes; summed:
  //   sum_i sum_j (|a[i]| + |sep| + |b[j]|)
  // = b.len * sum_i |a[i]| + a.len * sum_j |b[j]| + a.len * b.len * |sep|
  uint64_t total_bytes = (a_bytes * b.len) + (b_bytes * a.len) + (total_elems * sep.len);

  StringListStruct result;
  result.len = total_elems;
  result.data = reinterpret_cast<StringStruct *>(exec_ctx->arena.Allocate(total_elems * sizeof(StringStruct)));
  char *buf = total_bytes == 0 ? nullptr : reinterpret_cast<char *>(exec_ctx->arena.Allocate(total_bytes));

  char *cursor = buf;
  uint64_t out_idx = 0;
  for (uint64_t i = 0; i < a.len; ++i) {
    const StringStruct av = a.data[i];
    for (uint64_t j = 0; j < b.len; ++j) {
      const StringStruct bv = b.data[j];
      char *start = cursor;
      if (av.len > 0) {
        memcpy(cursor, av.data, av.len);
        cursor += av.len;
      }
      if (sep.len > 0) {
        memcpy(cursor, sep.data, sep.len);
        cursor += sep.len;
      }
      if (bv.len > 0) {
        memcpy(cursor, bv.data, bv.len);
        cursor += bv.len;
      }
      result.data[out_idx].data = start;
      result.data[out_idx].len = av.len + sep.len + bv.len;
      ++out_idx;
    }
  }
  return result;
}

inline StringListStruct UniqueString(StringListStruct a, void *exec_context) {
  auto *exec_ctx = reinterpret_cast<ExecContext *>(exec_context);
  StringListStruct result;
  result.data = reinterpret_cast<StringStruct *>(exec_ctx->arena.Allocate(a.len * sizeof(StringStruct)));
  std::unordered_set<std::string_view> seen;
  seen.reserve(a.len);
  uint64_t idx = 0;
  for (uint64_t i = 0; i < a.len; ++i) {
    std::string_view sv(a.data[i].data, a.data[i].len);
    if (seen.emplace(sv).second) {
      result.data[idx++] = a.data[i];
    }
  }
  result.len = idx;
  return result;
}

Status InitCrossJoinFunc(FunctionRegistry *reg) {
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("CrossJoin", {ValueType::kStringList, ValueType::kStringList, ValueType::kString},
                        ValueType::kStringList),
      reinterpret_cast<void *>(CrossJoinString)));
  return Status::OK();
}

inline StringListStruct ZipConcatString(StringListStruct a, StringListStruct b, StringStruct sep, void *exec_context) {
  auto *exec_ctx = reinterpret_cast<ExecContext *>(exec_context);
  if (a.len != b.len) {
    exec_ctx->AddError("ZipConcat: lhs and rhs len mismatch, lhs len: " + std::to_string(a.len) +
                       ", rhs len: " + std::to_string(b.len));
    return {nullptr, 0};
  }

  StringListStruct result;
  result.len = a.len;
  if (a.len == 0) {
    result.data = nullptr;
    return result;
  }
  // First pass: total bytes for the output buffer.
  //   sum_i (|a[i]| + |sep| + |b[i]|) = (sum |a|) + (sum |b|) + n * |sep|
  uint64_t total_bytes = 0;
  for (uint64_t i = 0; i < a.len; ++i) {
    total_bytes += a.data[i].len + sep.len + b.data[i].len;
  }

  result.data = reinterpret_cast<StringStruct *>(exec_ctx->arena.Allocate(a.len * sizeof(StringStruct)));
  char *buf = total_bytes == 0 ? nullptr : reinterpret_cast<char *>(exec_ctx->arena.Allocate(total_bytes));

  char *cursor = buf;
  for (uint64_t i = 0; i < a.len; ++i) {
    const StringStruct av = a.data[i];
    const StringStruct bv = b.data[i];
    char *start = cursor;
    if (av.len > 0) {
      memcpy(cursor, av.data, av.len);
      cursor += av.len;
    }
    if (sep.len > 0) {
      memcpy(cursor, sep.data, sep.len);
      cursor += sep.len;
    }
    if (bv.len > 0) {
      memcpy(cursor, bv.data, bv.len);
      cursor += bv.len;
    }
    result.data[i].data = start;
    result.data[i].len = av.len + sep.len + bv.len;
  }
  return result;
}

Status InitZipConcatFunc(FunctionRegistry *reg) {
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ZipConcat", {ValueType::kStringList, ValueType::kStringList, ValueType::kString},
                        ValueType::kStringList),
      reinterpret_cast<void *>(ZipConcatString)));
  return Status::OK();
}

Status InitUniqueFunc(FunctionRegistry *reg) {
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("Unique", {ValueType::kU8List}, ValueType::kU8List),
                                            reinterpret_cast<void *>(Unique<U8ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("Unique", {ValueType::kU16List}, ValueType::kU16List),
                                            reinterpret_cast<void *>(Unique<U16ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("Unique", {ValueType::kU32List}, ValueType::kU32List),
                                            reinterpret_cast<void *>(Unique<U32ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("Unique", {ValueType::kU64List}, ValueType::kU64List),
                                            reinterpret_cast<void *>(Unique<U64ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("Unique", {ValueType::kI8List}, ValueType::kI8List),
                                            reinterpret_cast<void *>(Unique<I8ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("Unique", {ValueType::kI16List}, ValueType::kI16List),
                                            reinterpret_cast<void *>(Unique<I16ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("Unique", {ValueType::kI32List}, ValueType::kI32List),
                                            reinterpret_cast<void *>(Unique<I32ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("Unique", {ValueType::kI64List}, ValueType::kI64List),
                                            reinterpret_cast<void *>(Unique<I64ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("Unique", {ValueType::kF32List}, ValueType::kF32List),
                                            reinterpret_cast<void *>(Unique<F32ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("Unique", {ValueType::kF64List}, ValueType::kF64List),
                                            reinterpret_cast<void *>(Unique<F64ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("Unique", {ValueType::kStringList}, ValueType::kStringList),
      reinterpret_cast<void *>(UniqueString)));
  return Status::OK();
}

Status InitListConcatFunc(FunctionRegistry *reg) {
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListConcat", {ValueType::kU8List, ValueType::kU8List}, ValueType::kU8List),
      reinterpret_cast<void *>(ListConcat<U8ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListConcat", {ValueType::kU16List, ValueType::kU16List}, ValueType::kU16List),
      reinterpret_cast<void *>(ListConcat<U16ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListConcat", {ValueType::kU32List, ValueType::kU32List}, ValueType::kU32List),
      reinterpret_cast<void *>(ListConcat<U32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListConcat", {ValueType::kU64List, ValueType::kU64List}, ValueType::kU64List),
      reinterpret_cast<void *>(ListConcat<U64ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListConcat", {ValueType::kI8List, ValueType::kI8List}, ValueType::kI8List),
      reinterpret_cast<void *>(ListConcat<I8ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListConcat", {ValueType::kI16List, ValueType::kI16List}, ValueType::kI16List),
      reinterpret_cast<void *>(ListConcat<I16ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListConcat", {ValueType::kI32List, ValueType::kI32List}, ValueType::kI32List),
      reinterpret_cast<void *>(ListConcat<I32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListConcat", {ValueType::kI64List, ValueType::kI64List}, ValueType::kI64List),
      reinterpret_cast<void *>(ListConcat<I64ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListConcat", {ValueType::kF32List, ValueType::kF32List}, ValueType::kF32List),
      reinterpret_cast<void *>(ListConcat<F32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListConcat", {ValueType::kF64List, ValueType::kF64List}, ValueType::kF64List),
      reinterpret_cast<void *>(ListConcat<F64ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListConcat", {ValueType::kStringList, ValueType::kStringList}, ValueType::kStringList),
      reinterpret_cast<void *>(ListConcat<StringListStruct>)));
  return Status::OK();
}

Status InitInFunc(FunctionRegistry *reg) {
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFunc(FunctionSignature("in", {ValueType::kU8, ValueType::kU8List}, ValueType::kU8),
                                 reinterpret_cast<void *>(IsInList<U8ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFunc(FunctionSignature("in", {ValueType::kU16, ValueType::kU16List}, ValueType::kU8),
                                 reinterpret_cast<void *>(IsInList<U16ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFunc(FunctionSignature("in", {ValueType::kU32, ValueType::kU32List}, ValueType::kU8),
                                 reinterpret_cast<void *>(IsInList<U32ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFunc(FunctionSignature("in", {ValueType::kU64, ValueType::kU64List}, ValueType::kU8),
                                 reinterpret_cast<void *>(IsInList<U64ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFunc(FunctionSignature("in", {ValueType::kI8, ValueType::kI8List}, ValueType::kU8),
                                 reinterpret_cast<void *>(IsInList<I8ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFunc(FunctionSignature("in", {ValueType::kI16, ValueType::kI16List}, ValueType::kU8),
                                 reinterpret_cast<void *>(IsInList<I16ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFunc(FunctionSignature("in", {ValueType::kI32, ValueType::kI32List}, ValueType::kU8),
                                 reinterpret_cast<void *>(IsInList<I32ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFunc(FunctionSignature("in", {ValueType::kI64, ValueType::kI64List}, ValueType::kU8),
                                 reinterpret_cast<void *>(IsInList<I64ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFunc(FunctionSignature("in", {ValueType::kF32, ValueType::kF32List}, ValueType::kU8),
                                 reinterpret_cast<void *>(IsInList<F32ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFunc(FunctionSignature("in", {ValueType::kF64, ValueType::kF64List}, ValueType::kU8),
                                 reinterpret_cast<void *>(IsInList<F64ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFunc(FunctionSignature("in", {ValueType::kString, ValueType::kStringList}, ValueType::kU8),
                                 reinterpret_cast<void *>(IsInStringList)));
  return Status::OK();
}

Status InitLenFunc(FunctionRegistry *reg) {
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(FunctionSignature("Len", {ValueType::kU8List}, ValueType::kU64),
                                                 CallBuiltinLenFunction));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(FunctionSignature("Len", {ValueType::kU16List}, ValueType::kU64),
                                                 CallBuiltinLenFunction));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(FunctionSignature("Len", {ValueType::kU32List}, ValueType::kU64),
                                                 CallBuiltinLenFunction));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(FunctionSignature("Len", {ValueType::kU64List}, ValueType::kU64),
                                                 CallBuiltinLenFunction));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(FunctionSignature("Len", {ValueType::kI8List}, ValueType::kU64),
                                                 CallBuiltinLenFunction));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(FunctionSignature("Len", {ValueType::kI16List}, ValueType::kU64),
                                                 CallBuiltinLenFunction));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(FunctionSignature("Len", {ValueType::kI32List}, ValueType::kU64),
                                                 CallBuiltinLenFunction));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(FunctionSignature("Len", {ValueType::kI64List}, ValueType::kU64),
                                                 CallBuiltinLenFunction));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(FunctionSignature("Len", {ValueType::kF32List}, ValueType::kU64),
                                                 CallBuiltinLenFunction));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(FunctionSignature("Len", {ValueType::kF64List}, ValueType::kU64),
                                                 CallBuiltinLenFunction));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(FunctionSignature("Len", {ValueType::kStringList}, ValueType::kU64),
                                                 CallBuiltinLenFunction));
  return Status::OK();
}

template <typename ListType>
Status InitSortForType(FunctionRegistry *reg, ValueType list_type) {
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("SortAsc", {list_type}, list_type),
                                                         reinterpret_cast<void *>(Sort<ListType, false>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("SortDesc", {list_type}, list_type),
                                                         reinterpret_cast<void *>(Sort<ListType, true>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("ArgSortAsc", {list_type}, ValueType::kU64List),
                                            reinterpret_cast<void *>(ArgSort<ListType, false>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("ArgSortDesc", {list_type}, ValueType::kU64List),
                                            reinterpret_cast<void *>(ArgSort<ListType, true>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ArgSortAsc", {list_type, ValueType::kU64List}, ValueType::kU64List),
      reinterpret_cast<void *>(ArgSortWithOrder<ListType, false>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ArgSortDesc", {list_type, ValueType::kU64List}, ValueType::kU64List),
      reinterpret_cast<void *>(ArgSortWithOrder<ListType, true>)));
  return Status::OK();
}

Status InitSortFunc(FunctionRegistry *reg) {
  JF_RETURN_NOT_OK(InitSortForType<U8ListStruct>(reg, ValueType::kU8List));
  JF_RETURN_NOT_OK(InitSortForType<U16ListStruct>(reg, ValueType::kU16List));
  JF_RETURN_NOT_OK(InitSortForType<U32ListStruct>(reg, ValueType::kU32List));
  JF_RETURN_NOT_OK(InitSortForType<U64ListStruct>(reg, ValueType::kU64List));
  JF_RETURN_NOT_OK(InitSortForType<I8ListStruct>(reg, ValueType::kI8List));
  JF_RETURN_NOT_OK(InitSortForType<I16ListStruct>(reg, ValueType::kI16List));
  JF_RETURN_NOT_OK(InitSortForType<I32ListStruct>(reg, ValueType::kI32List));
  JF_RETURN_NOT_OK(InitSortForType<I64ListStruct>(reg, ValueType::kI64List));
  JF_RETURN_NOT_OK(InitSortForType<F32ListStruct>(reg, ValueType::kF32List));
  JF_RETURN_NOT_OK(InitSortForType<F64ListStruct>(reg, ValueType::kF64List));
  JF_RETURN_NOT_OK(InitSortForType<StringListStruct>(reg, ValueType::kStringList));
  return Status::OK();
}

Status InitTruncateFunc(FunctionRegistry *reg) {
  for (auto type : {ValueType::kU8List, ValueType::kU16List, ValueType::kU32List, ValueType::kU64List,
                    ValueType::kI8List, ValueType::kI16List, ValueType::kI32List, ValueType::kI64List,
                    ValueType::kF32List, ValueType::kF64List, ValueType::kStringList}) {
    for (auto length_type : {ValueType::kU32, ValueType::kU64}) {
      JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(FunctionSignature("Truncate", {type, length_type}, type),
                                                     CallBuiltinTruncateFunction));
    }
  }
  return Status::OK();
}

template <typename ListType>
Status InitListSliceForType(FunctionRegistry *reg, ValueType list_type) {
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFunc(
      FunctionSignature("ListSlice", {list_type, ValueType::kU32, ValueType::kU32}, list_type),
      reinterpret_cast<void *>(ListSlice<ListType, uint32_t, uint32_t>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFunc(
      FunctionSignature("ListSlice", {list_type, ValueType::kU32, ValueType::kU64}, list_type),
      reinterpret_cast<void *>(ListSlice<ListType, uint32_t, uint64_t>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFunc(
      FunctionSignature("ListSlice", {list_type, ValueType::kU64, ValueType::kU32}, list_type),
      reinterpret_cast<void *>(ListSlice<ListType, uint64_t, uint32_t>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFunc(
      FunctionSignature("ListSlice", {list_type, ValueType::kU64, ValueType::kU64}, list_type),
      reinterpret_cast<void *>(ListSlice<ListType, uint64_t, uint64_t>)));
  return Status::OK();
}

Status InitListSliceFunc(FunctionRegistry *reg) {
  JF_RETURN_NOT_OK(InitListSliceForType<U8ListStruct>(reg, ValueType::kU8List));
  JF_RETURN_NOT_OK(InitListSliceForType<U16ListStruct>(reg, ValueType::kU16List));
  JF_RETURN_NOT_OK(InitListSliceForType<U32ListStruct>(reg, ValueType::kU32List));
  JF_RETURN_NOT_OK(InitListSliceForType<U64ListStruct>(reg, ValueType::kU64List));
  JF_RETURN_NOT_OK(InitListSliceForType<I8ListStruct>(reg, ValueType::kI8List));
  JF_RETURN_NOT_OK(InitListSliceForType<I16ListStruct>(reg, ValueType::kI16List));
  JF_RETURN_NOT_OK(InitListSliceForType<I32ListStruct>(reg, ValueType::kI32List));
  JF_RETURN_NOT_OK(InitListSliceForType<I64ListStruct>(reg, ValueType::kI64List));
  JF_RETURN_NOT_OK(InitListSliceForType<F32ListStruct>(reg, ValueType::kF32List));
  JF_RETURN_NOT_OK(InitListSliceForType<F64ListStruct>(reg, ValueType::kF64List));
  JF_RETURN_NOT_OK(InitListSliceForType<StringListStruct>(reg, ValueType::kStringList));
  return Status::OK();
}

Status InitHashFunc(FunctionRegistry *reg) {
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFunc(FunctionSignature("MurmurHash3X8632", {ValueType::kU8List}, ValueType::kU32),
                                 reinterpret_cast<void *>(MurmurHash3X8632<U8ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFunc(FunctionSignature("MurmurHash3X8632", {ValueType::kU16List}, ValueType::kU32),
                                 reinterpret_cast<void *>(MurmurHash3X8632<U16ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFunc(FunctionSignature("MurmurHash3X8632", {ValueType::kU32List}, ValueType::kU32),
                                 reinterpret_cast<void *>(MurmurHash3X8632<U32ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFunc(FunctionSignature("MurmurHash3X8632", {ValueType::kU64List}, ValueType::kU32),
                                 reinterpret_cast<void *>(MurmurHash3X8632<U64ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFunc(FunctionSignature("MurmurHash3X8632", {ValueType::kI8List}, ValueType::kU32),
                                 reinterpret_cast<void *>(MurmurHash3X8632<I8ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFunc(FunctionSignature("MurmurHash3X8632", {ValueType::kI16List}, ValueType::kU32),
                                 reinterpret_cast<void *>(MurmurHash3X8632<I16ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFunc(FunctionSignature("MurmurHash3X8632", {ValueType::kI32List}, ValueType::kU32),
                                 reinterpret_cast<void *>(MurmurHash3X8632<I32ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFunc(FunctionSignature("MurmurHash3X8632", {ValueType::kI64List}, ValueType::kU32),
                                 reinterpret_cast<void *>(MurmurHash3X8632<I64ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFunc(FunctionSignature("MurmurHash3X8632", {ValueType::kF32List}, ValueType::kU32),
                                 reinterpret_cast<void *>(MurmurHash3X8632<F32ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFunc(FunctionSignature("MurmurHash3X8632", {ValueType::kF64List}, ValueType::kU32),
                                 reinterpret_cast<void *>(MurmurHash3X8632<F64ListStruct>)));
  return Status::OK();
}

template <typename InputListType, typename OutputListType>
Status RegisterNumericListCast(FunctionRegistry *reg, const std::string &func_name, ValueType input_list_vt,
                               ValueType output_list_vt) {
  if (input_list_vt == output_list_vt) {
    return Status::OK();
  }
  return reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature(func_name, {input_list_vt}, output_list_vt),
      reinterpret_cast<void *>(ListCastNumericToNumeric<InputListType, OutputListType>));
}

template <typename OutputListType>
Status RegisterAllInputsForNumericListCast(FunctionRegistry *reg, const std::string &func_name,
                                           ValueType output_list_vt) {
  JF_RETURN_NOT_OK(
      (RegisterNumericListCast<U8ListStruct, OutputListType>(reg, func_name, ValueType::kU8List, output_list_vt)));
  JF_RETURN_NOT_OK(
      (RegisterNumericListCast<I8ListStruct, OutputListType>(reg, func_name, ValueType::kI8List, output_list_vt)));
  JF_RETURN_NOT_OK(
      (RegisterNumericListCast<U16ListStruct, OutputListType>(reg, func_name, ValueType::kU16List, output_list_vt)));
  JF_RETURN_NOT_OK(
      (RegisterNumericListCast<I16ListStruct, OutputListType>(reg, func_name, ValueType::kI16List, output_list_vt)));
  JF_RETURN_NOT_OK(
      (RegisterNumericListCast<U32ListStruct, OutputListType>(reg, func_name, ValueType::kU32List, output_list_vt)));
  JF_RETURN_NOT_OK(
      (RegisterNumericListCast<I32ListStruct, OutputListType>(reg, func_name, ValueType::kI32List, output_list_vt)));
  JF_RETURN_NOT_OK(
      (RegisterNumericListCast<U64ListStruct, OutputListType>(reg, func_name, ValueType::kU64List, output_list_vt)));
  JF_RETURN_NOT_OK(
      (RegisterNumericListCast<I64ListStruct, OutputListType>(reg, func_name, ValueType::kI64List, output_list_vt)));
  JF_RETURN_NOT_OK(
      (RegisterNumericListCast<F32ListStruct, OutputListType>(reg, func_name, ValueType::kF32List, output_list_vt)));
  JF_RETURN_NOT_OK(
      (RegisterNumericListCast<F64ListStruct, OutputListType>(reg, func_name, ValueType::kF64List, output_list_vt)));
  if constexpr (!std::is_floating_point_v<typename OutputListType::CElementType>) {
    JF_RETURN_NOT_OK(
        reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature(func_name, {ValueType::kStringList}, output_list_vt),
                                              reinterpret_cast<void *>(ListCastStringToNumeric<OutputListType>)));
  }
  return Status::OK();
}

Status InitListCastFunc(FunctionRegistry *reg) {
  JF_RETURN_NOT_OK(RegisterAllInputsForNumericListCast<U8ListStruct>(reg, "CastU8List", ValueType::kU8List));
  JF_RETURN_NOT_OK(RegisterAllInputsForNumericListCast<I8ListStruct>(reg, "CastI8List", ValueType::kI8List));
  JF_RETURN_NOT_OK(RegisterAllInputsForNumericListCast<U16ListStruct>(reg, "CastU16List", ValueType::kU16List));
  JF_RETURN_NOT_OK(RegisterAllInputsForNumericListCast<I16ListStruct>(reg, "CastI16List", ValueType::kI16List));
  JF_RETURN_NOT_OK(RegisterAllInputsForNumericListCast<U32ListStruct>(reg, "CastU32List", ValueType::kU32List));
  JF_RETURN_NOT_OK(RegisterAllInputsForNumericListCast<I32ListStruct>(reg, "CastI32List", ValueType::kI32List));
  JF_RETURN_NOT_OK(RegisterAllInputsForNumericListCast<U64ListStruct>(reg, "CastU64List", ValueType::kU64List));
  JF_RETURN_NOT_OK(RegisterAllInputsForNumericListCast<I64ListStruct>(reg, "CastI64List", ValueType::kI64List));
  JF_RETURN_NOT_OK(RegisterAllInputsForNumericListCast<F32ListStruct>(reg, "CastF32List", ValueType::kF32List));
  JF_RETURN_NOT_OK(RegisterAllInputsForNumericListCast<F64ListStruct>(reg, "CastF64List", ValueType::kF64List));

  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("CastStringList", {ValueType::kU8List}, ValueType::kStringList),
      reinterpret_cast<void *>(ListCastNumericToString<U8ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("CastStringList", {ValueType::kI8List}, ValueType::kStringList),
      reinterpret_cast<void *>(ListCastNumericToString<I8ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("CastStringList", {ValueType::kU16List}, ValueType::kStringList),
      reinterpret_cast<void *>(ListCastNumericToString<U16ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("CastStringList", {ValueType::kI16List}, ValueType::kStringList),
      reinterpret_cast<void *>(ListCastNumericToString<I16ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("CastStringList", {ValueType::kU32List}, ValueType::kStringList),
      reinterpret_cast<void *>(ListCastNumericToString<U32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("CastStringList", {ValueType::kI32List}, ValueType::kStringList),
      reinterpret_cast<void *>(ListCastNumericToString<I32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("CastStringList", {ValueType::kU64List}, ValueType::kStringList),
      reinterpret_cast<void *>(ListCastNumericToString<U64ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("CastStringList", {ValueType::kI64List}, ValueType::kStringList),
      reinterpret_cast<void *>(ListCastNumericToString<I64ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("CastStringList", {ValueType::kF32List}, ValueType::kStringList),
      reinterpret_cast<void *>(ListCastNumericToString<F32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("CastStringList", {ValueType::kF64List}, ValueType::kStringList),
      reinterpret_cast<void *>(ListCastNumericToString<F64ListStruct>)));

  return Status::OK();
}

}  // namespace

Status InitListBasicFunc(FunctionRegistry *reg) {
  JF_RETURN_NOT_OK(InitListConcatFunc(reg));
  JF_RETURN_NOT_OK(InitInFunc(reg));
  JF_RETURN_NOT_OK(InitLenFunc(reg));
  JF_RETURN_NOT_OK(InitSortFunc(reg));
  JF_RETURN_NOT_OK(InitTruncateFunc(reg));
  JF_RETURN_NOT_OK(InitListSliceFunc(reg));
  JF_RETURN_NOT_OK(InitHashFunc(reg));
  JF_RETURN_NOT_OK(InitListCastFunc(reg));
  JF_RETURN_NOT_OK(InitUniqueFunc(reg));
  JF_RETURN_NOT_OK(InitCrossJoinFunc(reg));
  JF_RETURN_NOT_OK(InitZipConcatFunc(reg));
  return Status::OK();
}

}  // namespace jitfusion
