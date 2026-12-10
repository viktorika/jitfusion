/*
 * @Author: victorika
 * @Date: 2026-02-09 15:09:08
 * @Last Modified by: victorika
 * @Last Modified time: 2026-12-08 13:00:28
 */
#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstring>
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

template <typename ListType>
inline typename ListType::CElementType *PartitionNaNsLast(ListType list) {
  auto *end = list.data + list.len;
  if constexpr (std::is_floating_point_v<typename ListType::CElementType>) {
    // Keep NaNs out of std::sort's strict-weak-order comparisons.
    return std::partition(list.data, end, [](auto value) { return !std::isnan(value); });
  }
  return end;
}

template <typename ListType>
inline ListType SortAsc(ListType a, void *exec_context) {
  if (a.len == 0) {
    return {nullptr, 0};
  }
  auto *exec_ctx = reinterpret_cast<ExecContext *>(exec_context);
  ListType result;
  result.data = reinterpret_cast<typename ListType::CElementType *>(
      exec_ctx->arena.Allocate((a.len) * sizeof(typename ListType::CElementType)));
  result.len = a.len;
  memcpy(result.data, a.data, a.len * sizeof(typename ListType::CElementType));
  auto *numeric_end = PartitionNaNsLast(result);
  std::sort(result.data, numeric_end);
  return result;
}

template <typename ListType>
inline ListType SortDesc(ListType a, void *exec_context) {
  if (a.len == 0) {
    return {nullptr, 0};
  }
  auto *exec_ctx = reinterpret_cast<ExecContext *>(exec_context);
  ListType result;
  result.data = reinterpret_cast<typename ListType::CElementType *>(
      exec_ctx->arena.Allocate((a.len) * sizeof(typename ListType::CElementType)));
  result.len = a.len;
  memcpy(result.data, a.data, a.len * sizeof(typename ListType::CElementType));
  auto *numeric_end = PartitionNaNsLast(result);
  std::sort(result.data, numeric_end, std::greater<typename ListType::CElementType>());
  return result;
}

llvm::Value *CallBuiltinTruncateFunction(const FunctionSignature & /*sign*/,
                                         const std::vector<llvm::Type *> &arg_llvm_type_list,
                                         const std::vector<llvm::Value *> &arg_llvm_value_list, IRCodeGenContext &ctx) {
  llvm::Value *result_ptr = ctx.builder.CreateAlloca(arg_llvm_type_list[0], nullptr, "create result ptr");
  ctx.builder.CreateStore(arg_llvm_value_list[0], result_ptr);
  llvm::Value *len_ptr = ctx.builder.CreateGEP(arg_llvm_type_list[0], result_ptr,
                                               {llvm::ConstantInt::get(llvm::Type::getInt32Ty(ctx.context), 0),
                                                llvm::ConstantInt::get(llvm::Type::getInt32Ty(ctx.context), 1)},
                                               "load len_ptr");

  llvm::Value *new_len = arg_llvm_value_list[1];
  llvm::Value *old_len = ctx.builder.CreateLoad(llvm::Type::getInt32Ty(ctx.context), len_ptr, "old_len");
  llvm::Value *cmp = ctx.builder.CreateICmpULT(new_len, old_len, "cmp_len");
  llvm::Value *final_len = ctx.builder.CreateSelect(cmp, new_len, old_len, "final_len");
  ctx.builder.CreateStore(final_len, len_ptr);
  llvm::Value *result = ctx.builder.CreateLoad(arg_llvm_type_list[0], result_ptr, "result");
  return result;
}

template <typename ListType>
uint32_t MurmurHash3X8632(ListType a) {
  uint32_t result;
  MurmurHash3_x86_32(a.data, a.len * sizeof(typename ListType::CElementType), 0x9747b28c, &result);
  return result;
}

template <typename InputListType, typename OutputListType>
OutputListType ListCastNumericToNumeric(InputListType a, void *exec_context) {
  auto *exec_ctx = reinterpret_cast<ExecContext *>(exec_context);
  OutputListType result;
  result.data = reinterpret_cast<typename OutputListType::CElementType *>(
      exec_ctx->arena.Allocate(a.len * sizeof(typename OutputListType::CElementType)));
  result.len = a.len;
  for (uint32_t i = 0; i < a.len; i++) {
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
  for (uint32_t i = 0; i < a.len; i++) {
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
  for (uint32_t i = 0; i < a.len; i++) {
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
  uint32_t idx = 0;
  for (uint32_t i = 0; i < a.len; ++i) {
    if (seen.emplace(a.data[i]).second) {
      result.data[idx++] = a.data[i];
    }
  }
  result.len = idx;
  return result;
}

inline StringListStruct CrossJoinString(StringListStruct a, StringListStruct b, StringStruct sep, void *exec_context) {
  auto *exec_ctx = reinterpret_cast<ExecContext *>(exec_context);
  StringListStruct result;
  uint64_t total_elems = static_cast<uint64_t>(a.len) * static_cast<uint64_t>(b.len);
  result.len = static_cast<uint32_t>(total_elems);
  if (total_elems == 0) {
    result.data = nullptr;
    return result;
  }

  uint64_t a_bytes = 0;
  for (uint32_t i = 0; i < a.len; ++i) {
    a_bytes += a.data[i].len;
  }
  uint64_t b_bytes = 0;
  for (uint32_t j = 0; j < b.len; ++j) {
    b_bytes += b.data[j].len;
  }
  // Each output element contributes (|a[i]| + |sep| + |b[j]|) bytes; summed:
  //   sum_i sum_j (|a[i]| + |sep| + |b[j]|)
  // = b.len * sum_i |a[i]| + a.len * sum_j |b[j]| + a.len * b.len * |sep|
  uint64_t total_bytes = (a_bytes * b.len) + (b_bytes * a.len) + (total_elems * sep.len);

  result.data = reinterpret_cast<StringStruct *>(exec_ctx->arena.Allocate(total_elems * sizeof(StringStruct)));
  char *buf = total_bytes == 0 ? nullptr : reinterpret_cast<char *>(exec_ctx->arena.Allocate(total_bytes));

  char *cursor = buf;
  uint32_t out_idx = 0;
  for (uint32_t i = 0; i < a.len; ++i) {
    const StringStruct av = a.data[i];
    for (uint32_t j = 0; j < b.len; ++j) {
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
      result.data[out_idx].len = static_cast<uint32_t>(cursor - start);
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
  uint32_t idx = 0;
  for (uint32_t i = 0; i < a.len; ++i) {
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
  for (uint32_t i = 0; i < a.len; ++i) {
    total_bytes += a.data[i].len;
    total_bytes += b.data[i].len;
  }
  total_bytes += static_cast<uint64_t>(a.len) * sep.len;

  result.data = reinterpret_cast<StringStruct *>(exec_ctx->arena.Allocate(a.len * sizeof(StringStruct)));
  char *buf = total_bytes == 0 ? nullptr : reinterpret_cast<char *>(exec_ctx->arena.Allocate(total_bytes));

  char *cursor = buf;
  for (uint32_t i = 0; i < a.len; ++i) {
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
    result.data[i].len = static_cast<uint32_t>(cursor - start);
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
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(FunctionSignature("Len", {ValueType::kU8List}, ValueType::kU32),
                                                 CallBuiltinLenFunction));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(FunctionSignature("Len", {ValueType::kU16List}, ValueType::kU32),
                                                 CallBuiltinLenFunction));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(FunctionSignature("Len", {ValueType::kU32List}, ValueType::kU32),
                                                 CallBuiltinLenFunction));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(FunctionSignature("Len", {ValueType::kU64List}, ValueType::kU32),
                                                 CallBuiltinLenFunction));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(FunctionSignature("Len", {ValueType::kI8List}, ValueType::kU32),
                                                 CallBuiltinLenFunction));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(FunctionSignature("Len", {ValueType::kI16List}, ValueType::kU32),
                                                 CallBuiltinLenFunction));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(FunctionSignature("Len", {ValueType::kI32List}, ValueType::kU32),
                                                 CallBuiltinLenFunction));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(FunctionSignature("Len", {ValueType::kI64List}, ValueType::kU32),
                                                 CallBuiltinLenFunction));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(FunctionSignature("Len", {ValueType::kF32List}, ValueType::kU32),
                                                 CallBuiltinLenFunction));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(FunctionSignature("Len", {ValueType::kF64List}, ValueType::kU32),
                                                 CallBuiltinLenFunction));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(FunctionSignature("Len", {ValueType::kStringList}, ValueType::kU32),
                                                 CallBuiltinLenFunction));
  return Status::OK();
}

Status InitSortFunc(FunctionRegistry *reg) {
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("SortAsc", {ValueType::kU8List}, ValueType::kU8List),
                                            reinterpret_cast<void *>(SortAsc<U8ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("SortAsc", {ValueType::kU16List}, ValueType::kU16List),
                                            reinterpret_cast<void *>(SortAsc<U16ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("SortAsc", {ValueType::kU32List}, ValueType::kU32List),
                                            reinterpret_cast<void *>(SortAsc<U32ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("SortAsc", {ValueType::kU64List}, ValueType::kU64List),
                                            reinterpret_cast<void *>(SortAsc<U64ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("SortAsc", {ValueType::kI8List}, ValueType::kI8List),
                                            reinterpret_cast<void *>(SortAsc<I8ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("SortAsc", {ValueType::kI16List}, ValueType::kI16List),
                                            reinterpret_cast<void *>(SortAsc<I16ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("SortAsc", {ValueType::kI32List}, ValueType::kI32List),
                                            reinterpret_cast<void *>(SortAsc<I32ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("SortAsc", {ValueType::kI64List}, ValueType::kI64List),
                                            reinterpret_cast<void *>(SortAsc<I64ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("SortAsc", {ValueType::kF32List}, ValueType::kF32List),
                                            reinterpret_cast<void *>(SortAsc<F32ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("SortAsc", {ValueType::kF64List}, ValueType::kF64List),
                                            reinterpret_cast<void *>(SortAsc<F64ListStruct>)));

  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("SortDesc", {ValueType::kU8List}, ValueType::kU8List),
                                            reinterpret_cast<void *>(SortDesc<U8ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("SortDesc", {ValueType::kU16List}, ValueType::kU16List),
                                            reinterpret_cast<void *>(SortDesc<U16ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("SortDesc", {ValueType::kU32List}, ValueType::kU32List),
                                            reinterpret_cast<void *>(SortDesc<U32ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("SortDesc", {ValueType::kU64List}, ValueType::kU64List),
                                            reinterpret_cast<void *>(SortDesc<U64ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("SortDesc", {ValueType::kI8List}, ValueType::kI8List),
                                            reinterpret_cast<void *>(SortDesc<I8ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("SortDesc", {ValueType::kI16List}, ValueType::kI16List),
                                            reinterpret_cast<void *>(SortDesc<I16ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("SortDesc", {ValueType::kI32List}, ValueType::kI32List),
                                            reinterpret_cast<void *>(SortDesc<I32ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("SortDesc", {ValueType::kI64List}, ValueType::kI64List),
                                            reinterpret_cast<void *>(SortDesc<I64ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("SortDesc", {ValueType::kF32List}, ValueType::kF32List),
                                            reinterpret_cast<void *>(SortDesc<F32ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("SortDesc", {ValueType::kF64List}, ValueType::kF64List),
                                            reinterpret_cast<void *>(SortDesc<F64ListStruct>)));
  return Status::OK();
}

Status InitTruncateFunc(FunctionRegistry *reg) {
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("Truncate", {ValueType::kU8List, ValueType::kU32}, ValueType::kU8List),
      CallBuiltinTruncateFunction));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("Truncate", {ValueType::kU16List, ValueType::kU32}, ValueType::kU16List),
      CallBuiltinTruncateFunction));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("Truncate", {ValueType::kU32List, ValueType::kU32}, ValueType::kU32List),
      CallBuiltinTruncateFunction));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("Truncate", {ValueType::kU64List, ValueType::kU32}, ValueType::kU64List),
      CallBuiltinTruncateFunction));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("Truncate", {ValueType::kI8List, ValueType::kU32}, ValueType::kI8List),
      CallBuiltinTruncateFunction));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("Truncate", {ValueType::kI16List, ValueType::kU32}, ValueType::kI16List),
      CallBuiltinTruncateFunction));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("Truncate", {ValueType::kI32List, ValueType::kU32}, ValueType::kI32List),
      CallBuiltinTruncateFunction));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("Truncate", {ValueType::kI64List, ValueType::kU32}, ValueType::kI64List),
      CallBuiltinTruncateFunction));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("Truncate", {ValueType::kF32List, ValueType::kU32}, ValueType::kF32List),
      CallBuiltinTruncateFunction));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("Truncate", {ValueType::kF64List, ValueType::kU32}, ValueType::kF64List),
      CallBuiltinTruncateFunction));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("Truncate", {ValueType::kStringList, ValueType::kU32}, ValueType::kStringList),
      CallBuiltinTruncateFunction));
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
  JF_RETURN_NOT_OK(InitHashFunc(reg));
  JF_RETURN_NOT_OK(InitListCastFunc(reg));
  JF_RETURN_NOT_OK(InitUniqueFunc(reg));
  JF_RETURN_NOT_OK(InitCrossJoinFunc(reg));
  JF_RETURN_NOT_OK(InitZipConcatFunc(reg));
  return Status::OK();
}

}  // namespace jitfusion
