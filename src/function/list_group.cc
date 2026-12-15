/*
 * @Author: victorika
 * @Date: 2026-04-30 11:35:00
 * @Last Modified by: victorika
 * @Last Modified time: 2026-12-14 19:11:42
 */
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <string>
#include <string_view>
#include <type_traits>
#include <unordered_map>
#include <vector>

#include "codegen/codegen.h"
#include "exec_engine.h"
#include "function_init.h"
#include "function_registry.h"
#include "llvm/IR/Constants.h"
#include "llvm/IR/DerivedTypes.h"
#include "llvm/IR/Type.h"
#include "numeric_key.h"
#include "status.h"
#include "type.h"

namespace jitfusion {

namespace {

template <typename KList>
U64ListStruct GroupIndex(KList keys, void *exec_context) {
  auto *exec_ctx = reinterpret_cast<ExecContext *>(exec_context);
  U64ListStruct result;
  result.len = keys.len;
  result.data = reinterpret_cast<uint64_t *>(exec_ctx->arena.Allocate(sizeof(uint64_t) * keys.len));

  using Key = typename KList::CElementType;
  std::unordered_map<Key, uint64_t, NumericKeyHash<Key>, NumericKeyEqual<Key>> table;
  table.reserve(keys.len);
  uint64_t next_id = 0;
  for (uint64_t i = 0; i < keys.len; ++i) {
    auto [it, inserted] = table.try_emplace(keys.data[i], next_id);
    if (inserted) {
      ++next_id;
    }
    result.data[i] = it->second;
  }
  return result;
}

U64ListStruct GroupIndexString(StringListStruct keys, void *exec_context) {
  auto *exec_ctx = reinterpret_cast<ExecContext *>(exec_context);
  U64ListStruct result;
  result.len = keys.len;
  result.data = reinterpret_cast<uint64_t *>(exec_ctx->arena.Allocate(sizeof(uint64_t) * keys.len));

  std::unordered_map<std::string_view, uint64_t> table;
  table.reserve(static_cast<size_t>(keys.len));
  uint64_t next_id = 0;
  for (uint64_t i = 0; i < keys.len; ++i) {
    std::string_view sv(keys.data[i].data, keys.data[i].len);
    auto [it, inserted] = table.try_emplace(sv, next_id);
    if (inserted) {
      ++next_id;
    }
    result.data[i] = it->second;
  }
  return result;
}

uint64_t GroupCount(U64ListStruct group_index) {
  if (group_index.len == 0) {
    return 0;
  }
  uint64_t max_id = 0;
  for (uint64_t i = 0; i < group_index.len; ++i) {
    max_id = std::max(group_index.data[i], max_id);
  }
  return max_id + 1;
}

template <typename KList, typename Count = uint64_t>
KList GroupKeys(KList keys, U64ListStruct group_index, Count distinct, void *exec_context) {
  auto *exec_ctx = reinterpret_cast<ExecContext *>(exec_context);
  if (keys.len != group_index.len) {
    exec_ctx->AddError("GroupKeys: keys and group_index len mismatch, keys len: " + std::to_string(keys.len) +
                       ", group_index len: " + std::to_string(group_index.len));
    return {nullptr, 0};
  }
  KList result;
  result.data = reinterpret_cast<typename KList::CElementType *>(
      exec_ctx->arena.Allocate(sizeof(typename KList::CElementType) * distinct));
  uint64_t filled = 0;
  for (uint64_t i = 0; i < keys.len; ++i) {
    if (group_index.data[i] == filled) {
      result.data[filled++] = keys.data[i];
    }
  }
  result.len = filled;
  return result;
}

template <typename AccList, typename VList, typename Count = uint64_t>
AccList GroupSum(VList values, U64ListStruct group_index, Count distinct, void *exec_context) {
  using Acc = typename AccList::CElementType;
  auto *exec_ctx = reinterpret_cast<ExecContext *>(exec_context);
  if (values.len != group_index.len) {
    exec_ctx->AddError("GroupSum: values and group_index len mismatch, values len: " + std::to_string(values.len) +
                       ", group_index len: " + std::to_string(group_index.len));
    return {nullptr, 0};
  }
  AccList result;
  result.len = distinct;
  result.data = reinterpret_cast<Acc *>(exec_ctx->arena.Allocate(sizeof(Acc) * distinct));
  if (distinct != 0) {
    std::memset(result.data, 0, sizeof(Acc) * distinct);
  }
  for (uint64_t i = 0; i < values.len; ++i) {
    result.data[group_index.data[i]] += values.data[i];
  }
  return result;
}

template <typename VList, typename Count = uint64_t>
VList GroupMax(VList values, U64ListStruct group_index, Count distinct, void *exec_context) {
  using V = typename VList::CElementType;
  auto *exec_ctx = reinterpret_cast<ExecContext *>(exec_context);
  if (values.len != group_index.len) {
    exec_ctx->AddError("GroupMax: values and group_index len mismatch, values len: " + std::to_string(values.len) +
                       ", group_index len: " + std::to_string(group_index.len));
    return {nullptr, 0};
  }
  VList result;
  result.len = distinct;
  result.data = reinterpret_cast<V *>(exec_ctx->arena.Allocate(sizeof(V) * distinct));
  constexpr V kSeed =
      std::is_floating_point_v<V> ? -std::numeric_limits<V>::infinity() : std::numeric_limits<V>::lowest();
  std::fill_n(result.data, distinct, kSeed);
  for (uint64_t i = 0; i < values.len; ++i) {
    auto &current = result.data[group_index.data[i]];
    const V value = values.data[i];
    if constexpr (std::is_floating_point_v<V>) {
      if (std::isnan(value)) {
        current = value;
        continue;
      }
    }
    // Keeping current first preserves a NaN from an earlier element.
    current = std::max(current, value);
  }
  return result;
}

template <typename VList, typename Count = uint64_t>
VList GroupMin(VList values, U64ListStruct group_index, Count distinct, void *exec_context) {
  using V = typename VList::CElementType;
  auto *exec_ctx = reinterpret_cast<ExecContext *>(exec_context);
  if (values.len != group_index.len) {
    exec_ctx->AddError("GroupMin: values and group_index len mismatch, values len: " + std::to_string(values.len) +
                       ", group_index len: " + std::to_string(group_index.len));
    return {nullptr, 0};
  }
  VList result;
  result.len = distinct;
  result.data = reinterpret_cast<V *>(exec_ctx->arena.Allocate(sizeof(V) * distinct));
  constexpr V kSeed = std::is_floating_point_v<V> ? std::numeric_limits<V>::infinity() : std::numeric_limits<V>::max();
  std::fill_n(result.data, distinct, kSeed);
  for (uint64_t i = 0; i < values.len; ++i) {
    auto &current = result.data[group_index.data[i]];
    const V value = values.data[i];
    if constexpr (std::is_floating_point_v<V>) {
      if (std::isnan(value)) {
        current = value;
        continue;
      }
    }
    // Keeping current first preserves a NaN from an earlier element.
    current = std::min(current, value);
  }
  return result;
}

template <typename VList, typename Count = uint64_t>
F64ListStruct GroupAvg(VList values, U64ListStruct group_index, Count distinct, void *exec_context) {
  auto *exec_ctx = reinterpret_cast<ExecContext *>(exec_context);
  if (values.len != group_index.len) {
    exec_ctx->AddError("GroupAvg: values and group_index len mismatch, values len: " + std::to_string(values.len) +
                       ", group_index len: " + std::to_string(group_index.len));
    return {nullptr, 0};
  }
  F64ListStruct result;
  result.len = distinct;
  result.data = reinterpret_cast<double *>(exec_ctx->arena.Allocate(sizeof(double) * distinct));
  if (distinct != 0) {
    std::memset(result.data, 0, sizeof(double) * distinct);
  }
  std::vector<uint64_t> local_counts(distinct, 0);
  for (uint64_t i = 0; i < values.len; ++i) {
    auto gid = group_index.data[i];
    result.data[gid] += values.data[i];
    local_counts[gid] += 1;
  }
  for (uint64_t g = 0; g < distinct; ++g) {
    result.data[g] /= local_counts[g];
  }
  return result;
}

Status InitGroupIndexFunc(FunctionRegistry *reg) {
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("GroupIndex", {ValueType::kU8List}, ValueType::kU64List),
                                            reinterpret_cast<void *>(GroupIndex<U8ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("GroupIndex", {ValueType::kI8List}, ValueType::kU64List),
                                            reinterpret_cast<void *>(GroupIndex<I8ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("GroupIndex", {ValueType::kU16List}, ValueType::kU64List),
                                            reinterpret_cast<void *>(GroupIndex<U16ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("GroupIndex", {ValueType::kI16List}, ValueType::kU64List),
                                            reinterpret_cast<void *>(GroupIndex<I16ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("GroupIndex", {ValueType::kU32List}, ValueType::kU64List),
                                            reinterpret_cast<void *>(GroupIndex<U32ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("GroupIndex", {ValueType::kI32List}, ValueType::kU64List),
                                            reinterpret_cast<void *>(GroupIndex<I32ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("GroupIndex", {ValueType::kU64List}, ValueType::kU64List),
                                            reinterpret_cast<void *>(GroupIndex<U64ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("GroupIndex", {ValueType::kI64List}, ValueType::kU64List),
                                            reinterpret_cast<void *>(GroupIndex<I64ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("GroupIndex", {ValueType::kF32List}, ValueType::kU64List),
                                            reinterpret_cast<void *>(GroupIndex<F32ListStruct>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("GroupIndex", {ValueType::kF64List}, ValueType::kU64List),
                                            reinterpret_cast<void *>(GroupIndex<F64ListStruct>)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("GroupIndex", {ValueType::kStringList}, ValueType::kU64List),
      reinterpret_cast<void *>(GroupIndexString)));
  return Status::OK();
}

llvm::Value *EmitGroupCount(llvm::Value *ids, IRCodeGenContext &ctx) {
  FunctionSignature signature("__GroupCount", {ValueType::kU64List}, ValueType::kU64);
  auto *type = llvm::FunctionType::get(ctx.builder.getInt64Ty(), {ids->getType()}, false);
  auto callee = ctx.module.getOrInsertFunction(signature.ToString(), type);
  return ctx.builder.CreateCall(callee, {ids}, "group_count");
}

llvm::Value *EmitCheckedGroup(const FunctionSignature &sign, const std::vector<llvm::Type *> &types,
                              const std::vector<llvm::Value *> &args, IRCodeGenContext &ctx) {
  auto &builder = ctx.builder;
  auto *required = EmitGroupCount(args[1], ctx);
  auto *distinct = args.size() == 2 ? required : args[2];
  auto *values_len = builder.CreateExtractValue(args[0], 1);
  auto *ids_len = builder.CreateExtractValue(args[1], 1);
  auto *overflow = builder.CreateAnd(builder.CreateICmpNE(ids_len, builder.getInt64(0)),
                                     builder.CreateICmpEQ(required, builder.getInt64(0)));
  auto *invalid = builder.CreateOr(overflow, builder.CreateICmpUGT(required, values_len));
  if (args.size() != 2) {
    auto *wide_distinct = builder.CreateZExtOrBitCast(distinct, builder.getInt64Ty());
    invalid = builder.CreateOr(invalid, builder.CreateICmpNE(required, wide_distinct));
  }
  llvm::Type *result_type = nullptr;
  (void)CodeGen::ValueTypeToLLVMType(ctx, sign.GetRetType(), &result_type);

  auto *check_block = builder.GetInsertBlock();
  auto *valid_block = llvm::BasicBlock::Create(ctx.context, "group.valid", ctx.entry_function);
  auto *merge_block = llvm::BasicBlock::Create(ctx.context, "group.end", ctx.entry_function);
  builder.CreateCondBr(invalid, merge_block, valid_block);
  auto *context = args.size() == 4 ? args[3] : ctx.entry_function->getArg(1);

  builder.SetInsertPoint(valid_block);
  auto count_type = distinct->getType()->isIntegerTy(32) ? ValueType::kU32 : ValueType::kU64;
  FunctionSignature kernel("__" + sign.GetName(),
                           {sign.GetParamTypes()[0], ValueType::kU64List, count_type, ValueType::kPtr},
                           sign.GetRetType());
  auto *kernel_type =
      llvm::FunctionType::get(result_type, {types[0], types[1], distinct->getType(), context->getType()}, false);
  auto callee = ctx.module.getOrInsertFunction(kernel.ToString(), kernel_type);
  auto *result = builder.CreateCall(callee, {args[0], args[1], distinct, context}, "group_result");
  builder.CreateBr(merge_block);

  builder.SetInsertPoint(merge_block);
  auto *value = builder.CreatePHI(result_type, 2, "checked_group_result");
  value->addIncoming(result, valid_block);
  value->addIncoming(llvm::Constant::getNullValue(result_type), check_block);
  return value;
}

Status RegisterCheckedGroup(FunctionRegistry *reg, const FunctionSignature &sign, void *function) {
  auto params = sign.GetParamTypes();
  params.emplace_back(ValueType::kPtr);
  FunctionSignature internal("__" + sign.GetName(), params, sign.GetRetType());
  JF_RETURN_NOT_OK(reg->RegisterInternalReadOnlyCFunc(internal, function));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(sign, EmitCheckedGroup));
  return reg->RegisterLLVMIntrinicFunc({sign.GetName(), std::move(params), sign.GetRetType()}, EmitCheckedGroup);
}

Status InitGroupCountFunc(FunctionRegistry *reg) {
  JF_RETURN_NOT_OK(reg->RegisterInternalReadOnlyCFunc({"__GroupCount", {ValueType::kU64List}, ValueType::kU64},
                                                      reinterpret_cast<void *>(GroupCount)));
  return reg->RegisterLLVMIntrinicFunc(
      {"GroupCount", {ValueType::kU64List}, ValueType::kU64},
      [](const auto &, const auto &, const auto &args, IRCodeGenContext &ctx) { return EmitGroupCount(args[0], ctx); });
}

template <typename Count>
Status InitGroupKeysFunc(FunctionRegistry *reg, ValueType count_type) {
  JF_RETURN_NOT_OK(RegisterCheckedGroup(
      reg, FunctionSignature("GroupKeys", {ValueType::kU8List, ValueType::kU64List, count_type}, ValueType::kU8List),
      reinterpret_cast<void *>(GroupKeys<U8ListStruct, Count>)));
  JF_RETURN_NOT_OK(RegisterCheckedGroup(
      reg, FunctionSignature("GroupKeys", {ValueType::kI8List, ValueType::kU64List, count_type}, ValueType::kI8List),
      reinterpret_cast<void *>(GroupKeys<I8ListStruct, Count>)));
  JF_RETURN_NOT_OK(RegisterCheckedGroup(
      reg, FunctionSignature("GroupKeys", {ValueType::kU16List, ValueType::kU64List, count_type}, ValueType::kU16List),
      reinterpret_cast<void *>(GroupKeys<U16ListStruct, Count>)));
  JF_RETURN_NOT_OK(RegisterCheckedGroup(
      reg, FunctionSignature("GroupKeys", {ValueType::kI16List, ValueType::kU64List, count_type}, ValueType::kI16List),
      reinterpret_cast<void *>(GroupKeys<I16ListStruct, Count>)));
  JF_RETURN_NOT_OK(RegisterCheckedGroup(
      reg, FunctionSignature("GroupKeys", {ValueType::kU32List, ValueType::kU64List, count_type}, ValueType::kU32List),
      reinterpret_cast<void *>(GroupKeys<U32ListStruct, Count>)));
  JF_RETURN_NOT_OK(RegisterCheckedGroup(
      reg, FunctionSignature("GroupKeys", {ValueType::kI32List, ValueType::kU64List, count_type}, ValueType::kI32List),
      reinterpret_cast<void *>(GroupKeys<I32ListStruct, Count>)));
  JF_RETURN_NOT_OK(RegisterCheckedGroup(
      reg, FunctionSignature("GroupKeys", {ValueType::kU64List, ValueType::kU64List, count_type}, ValueType::kU64List),
      reinterpret_cast<void *>(GroupKeys<U64ListStruct, Count>)));
  JF_RETURN_NOT_OK(RegisterCheckedGroup(
      reg, FunctionSignature("GroupKeys", {ValueType::kI64List, ValueType::kU64List, count_type}, ValueType::kI64List),
      reinterpret_cast<void *>(GroupKeys<I64ListStruct, Count>)));
  JF_RETURN_NOT_OK(RegisterCheckedGroup(
      reg, FunctionSignature("GroupKeys", {ValueType::kF32List, ValueType::kU64List, count_type}, ValueType::kF32List),
      reinterpret_cast<void *>(GroupKeys<F32ListStruct, Count>)));
  JF_RETURN_NOT_OK(RegisterCheckedGroup(
      reg, FunctionSignature("GroupKeys", {ValueType::kF64List, ValueType::kU64List, count_type}, ValueType::kF64List),
      reinterpret_cast<void *>(GroupKeys<F64ListStruct, Count>)));
  JF_RETURN_NOT_OK(RegisterCheckedGroup(
      reg,
      FunctionSignature("GroupKeys", {ValueType::kStringList, ValueType::kU64List, count_type}, ValueType::kStringList),
      reinterpret_cast<void *>(GroupKeys<StringListStruct, Count>)));
  return Status::OK();
}

Status InitGroupKeysSugarFunc(FunctionRegistry *reg) {
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("GroupKeys", {ValueType::kU8List, ValueType::kU64List}, ValueType::kU8List), EmitCheckedGroup));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("GroupKeys", {ValueType::kI8List, ValueType::kU64List}, ValueType::kI8List), EmitCheckedGroup));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("GroupKeys", {ValueType::kU16List, ValueType::kU64List}, ValueType::kU16List),
      EmitCheckedGroup));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("GroupKeys", {ValueType::kI16List, ValueType::kU64List}, ValueType::kI16List),
      EmitCheckedGroup));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("GroupKeys", {ValueType::kU32List, ValueType::kU64List}, ValueType::kU32List),
      EmitCheckedGroup));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("GroupKeys", {ValueType::kI32List, ValueType::kU64List}, ValueType::kI32List),
      EmitCheckedGroup));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("GroupKeys", {ValueType::kU64List, ValueType::kU64List}, ValueType::kU64List),
      EmitCheckedGroup));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("GroupKeys", {ValueType::kI64List, ValueType::kU64List}, ValueType::kI64List),
      EmitCheckedGroup));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("GroupKeys", {ValueType::kF32List, ValueType::kU64List}, ValueType::kF32List),
      EmitCheckedGroup));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("GroupKeys", {ValueType::kF64List, ValueType::kU64List}, ValueType::kF64List),
      EmitCheckedGroup));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("GroupKeys", {ValueType::kStringList, ValueType::kU64List}, ValueType::kStringList),
      EmitCheckedGroup));
  return Status::OK();
}

template <typename Count>
Status InitGroupSumFunc(FunctionRegistry *reg, ValueType count_type) {
  JF_RETURN_NOT_OK(RegisterCheckedGroup(
      reg, FunctionSignature("GroupSum", {ValueType::kI8List, ValueType::kU64List, count_type}, ValueType::kI64List),
      reinterpret_cast<void *>(GroupSum<I64ListStruct, I8ListStruct, Count>)));
  JF_RETURN_NOT_OK(RegisterCheckedGroup(
      reg, FunctionSignature("GroupSum", {ValueType::kI16List, ValueType::kU64List, count_type}, ValueType::kI64List),
      reinterpret_cast<void *>(GroupSum<I64ListStruct, I16ListStruct, Count>)));
  JF_RETURN_NOT_OK(RegisterCheckedGroup(
      reg, FunctionSignature("GroupSum", {ValueType::kI32List, ValueType::kU64List, count_type}, ValueType::kI64List),
      reinterpret_cast<void *>(GroupSum<I64ListStruct, I32ListStruct, Count>)));
  JF_RETURN_NOT_OK(RegisterCheckedGroup(
      reg, FunctionSignature("GroupSum", {ValueType::kI64List, ValueType::kU64List, count_type}, ValueType::kI64List),
      reinterpret_cast<void *>(GroupSum<I64ListStruct, I64ListStruct, Count>)));
  // Unsigned integers promote to u64.
  JF_RETURN_NOT_OK(RegisterCheckedGroup(
      reg, FunctionSignature("GroupSum", {ValueType::kU8List, ValueType::kU64List, count_type}, ValueType::kU64List),
      reinterpret_cast<void *>(GroupSum<U64ListStruct, U8ListStruct, Count>)));
  JF_RETURN_NOT_OK(RegisterCheckedGroup(
      reg, FunctionSignature("GroupSum", {ValueType::kU16List, ValueType::kU64List, count_type}, ValueType::kU64List),
      reinterpret_cast<void *>(GroupSum<U64ListStruct, U16ListStruct, Count>)));
  JF_RETURN_NOT_OK(RegisterCheckedGroup(
      reg, FunctionSignature("GroupSum", {ValueType::kU32List, ValueType::kU64List, count_type}, ValueType::kU64List),
      reinterpret_cast<void *>(GroupSum<U64ListStruct, U32ListStruct, Count>)));
  JF_RETURN_NOT_OK(RegisterCheckedGroup(
      reg, FunctionSignature("GroupSum", {ValueType::kU64List, ValueType::kU64List, count_type}, ValueType::kU64List),
      reinterpret_cast<void *>(GroupSum<U64ListStruct, U64ListStruct, Count>)));
  // Floating-point promotes to f64.
  JF_RETURN_NOT_OK(RegisterCheckedGroup(
      reg, FunctionSignature("GroupSum", {ValueType::kF32List, ValueType::kU64List, count_type}, ValueType::kF64List),
      reinterpret_cast<void *>(GroupSum<F64ListStruct, F32ListStruct, Count>)));
  JF_RETURN_NOT_OK(RegisterCheckedGroup(
      reg, FunctionSignature("GroupSum", {ValueType::kF64List, ValueType::kU64List, count_type}, ValueType::kF64List),
      reinterpret_cast<void *>(GroupSum<F64ListStruct, F64ListStruct, Count>)));
  return Status::OK();
}

Status InitGroupSumSugarFunc(FunctionRegistry *reg) {
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("GroupSum", {ValueType::kI8List, ValueType::kU64List}, ValueType::kI64List), EmitCheckedGroup));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("GroupSum", {ValueType::kI16List, ValueType::kU64List}, ValueType::kI64List),
      EmitCheckedGroup));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("GroupSum", {ValueType::kI32List, ValueType::kU64List}, ValueType::kI64List),
      EmitCheckedGroup));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("GroupSum", {ValueType::kI64List, ValueType::kU64List}, ValueType::kI64List),
      EmitCheckedGroup));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("GroupSum", {ValueType::kU8List, ValueType::kU64List}, ValueType::kU64List), EmitCheckedGroup));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("GroupSum", {ValueType::kU16List, ValueType::kU64List}, ValueType::kU64List),
      EmitCheckedGroup));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("GroupSum", {ValueType::kU32List, ValueType::kU64List}, ValueType::kU64List),
      EmitCheckedGroup));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("GroupSum", {ValueType::kU64List, ValueType::kU64List}, ValueType::kU64List),
      EmitCheckedGroup));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("GroupSum", {ValueType::kF32List, ValueType::kU64List}, ValueType::kF64List),
      EmitCheckedGroup));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("GroupSum", {ValueType::kF64List, ValueType::kU64List}, ValueType::kF64List),
      EmitCheckedGroup));
  return Status::OK();
}

template <typename Count>
Status InitGroupMaxFunc(FunctionRegistry *reg, ValueType count_type) {
  JF_RETURN_NOT_OK(RegisterCheckedGroup(
      reg, FunctionSignature("GroupMax", {ValueType::kU8List, ValueType::kU64List, count_type}, ValueType::kU8List),
      reinterpret_cast<void *>(GroupMax<U8ListStruct, Count>)));
  JF_RETURN_NOT_OK(RegisterCheckedGroup(
      reg, FunctionSignature("GroupMax", {ValueType::kI8List, ValueType::kU64List, count_type}, ValueType::kI8List),
      reinterpret_cast<void *>(GroupMax<I8ListStruct, Count>)));
  JF_RETURN_NOT_OK(RegisterCheckedGroup(
      reg, FunctionSignature("GroupMax", {ValueType::kU16List, ValueType::kU64List, count_type}, ValueType::kU16List),
      reinterpret_cast<void *>(GroupMax<U16ListStruct, Count>)));
  JF_RETURN_NOT_OK(RegisterCheckedGroup(
      reg, FunctionSignature("GroupMax", {ValueType::kI16List, ValueType::kU64List, count_type}, ValueType::kI16List),
      reinterpret_cast<void *>(GroupMax<I16ListStruct, Count>)));
  JF_RETURN_NOT_OK(RegisterCheckedGroup(
      reg, FunctionSignature("GroupMax", {ValueType::kU32List, ValueType::kU64List, count_type}, ValueType::kU32List),
      reinterpret_cast<void *>(GroupMax<U32ListStruct, Count>)));
  JF_RETURN_NOT_OK(RegisterCheckedGroup(
      reg, FunctionSignature("GroupMax", {ValueType::kI32List, ValueType::kU64List, count_type}, ValueType::kI32List),
      reinterpret_cast<void *>(GroupMax<I32ListStruct, Count>)));
  JF_RETURN_NOT_OK(RegisterCheckedGroup(
      reg, FunctionSignature("GroupMax", {ValueType::kU64List, ValueType::kU64List, count_type}, ValueType::kU64List),
      reinterpret_cast<void *>(GroupMax<U64ListStruct, Count>)));
  JF_RETURN_NOT_OK(RegisterCheckedGroup(
      reg, FunctionSignature("GroupMax", {ValueType::kI64List, ValueType::kU64List, count_type}, ValueType::kI64List),
      reinterpret_cast<void *>(GroupMax<I64ListStruct, Count>)));
  JF_RETURN_NOT_OK(RegisterCheckedGroup(
      reg, FunctionSignature("GroupMax", {ValueType::kF32List, ValueType::kU64List, count_type}, ValueType::kF32List),
      reinterpret_cast<void *>(GroupMax<F32ListStruct, Count>)));
  JF_RETURN_NOT_OK(RegisterCheckedGroup(
      reg, FunctionSignature("GroupMax", {ValueType::kF64List, ValueType::kU64List, count_type}, ValueType::kF64List),
      reinterpret_cast<void *>(GroupMax<F64ListStruct, Count>)));
  return Status::OK();
}

template <typename Count>
Status InitGroupMinFunc(FunctionRegistry *reg, ValueType count_type) {
  JF_RETURN_NOT_OK(RegisterCheckedGroup(
      reg, FunctionSignature("GroupMin", {ValueType::kU8List, ValueType::kU64List, count_type}, ValueType::kU8List),
      reinterpret_cast<void *>(GroupMin<U8ListStruct, Count>)));
  JF_RETURN_NOT_OK(RegisterCheckedGroup(
      reg, FunctionSignature("GroupMin", {ValueType::kI8List, ValueType::kU64List, count_type}, ValueType::kI8List),
      reinterpret_cast<void *>(GroupMin<I8ListStruct, Count>)));
  JF_RETURN_NOT_OK(RegisterCheckedGroup(
      reg, FunctionSignature("GroupMin", {ValueType::kU16List, ValueType::kU64List, count_type}, ValueType::kU16List),
      reinterpret_cast<void *>(GroupMin<U16ListStruct, Count>)));
  JF_RETURN_NOT_OK(RegisterCheckedGroup(
      reg, FunctionSignature("GroupMin", {ValueType::kI16List, ValueType::kU64List, count_type}, ValueType::kI16List),
      reinterpret_cast<void *>(GroupMin<I16ListStruct, Count>)));
  JF_RETURN_NOT_OK(RegisterCheckedGroup(
      reg, FunctionSignature("GroupMin", {ValueType::kU32List, ValueType::kU64List, count_type}, ValueType::kU32List),
      reinterpret_cast<void *>(GroupMin<U32ListStruct, Count>)));
  JF_RETURN_NOT_OK(RegisterCheckedGroup(
      reg, FunctionSignature("GroupMin", {ValueType::kI32List, ValueType::kU64List, count_type}, ValueType::kI32List),
      reinterpret_cast<void *>(GroupMin<I32ListStruct, Count>)));
  JF_RETURN_NOT_OK(RegisterCheckedGroup(
      reg, FunctionSignature("GroupMin", {ValueType::kU64List, ValueType::kU64List, count_type}, ValueType::kU64List),
      reinterpret_cast<void *>(GroupMin<U64ListStruct, Count>)));
  JF_RETURN_NOT_OK(RegisterCheckedGroup(
      reg, FunctionSignature("GroupMin", {ValueType::kI64List, ValueType::kU64List, count_type}, ValueType::kI64List),
      reinterpret_cast<void *>(GroupMin<I64ListStruct, Count>)));
  JF_RETURN_NOT_OK(RegisterCheckedGroup(
      reg, FunctionSignature("GroupMin", {ValueType::kF32List, ValueType::kU64List, count_type}, ValueType::kF32List),
      reinterpret_cast<void *>(GroupMin<F32ListStruct, Count>)));
  JF_RETURN_NOT_OK(RegisterCheckedGroup(
      reg, FunctionSignature("GroupMin", {ValueType::kF64List, ValueType::kU64List, count_type}, ValueType::kF64List),
      reinterpret_cast<void *>(GroupMin<F64ListStruct, Count>)));
  return Status::OK();
}

Status InitGroupMaxSugarFunc(FunctionRegistry *reg) {
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("GroupMax", {ValueType::kU8List, ValueType::kU64List}, ValueType::kU8List), EmitCheckedGroup));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("GroupMax", {ValueType::kI8List, ValueType::kU64List}, ValueType::kI8List), EmitCheckedGroup));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("GroupMax", {ValueType::kU16List, ValueType::kU64List}, ValueType::kU16List),
      EmitCheckedGroup));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("GroupMax", {ValueType::kI16List, ValueType::kU64List}, ValueType::kI16List),
      EmitCheckedGroup));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("GroupMax", {ValueType::kU32List, ValueType::kU64List}, ValueType::kU32List),
      EmitCheckedGroup));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("GroupMax", {ValueType::kI32List, ValueType::kU64List}, ValueType::kI32List),
      EmitCheckedGroup));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("GroupMax", {ValueType::kU64List, ValueType::kU64List}, ValueType::kU64List),
      EmitCheckedGroup));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("GroupMax", {ValueType::kI64List, ValueType::kU64List}, ValueType::kI64List),
      EmitCheckedGroup));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("GroupMax", {ValueType::kF32List, ValueType::kU64List}, ValueType::kF32List),
      EmitCheckedGroup));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("GroupMax", {ValueType::kF64List, ValueType::kU64List}, ValueType::kF64List),
      EmitCheckedGroup));
  return Status::OK();
}

Status InitGroupMinSugarFunc(FunctionRegistry *reg) {
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("GroupMin", {ValueType::kU8List, ValueType::kU64List}, ValueType::kU8List), EmitCheckedGroup));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("GroupMin", {ValueType::kI8List, ValueType::kU64List}, ValueType::kI8List), EmitCheckedGroup));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("GroupMin", {ValueType::kU16List, ValueType::kU64List}, ValueType::kU16List),
      EmitCheckedGroup));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("GroupMin", {ValueType::kI16List, ValueType::kU64List}, ValueType::kI16List),
      EmitCheckedGroup));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("GroupMin", {ValueType::kU32List, ValueType::kU64List}, ValueType::kU32List),
      EmitCheckedGroup));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("GroupMin", {ValueType::kI32List, ValueType::kU64List}, ValueType::kI32List),
      EmitCheckedGroup));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("GroupMin", {ValueType::kU64List, ValueType::kU64List}, ValueType::kU64List),
      EmitCheckedGroup));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("GroupMin", {ValueType::kI64List, ValueType::kU64List}, ValueType::kI64List),
      EmitCheckedGroup));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("GroupMin", {ValueType::kF32List, ValueType::kU64List}, ValueType::kF32List),
      EmitCheckedGroup));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("GroupMin", {ValueType::kF64List, ValueType::kU64List}, ValueType::kF64List),
      EmitCheckedGroup));
  return Status::OK();
}

template <typename Count>
Status InitGroupAvgFunc(FunctionRegistry *reg, ValueType count_type) {
  JF_RETURN_NOT_OK(RegisterCheckedGroup(
      reg, FunctionSignature("GroupAvg", {ValueType::kU8List, ValueType::kU64List, count_type}, ValueType::kF64List),
      reinterpret_cast<void *>(GroupAvg<U8ListStruct, Count>)));
  JF_RETURN_NOT_OK(RegisterCheckedGroup(
      reg, FunctionSignature("GroupAvg", {ValueType::kI8List, ValueType::kU64List, count_type}, ValueType::kF64List),
      reinterpret_cast<void *>(GroupAvg<I8ListStruct, Count>)));
  JF_RETURN_NOT_OK(RegisterCheckedGroup(
      reg, FunctionSignature("GroupAvg", {ValueType::kU16List, ValueType::kU64List, count_type}, ValueType::kF64List),
      reinterpret_cast<void *>(GroupAvg<U16ListStruct, Count>)));
  JF_RETURN_NOT_OK(RegisterCheckedGroup(
      reg, FunctionSignature("GroupAvg", {ValueType::kI16List, ValueType::kU64List, count_type}, ValueType::kF64List),
      reinterpret_cast<void *>(GroupAvg<I16ListStruct, Count>)));
  JF_RETURN_NOT_OK(RegisterCheckedGroup(
      reg, FunctionSignature("GroupAvg", {ValueType::kU32List, ValueType::kU64List, count_type}, ValueType::kF64List),
      reinterpret_cast<void *>(GroupAvg<U32ListStruct, Count>)));
  JF_RETURN_NOT_OK(RegisterCheckedGroup(
      reg, FunctionSignature("GroupAvg", {ValueType::kI32List, ValueType::kU64List, count_type}, ValueType::kF64List),
      reinterpret_cast<void *>(GroupAvg<I32ListStruct, Count>)));
  JF_RETURN_NOT_OK(RegisterCheckedGroup(
      reg, FunctionSignature("GroupAvg", {ValueType::kU64List, ValueType::kU64List, count_type}, ValueType::kF64List),
      reinterpret_cast<void *>(GroupAvg<U64ListStruct, Count>)));
  JF_RETURN_NOT_OK(RegisterCheckedGroup(
      reg, FunctionSignature("GroupAvg", {ValueType::kI64List, ValueType::kU64List, count_type}, ValueType::kF64List),
      reinterpret_cast<void *>(GroupAvg<I64ListStruct, Count>)));
  JF_RETURN_NOT_OK(RegisterCheckedGroup(
      reg, FunctionSignature("GroupAvg", {ValueType::kF32List, ValueType::kU64List, count_type}, ValueType::kF64List),
      reinterpret_cast<void *>(GroupAvg<F32ListStruct, Count>)));
  JF_RETURN_NOT_OK(RegisterCheckedGroup(
      reg, FunctionSignature("GroupAvg", {ValueType::kF64List, ValueType::kU64List, count_type}, ValueType::kF64List),
      reinterpret_cast<void *>(GroupAvg<F64ListStruct, Count>)));
  return Status::OK();
}

Status InitGroupAvgSugarFunc(FunctionRegistry *reg) {
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("GroupAvg", {ValueType::kU8List, ValueType::kU64List}, ValueType::kF64List), EmitCheckedGroup));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("GroupAvg", {ValueType::kI8List, ValueType::kU64List}, ValueType::kF64List), EmitCheckedGroup));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("GroupAvg", {ValueType::kU16List, ValueType::kU64List}, ValueType::kF64List),
      EmitCheckedGroup));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("GroupAvg", {ValueType::kI16List, ValueType::kU64List}, ValueType::kF64List),
      EmitCheckedGroup));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("GroupAvg", {ValueType::kU32List, ValueType::kU64List}, ValueType::kF64List),
      EmitCheckedGroup));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("GroupAvg", {ValueType::kI32List, ValueType::kU64List}, ValueType::kF64List),
      EmitCheckedGroup));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("GroupAvg", {ValueType::kU64List, ValueType::kU64List}, ValueType::kF64List),
      EmitCheckedGroup));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("GroupAvg", {ValueType::kI64List, ValueType::kU64List}, ValueType::kF64List),
      EmitCheckedGroup));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("GroupAvg", {ValueType::kF32List, ValueType::kU64List}, ValueType::kF64List),
      EmitCheckedGroup));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(
      FunctionSignature("GroupAvg", {ValueType::kF64List, ValueType::kU64List}, ValueType::kF64List),
      EmitCheckedGroup));
  return Status::OK();
}

}  // namespace

Status InitListGroupFunc(FunctionRegistry *reg) {
  JF_RETURN_NOT_OK(InitGroupIndexFunc(reg));
  JF_RETURN_NOT_OK(InitGroupCountFunc(reg));
  JF_RETURN_NOT_OK(InitGroupKeysFunc<uint64_t>(reg, ValueType::kU64));
  JF_RETURN_NOT_OK(InitGroupKeysFunc<uint32_t>(reg, ValueType::kU32));
  JF_RETURN_NOT_OK(InitGroupKeysSugarFunc(reg));
  JF_RETURN_NOT_OK(InitGroupSumFunc<uint64_t>(reg, ValueType::kU64));
  JF_RETURN_NOT_OK(InitGroupSumFunc<uint32_t>(reg, ValueType::kU32));
  JF_RETURN_NOT_OK(InitGroupSumSugarFunc(reg));
  JF_RETURN_NOT_OK(InitGroupMaxFunc<uint64_t>(reg, ValueType::kU64));
  JF_RETURN_NOT_OK(InitGroupMaxFunc<uint32_t>(reg, ValueType::kU32));
  JF_RETURN_NOT_OK(InitGroupMaxSugarFunc(reg));
  JF_RETURN_NOT_OK(InitGroupMinFunc<uint64_t>(reg, ValueType::kU64));
  JF_RETURN_NOT_OK(InitGroupMinFunc<uint32_t>(reg, ValueType::kU32));
  JF_RETURN_NOT_OK(InitGroupMinSugarFunc(reg));
  JF_RETURN_NOT_OK(InitGroupAvgFunc<uint64_t>(reg, ValueType::kU64));
  JF_RETURN_NOT_OK(InitGroupAvgFunc<uint32_t>(reg, ValueType::kU32));
  JF_RETURN_NOT_OK(InitGroupAvgSugarFunc(reg));
  return Status::OK();
}

}  // namespace jitfusion
