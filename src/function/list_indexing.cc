/*
 * @Author: victorika
 * @Date: 2026-05-06 11:15:00
 * @Last Modified by: victorika
 * @Last Modified time: 2026-12-15 12:41:57
 */
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <limits>
#include <string_view>
#include <type_traits>
#include <unordered_map>

#include "codegen/codegen.h"
#include "exec_engine.h"
#include "function_init.h"
#include "function_registry.h"
#include "llvm/IR/DerivedTypes.h"
#include "numeric_key.h"
#include "status.h"
#include "type.h"

namespace jitfusion {

namespace {

constexpr uint64_t kLookupMiss = std::numeric_limits<uint64_t>::max();

template <typename KList>
using IntLookupTable =
    std::unordered_map<typename KList::CElementType, uint64_t, NumericKeyHash<typename KList::CElementType>,
                       NumericKeyEqual<typename KList::CElementType>>;
using StringLookupTable = std::unordered_map<std::string_view, uint64_t>;

template <typename KList>
void *BuildLookupTableInt(KList b, void *exec_context) {
  auto *exec_ctx = reinterpret_cast<ExecContext *>(exec_context);
  IntLookupTable<KList> seed;
  seed.reserve(static_cast<size_t>(b.len));
  for (uint64_t j = 0; j < b.len; ++j) {
    seed.try_emplace(b.data[j], j);
  }
  return exec_ctx->arena.Create<IntLookupTable<KList>>(std::move(seed));
}

void *BuildLookupTableString(StringListStruct b, void *exec_context) {
  auto *exec_ctx = reinterpret_cast<ExecContext *>(exec_context);
  StringLookupTable seed;
  seed.reserve(static_cast<size_t>(b.len));
  for (uint64_t j = 0; j < b.len; ++j) {
    std::string_view sv(b.data[j].data, b.data[j].len);
    seed.try_emplace(sv, j);
  }
  return exec_ctx->arena.Create<StringLookupTable>(std::move(seed));
}

template <typename KList>
U64ListStruct LookupTableInt(KList a, void *table_ptr, void *exec_context) {
  auto *exec_ctx = reinterpret_cast<ExecContext *>(exec_context);
  if (table_ptr == nullptr) {
    return {nullptr, 0};
  }
  const auto *table = reinterpret_cast<const IntLookupTable<KList> *>(table_ptr);

  U64ListStruct result;
  result.len = a.len;
  result.data = reinterpret_cast<uint64_t *>(exec_ctx->arena.Allocate(sizeof(uint64_t) * a.len));
  for (uint64_t i = 0; i < a.len; ++i) {
    auto it = table->find(a.data[i]);
    result.data[i] = (it == table->end()) ? kLookupMiss : it->second;
  }
  return result;
}

U64ListStruct LookupTableString(StringListStruct a, void *table_ptr, void *exec_context) {
  auto *exec_ctx = reinterpret_cast<ExecContext *>(exec_context);
  if (table_ptr == nullptr) {
    return {nullptr, 0};
  }
  const auto *table = reinterpret_cast<const StringLookupTable *>(table_ptr);

  U64ListStruct result;
  result.len = a.len;
  result.data = reinterpret_cast<uint64_t *>(exec_ctx->arena.Allocate(sizeof(uint64_t) * a.len));
  for (uint64_t i = 0; i < a.len; ++i) {
    std::string_view sv(a.data[i].data, a.data[i].len);
    auto it = table->find(sv);
    result.data[i] = (it == table->end()) ? kLookupMiss : it->second;
  }
  return result;
}

// Protected symbols used only by ListLookupIndex lowering and JIT linking.
constexpr const char *kBuildIntName = "__BuildLookupTableInt";
constexpr const char *kBuildStringName = "__BuildLookupTableString";
constexpr const char *kLookupIntName = "__LookupTableInt";
constexpr const char *kLookupStringName = "__LookupTableString";

bool IsStringListType(ValueType v) { return v == ValueType::kStringList; }

// Emit the full C signatures directly: ordinary function lookup rejects
// these internal entries. Read-only attributes allow LLVM to share table
// builds across ListLookupIndex calls with the same `b` and execution context.
llvm::Value *CodegenListLookupIndex(const FunctionSignature &sign, const std::vector<llvm::Type *> &arg_types,
                                    const std::vector<llvm::Value *> &args, IRCodeGenContext &ctx) {
  // sign.GetParamTypes() = {KList, KList}; args[0]=a, args[1]=b.
  const auto &param_types = sign.GetParamTypes();
  const ValueType list_vt = param_types[0];
  const bool is_string = IsStringListType(list_vt);
  const char *build_name = is_string ? kBuildStringName : kBuildIntName;
  const char *lookup_name = is_string ? kLookupStringName : kLookupIntName;

  FunctionSignature build_sign(build_name, {list_vt, ValueType::kPtr}, ValueType::kPtr);
  FunctionSignature lookup_sign(lookup_name, {list_vt, ValueType::kPtr, ValueType::kPtr}, ValueType::kU64List);
  auto *exec_ctx = ctx.entry_function->getArg(1);
  llvm::Type *result_type = nullptr;
  if (!CodeGen::ValueTypeToLLVMType(ctx, sign.GetRetType(), &result_type).ok()) {
    return nullptr;
  }
  auto *build_type = llvm::FunctionType::get(exec_ctx->getType(), {arg_types[1], exec_ctx->getType()}, false);
  auto build_callee = ctx.module.getOrInsertFunction(build_sign.ToString(), build_type);
  auto *table = ctx.builder.CreateCall(build_callee, {args[1], exec_ctx}, "lookup_table");
  auto *lookup_type =
      llvm::FunctionType::get(result_type, {arg_types[0], table->getType(), exec_ctx->getType()}, false);
  auto lookup_callee = ctx.module.getOrInsertFunction(lookup_sign.ToString(), lookup_type);
  return ctx.builder.CreateCall(lookup_callee, {args[0], table, exec_ctx}, "lookup_result");
}

template <typename KList>
uint64_t Find(KList a, typename KList::CElementType value) {
  for (uint64_t i = 0; i < a.len; ++i) {
    if (a.data[i] == value) {
      return i;
    }
  }
  return kLookupMiss;
}

uint64_t FindString(StringListStruct a, StringStruct value) {
  std::string_view needle(value.data, value.len);
  for (uint64_t i = 0; i < a.len; ++i) {
    std::string_view sv(a.data[i].data, a.data[i].len);
    if (sv == needle) {
      return i;
    }
  }
  return kLookupMiss;
}

template <typename KList>
uint64_t FindSorted(KList a, typename KList::CElementType value) {
  if (a.len == 0) {
    return kLookupMiss;
  }
  const auto *begin = a.data;
  const auto *end = a.data + a.len;
  const auto *it = std::lower_bound(begin, end, value);
  if (it == end || *it != value) {
    return kLookupMiss;
  }
  return static_cast<uint64_t>(it - begin);
}

uint64_t FindSortedString(StringListStruct a, StringStruct value) {
  if (a.len == 0) {
    return kLookupMiss;
  }
  std::string_view needle(value.data, value.len);
  const auto *begin = a.data;
  const auto *end = a.data + a.len;
  const auto *it = std::lower_bound(begin, end, needle, [](const StringStruct &lhs, std::string_view rhs) {
    return std::string_view(lhs.data, lhs.len) < rhs;
  });
  if (it == end || std::string_view(it->data, it->len) != needle) {
    return kLookupMiss;
  }
  return static_cast<uint64_t>(it - begin);
}

template <typename KList>
U64ListStruct FindSortedBatch(KList a, KList values, void *exec_context) {
  if (values.len == 0) {
    return {nullptr, 0};
  }
  auto *exec_ctx = reinterpret_cast<ExecContext *>(exec_context);
  U64ListStruct result;
  result.len = values.len;
  result.data = reinterpret_cast<uint64_t *>(exec_ctx->arena.Allocate(sizeof(uint64_t) * values.len));
  for (uint64_t i = 0; i < values.len; ++i) {
    if constexpr (std::is_same_v<KList, StringListStruct>) {
      result.data[i] = FindSortedString(a, values.data[i]);
    } else {
      result.data[i] = FindSorted(a, values.data[i]);
    }
  }
  return result;
}

llvm::Value *CodegenFindMiss(const FunctionSignature & /*sign*/, const std::vector<llvm::Type *> & /*arg_types*/,
                             const std::vector<llvm::Value *> & /*args*/, IRCodeGenContext &ctx) {
  return ctx.builder.getInt64(kLookupMiss);
}

U64ListStruct ListCompactPositions(U64ListStruct raw, void *exec_context) {
  auto *exec_ctx = reinterpret_cast<ExecContext *>(exec_context);
  uint64_t hits = 0;
  for (uint64_t i = 0; i < raw.len; ++i) {
    hits += (raw.data[i] != kLookupMiss) ? 1U : 0U;
  }

  U64ListStruct result;
  result.len = hits;
  result.data = reinterpret_cast<uint64_t *>(exec_ctx->arena.Allocate(sizeof(uint64_t) * hits));

  uint64_t out = 0;
  for (uint64_t i = 0; i < raw.len; ++i) {
    if (raw.data[i] != kLookupMiss) {
      result.data[out++] = i;
    }
  }
  return result;
}

U64ListStruct ListCompactIndex(U64ListStruct raw, void *exec_context) {
  auto *exec_ctx = reinterpret_cast<ExecContext *>(exec_context);

  uint64_t hits = 0;
  for (uint64_t i = 0; i < raw.len; ++i) {
    hits += (raw.data[i] != kLookupMiss) ? 1U : 0U;
  }

  U64ListStruct result;
  result.len = hits;
  result.data = reinterpret_cast<uint64_t *>(exec_ctx->arena.Allocate(sizeof(uint64_t) * hits));

  uint64_t out = 0;
  for (uint64_t i = 0; i < raw.len; ++i) {
    if (raw.data[i] != kLookupMiss) {
      result.data[out++] = raw.data[i];
    }
  }
  return result;
}

template <typename VList>
VList ListGather(VList values, U64ListStruct idx, typename VList::CElementType default_value, void *exec_context) {
  using V = typename VList::CElementType;
  auto *exec_ctx = reinterpret_cast<ExecContext *>(exec_context);
  VList result;
  result.len = idx.len;
  result.data = reinterpret_cast<V *>(exec_ctx->arena.Allocate(sizeof(V) * idx.len));

  for (uint64_t k = 0; k < idx.len; ++k) {
    uint64_t j = idx.data[k];
    result.data[k] = (j < values.len) ? values.data[j] : default_value;
  }
  return result;
}

constexpr uint32_t kBucketizeLinearThreshold = 16;

template <typename ListType>
U64ListStruct Bucketize(ListType values, ListType boundaries, void *exec_context) {
  using Element = typename ListType::CElementType;
  auto *exec_ctx = reinterpret_cast<ExecContext *>(exec_context);
  U64ListStruct result;
  result.len = values.len;
  result.data = reinterpret_cast<uint64_t *>(exec_ctx->arena.Allocate(sizeof(uint64_t) * values.len));

  const auto *bbegin = boundaries.data;
  const uint64_t bn = boundaries.len;

  const auto assign_buckets = [&](auto less) {
    if (bn <= kBucketizeLinearThreshold) {
      for (uint64_t i = 0; i < values.len; ++i) {
        const auto v = values.data[i];
        uint64_t bucket = 0;
        while (bucket < bn && !less(v, bbegin[bucket])) {
          ++bucket;
        }
        result.data[i] = bucket;
      }
    } else {
      const auto *bend = bbegin + bn;
      for (uint64_t i = 0; i < values.len; ++i) {
        const auto *it = std::upper_bound(bbegin, bend, values.data[i], less);
        result.data[i] = static_cast<uint64_t>(it - bbegin);
      }
    }
  };
  if constexpr (std::is_floating_point_v<Element>) {
    // With SortAsc ordering, a NaN boundary can only appear in the tail.
    if (bn != 0 && std::isnan(bbegin[bn - 1])) {
      assign_buckets([](Element value, Element boundary) {
        return value < boundary || (std::isnan(boundary) && !std::isnan(value));
      });
      return result;
    }
  }
  // A NaN query compares false against every numeric boundary, yielding bn.
  assign_buckets(std::less<>{});
  return result;
}

Status InitListLookupIndexFunc(FunctionRegistry *reg) {
  JF_RETURN_NOT_OK(reg->RegisterInternalReadOnlyCFunc(
      FunctionSignature(kBuildIntName, {ValueType::kU8List, ValueType::kPtr}, ValueType::kPtr),
      reinterpret_cast<void *>(BuildLookupTableInt<U8ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterInternalReadOnlyCFunc(
      FunctionSignature(kLookupIntName, {ValueType::kU8List, ValueType::kPtr, ValueType::kPtr}, ValueType::kU64List),
      reinterpret_cast<void *>(LookupTableInt<U8ListStruct>)));

  JF_RETURN_NOT_OK(reg->RegisterInternalReadOnlyCFunc(
      FunctionSignature(kBuildIntName, {ValueType::kI8List, ValueType::kPtr}, ValueType::kPtr),
      reinterpret_cast<void *>(BuildLookupTableInt<I8ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterInternalReadOnlyCFunc(
      FunctionSignature(kLookupIntName, {ValueType::kI8List, ValueType::kPtr, ValueType::kPtr}, ValueType::kU64List),
      reinterpret_cast<void *>(LookupTableInt<I8ListStruct>)));

  JF_RETURN_NOT_OK(reg->RegisterInternalReadOnlyCFunc(
      FunctionSignature(kBuildIntName, {ValueType::kU16List, ValueType::kPtr}, ValueType::kPtr),
      reinterpret_cast<void *>(BuildLookupTableInt<U16ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterInternalReadOnlyCFunc(
      FunctionSignature(kLookupIntName, {ValueType::kU16List, ValueType::kPtr, ValueType::kPtr}, ValueType::kU64List),
      reinterpret_cast<void *>(LookupTableInt<U16ListStruct>)));

  JF_RETURN_NOT_OK(reg->RegisterInternalReadOnlyCFunc(
      FunctionSignature(kBuildIntName, {ValueType::kI16List, ValueType::kPtr}, ValueType::kPtr),
      reinterpret_cast<void *>(BuildLookupTableInt<I16ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterInternalReadOnlyCFunc(
      FunctionSignature(kLookupIntName, {ValueType::kI16List, ValueType::kPtr, ValueType::kPtr}, ValueType::kU64List),
      reinterpret_cast<void *>(LookupTableInt<I16ListStruct>)));

  JF_RETURN_NOT_OK(reg->RegisterInternalReadOnlyCFunc(
      FunctionSignature(kBuildIntName, {ValueType::kU32List, ValueType::kPtr}, ValueType::kPtr),
      reinterpret_cast<void *>(BuildLookupTableInt<U32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterInternalReadOnlyCFunc(
      FunctionSignature(kLookupIntName, {ValueType::kU32List, ValueType::kPtr, ValueType::kPtr}, ValueType::kU64List),
      reinterpret_cast<void *>(LookupTableInt<U32ListStruct>)));

  JF_RETURN_NOT_OK(reg->RegisterInternalReadOnlyCFunc(
      FunctionSignature(kBuildIntName, {ValueType::kI32List, ValueType::kPtr}, ValueType::kPtr),
      reinterpret_cast<void *>(BuildLookupTableInt<I32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterInternalReadOnlyCFunc(
      FunctionSignature(kLookupIntName, {ValueType::kI32List, ValueType::kPtr, ValueType::kPtr}, ValueType::kU64List),
      reinterpret_cast<void *>(LookupTableInt<I32ListStruct>)));

  JF_RETURN_NOT_OK(reg->RegisterInternalReadOnlyCFunc(
      FunctionSignature(kBuildIntName, {ValueType::kU64List, ValueType::kPtr}, ValueType::kPtr),
      reinterpret_cast<void *>(BuildLookupTableInt<U64ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterInternalReadOnlyCFunc(
      FunctionSignature(kLookupIntName, {ValueType::kU64List, ValueType::kPtr, ValueType::kPtr}, ValueType::kU64List),
      reinterpret_cast<void *>(LookupTableInt<U64ListStruct>)));

  JF_RETURN_NOT_OK(reg->RegisterInternalReadOnlyCFunc(
      FunctionSignature(kBuildIntName, {ValueType::kI64List, ValueType::kPtr}, ValueType::kPtr),
      reinterpret_cast<void *>(BuildLookupTableInt<I64ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterInternalReadOnlyCFunc(
      FunctionSignature(kLookupIntName, {ValueType::kI64List, ValueType::kPtr, ValueType::kPtr}, ValueType::kU64List),
      reinterpret_cast<void *>(LookupTableInt<I64ListStruct>)));

  JF_RETURN_NOT_OK(reg->RegisterInternalReadOnlyCFunc(
      FunctionSignature(kBuildIntName, {ValueType::kF32List, ValueType::kPtr}, ValueType::kPtr),
      reinterpret_cast<void *>(BuildLookupTableInt<F32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterInternalReadOnlyCFunc(
      FunctionSignature(kLookupIntName, {ValueType::kF32List, ValueType::kPtr, ValueType::kPtr}, ValueType::kU64List),
      reinterpret_cast<void *>(LookupTableInt<F32ListStruct>)));

  JF_RETURN_NOT_OK(reg->RegisterInternalReadOnlyCFunc(
      FunctionSignature(kBuildIntName, {ValueType::kF64List, ValueType::kPtr}, ValueType::kPtr),
      reinterpret_cast<void *>(BuildLookupTableInt<F64ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterInternalReadOnlyCFunc(
      FunctionSignature(kLookupIntName, {ValueType::kF64List, ValueType::kPtr, ValueType::kPtr}, ValueType::kU64List),
      reinterpret_cast<void *>(LookupTableInt<F64ListStruct>)));

  JF_RETURN_NOT_OK(reg->RegisterInternalReadOnlyCFunc(
      FunctionSignature(kBuildStringName, {ValueType::kStringList, ValueType::kPtr}, ValueType::kPtr),
      reinterpret_cast<void *>(BuildLookupTableString)));
  JF_RETURN_NOT_OK(reg->RegisterInternalReadOnlyCFunc(
      FunctionSignature(kLookupStringName, {ValueType::kStringList, ValueType::kPtr, ValueType::kPtr},
                        ValueType::kU64List),
      reinterpret_cast<void *>(LookupTableString)));

  for (ValueType vt : {ValueType::kU8List, ValueType::kI8List, ValueType::kU16List, ValueType::kI16List,
                       ValueType::kU32List, ValueType::kI32List, ValueType::kU64List, ValueType::kI64List,
                       ValueType::kF32List, ValueType::kF64List, ValueType::kStringList}) {
    JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(FunctionSignature("ListLookupIndex", {vt, vt}, ValueType::kU64List),
                                                   CodegenListLookupIndex));
  }
  return Status::OK();
}

Status InitFindFunc(FunctionRegistry *reg) {
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFunc(FunctionSignature("Find", {ValueType::kU8List, ValueType::kU8}, ValueType::kU64),
                                 reinterpret_cast<void *>(Find<U8ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFunc(FunctionSignature("Find", {ValueType::kI8List, ValueType::kI8}, ValueType::kU64),
                                 reinterpret_cast<void *>(Find<I8ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFunc(FunctionSignature("Find", {ValueType::kU16List, ValueType::kU16}, ValueType::kU64),
                                 reinterpret_cast<void *>(Find<U16ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFunc(FunctionSignature("Find", {ValueType::kI16List, ValueType::kI16}, ValueType::kU64),
                                 reinterpret_cast<void *>(Find<I16ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFunc(FunctionSignature("Find", {ValueType::kU32List, ValueType::kU32}, ValueType::kU64),
                                 reinterpret_cast<void *>(Find<U32ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFunc(FunctionSignature("Find", {ValueType::kI32List, ValueType::kI32}, ValueType::kU64),
                                 reinterpret_cast<void *>(Find<I32ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFunc(FunctionSignature("Find", {ValueType::kU64List, ValueType::kU64}, ValueType::kU64),
                                 reinterpret_cast<void *>(Find<U64ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFunc(FunctionSignature("Find", {ValueType::kI64List, ValueType::kI64}, ValueType::kU64),
                                 reinterpret_cast<void *>(Find<I64ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFunc(FunctionSignature("Find", {ValueType::kF32List, ValueType::kF32}, ValueType::kU64),
                                 reinterpret_cast<void *>(Find<F32ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFunc(FunctionSignature("Find", {ValueType::kF64List, ValueType::kF64}, ValueType::kU64),
                                 reinterpret_cast<void *>(Find<F64ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFunc(
      FunctionSignature("Find", {ValueType::kStringList, ValueType::kString}, ValueType::kU64),
      reinterpret_cast<void *>(FindString)));
  return Status::OK();
}

Status InitFindSortedFunc(FunctionRegistry *reg) {
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFunc(FunctionSignature("FindSorted", {ValueType::kU8List, ValueType::kU8}, ValueType::kU64),
                                 reinterpret_cast<void *>(FindSorted<U8ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFunc(FunctionSignature("FindSorted", {ValueType::kI8List, ValueType::kI8}, ValueType::kU64),
                                 reinterpret_cast<void *>(FindSorted<I8ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFunc(
      FunctionSignature("FindSorted", {ValueType::kU16List, ValueType::kU16}, ValueType::kU64),
      reinterpret_cast<void *>(FindSorted<U16ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFunc(
      FunctionSignature("FindSorted", {ValueType::kI16List, ValueType::kI16}, ValueType::kU64),
      reinterpret_cast<void *>(FindSorted<I16ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFunc(
      FunctionSignature("FindSorted", {ValueType::kU32List, ValueType::kU32}, ValueType::kU64),
      reinterpret_cast<void *>(FindSorted<U32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFunc(
      FunctionSignature("FindSorted", {ValueType::kI32List, ValueType::kI32}, ValueType::kU64),
      reinterpret_cast<void *>(FindSorted<I32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFunc(
      FunctionSignature("FindSorted", {ValueType::kU64List, ValueType::kU64}, ValueType::kU64),
      reinterpret_cast<void *>(FindSorted<U64ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFunc(
      FunctionSignature("FindSorted", {ValueType::kI64List, ValueType::kI64}, ValueType::kU64),
      reinterpret_cast<void *>(FindSorted<I64ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFunc(
      FunctionSignature("FindSorted", {ValueType::kF32List, ValueType::kF32}, ValueType::kU64),
      reinterpret_cast<void *>(FindSorted<F32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFunc(
      FunctionSignature("FindSorted", {ValueType::kF64List, ValueType::kF64}, ValueType::kU64),
      reinterpret_cast<void *>(FindSorted<F64ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFunc(
      FunctionSignature("FindSorted", {ValueType::kStringList, ValueType::kString}, ValueType::kU64),
      reinterpret_cast<void *>(FindSortedString)));

  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("FindSorted", {ValueType::kU8List, ValueType::kU8List}, ValueType::kU64List),
      reinterpret_cast<void *>(FindSortedBatch<U8ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("FindSorted", {ValueType::kI8List, ValueType::kI8List}, ValueType::kU64List),
      reinterpret_cast<void *>(FindSortedBatch<I8ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("FindSorted", {ValueType::kU16List, ValueType::kU16List}, ValueType::kU64List),
      reinterpret_cast<void *>(FindSortedBatch<U16ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("FindSorted", {ValueType::kI16List, ValueType::kI16List}, ValueType::kU64List),
      reinterpret_cast<void *>(FindSortedBatch<I16ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("FindSorted", {ValueType::kU32List, ValueType::kU32List}, ValueType::kU64List),
      reinterpret_cast<void *>(FindSortedBatch<U32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("FindSorted", {ValueType::kI32List, ValueType::kI32List}, ValueType::kU64List),
      reinterpret_cast<void *>(FindSortedBatch<I32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("FindSorted", {ValueType::kU64List, ValueType::kU64List}, ValueType::kU64List),
      reinterpret_cast<void *>(FindSortedBatch<U64ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("FindSorted", {ValueType::kI64List, ValueType::kI64List}, ValueType::kU64List),
      reinterpret_cast<void *>(FindSortedBatch<I64ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("FindSorted", {ValueType::kF32List, ValueType::kF32List}, ValueType::kU64List),
      reinterpret_cast<void *>(FindSortedBatch<F32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("FindSorted", {ValueType::kF64List, ValueType::kF64List}, ValueType::kU64List),
      reinterpret_cast<void *>(FindSortedBatch<F64ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("FindSorted", {ValueType::kStringList, ValueType::kStringList}, ValueType::kU64List),
      reinterpret_cast<void *>(FindSortedBatch<StringListStruct>)));
  return Status::OK();
}

Status InitFindMissFunc(FunctionRegistry *reg) {
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(FunctionSignature("FindMiss", {}, ValueType::kU64), CodegenFindMiss));
  return Status::OK();
}

Status InitListCompactFuncs(FunctionRegistry *reg) {
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListCompactPositions", {ValueType::kU64List}, ValueType::kU64List),
      reinterpret_cast<void *>(ListCompactPositions)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListCompactIndex", {ValueType::kU64List}, ValueType::kU64List),
      reinterpret_cast<void *>(ListCompactIndex)));
  return Status::OK();
}

Status InitListGatherFunc(FunctionRegistry *reg) {
  // Signature: ListGather(values, idx, default, ctx)
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListGather", {ValueType::kU8List, ValueType::kU64List, ValueType::kU8}, ValueType::kU8List),
      reinterpret_cast<void *>(ListGather<U8ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListGather", {ValueType::kI8List, ValueType::kU64List, ValueType::kI8}, ValueType::kI8List),
      reinterpret_cast<void *>(ListGather<I8ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListGather", {ValueType::kU16List, ValueType::kU64List, ValueType::kU16}, ValueType::kU16List),
      reinterpret_cast<void *>(ListGather<U16ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListGather", {ValueType::kI16List, ValueType::kU64List, ValueType::kI16}, ValueType::kI16List),
      reinterpret_cast<void *>(ListGather<I16ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListGather", {ValueType::kU32List, ValueType::kU64List, ValueType::kU32}, ValueType::kU32List),
      reinterpret_cast<void *>(ListGather<U32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListGather", {ValueType::kI32List, ValueType::kU64List, ValueType::kI32}, ValueType::kI32List),
      reinterpret_cast<void *>(ListGather<I32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListGather", {ValueType::kU64List, ValueType::kU64List, ValueType::kU64}, ValueType::kU64List),
      reinterpret_cast<void *>(ListGather<U64ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListGather", {ValueType::kI64List, ValueType::kU64List, ValueType::kI64}, ValueType::kI64List),
      reinterpret_cast<void *>(ListGather<I64ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListGather", {ValueType::kF32List, ValueType::kU64List, ValueType::kF32}, ValueType::kF32List),
      reinterpret_cast<void *>(ListGather<F32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListGather", {ValueType::kF64List, ValueType::kU64List, ValueType::kF64}, ValueType::kF64List),
      reinterpret_cast<void *>(ListGather<F64ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("ListGather", {ValueType::kStringList, ValueType::kU64List, ValueType::kString},
                        ValueType::kStringList),
      reinterpret_cast<void *>(ListGather<StringListStruct>)));
  return Status::OK();
}

Status InitBucketizeFunc(FunctionRegistry *reg) {
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("Bucketize", {ValueType::kU8List, ValueType::kU8List}, ValueType::kU64List),
      reinterpret_cast<void *>(Bucketize<U8ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("Bucketize", {ValueType::kI8List, ValueType::kI8List}, ValueType::kU64List),
      reinterpret_cast<void *>(Bucketize<I8ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("Bucketize", {ValueType::kU16List, ValueType::kU16List}, ValueType::kU64List),
      reinterpret_cast<void *>(Bucketize<U16ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("Bucketize", {ValueType::kI16List, ValueType::kI16List}, ValueType::kU64List),
      reinterpret_cast<void *>(Bucketize<I16ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("Bucketize", {ValueType::kU32List, ValueType::kU32List}, ValueType::kU64List),
      reinterpret_cast<void *>(Bucketize<U32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("Bucketize", {ValueType::kI32List, ValueType::kI32List}, ValueType::kU64List),
      reinterpret_cast<void *>(Bucketize<I32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("Bucketize", {ValueType::kU64List, ValueType::kU64List}, ValueType::kU64List),
      reinterpret_cast<void *>(Bucketize<U64ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("Bucketize", {ValueType::kI64List, ValueType::kI64List}, ValueType::kU64List),
      reinterpret_cast<void *>(Bucketize<I64ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("Bucketize", {ValueType::kF32List, ValueType::kF32List}, ValueType::kU64List),
      reinterpret_cast<void *>(Bucketize<F32ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("Bucketize", {ValueType::kF64List, ValueType::kF64List}, ValueType::kU64List),
      reinterpret_cast<void *>(Bucketize<F64ListStruct>)));
  return Status::OK();
}

}  // namespace

Status InitListIndexingFunc(FunctionRegistry *reg) {
  JF_RETURN_NOT_OK(InitListLookupIndexFunc(reg));
  JF_RETURN_NOT_OK(InitFindFunc(reg));
  JF_RETURN_NOT_OK(InitFindSortedFunc(reg));
  JF_RETURN_NOT_OK(InitFindMissFunc(reg));
  JF_RETURN_NOT_OK(InitListCompactFuncs(reg));
  JF_RETURN_NOT_OK(InitListGatherFunc(reg));
  JF_RETURN_NOT_OK(InitBucketizeFunc(reg));
  return Status::OK();
}

}  // namespace jitfusion
