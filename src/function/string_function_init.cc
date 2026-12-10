/*
 * @Author: victorika
 * @Date: 2025-01-23 12:36:51
 * @Last Modified by: victorika
 * @Last Modified time: 2026-05-11 16:38:52
 */
#include <array>
#include <charconv>
#include <cstring>
#include <string_view>
#include <system_error>
#include "codegen/codegen.h"
#include "exec_engine.h"
#include "function_init.h"
#include "function_registry.h"
#include "status.h"
#include "string_integer_cast.h"
#include "type.h"

namespace jitfusion {

namespace {

inline StringStruct StringConcat(StringStruct a, StringStruct b, void *exec_context) {
  auto *exec_ctx = reinterpret_cast<ExecContext *>(exec_context);
  StringStruct result;
  result.len = a.len + b.len;
  result.data = reinterpret_cast<char *>(exec_ctx->arena.Allocate(result.len * sizeof(char)));
  if (a.len != 0) {
    memcpy(result.data, a.data, a.len * sizeof(char));
  }
  if (b.len != 0) {
    memcpy(result.data + a.len, b.data, b.len * sizeof(char));
  }
  return result;
}

inline int32_t StringCmp(StringStruct a, StringStruct b) {
  std::string_view va(a.data, a.len);
  std::string_view vb(b.data, b.len);
  return va.compare(vb);
}

inline uint8_t StringContains(StringStruct haystack, StringStruct needle) {
  std::string_view vh(haystack.data, haystack.len);
  std::string_view vn(needle.data, needle.len);
  return vh.find(vn) != std::string_view::npos ? 1 : 0;
}

template <typename T>
inline StringStruct CastNumericToString(T value, void *exec_context) {
  auto *exec_ctx = reinterpret_cast<ExecContext *>(exec_context);
  std::array<char, 64> buf;
  auto [ptr, ec] = std::to_chars(buf.data(), buf.data() + buf.size(), value);
  int written = static_cast<int>(ptr - buf.data());
  StringStruct result;
  result.data = reinterpret_cast<char *>(exec_ctx->arena.Allocate(written));
  memcpy(result.data, buf.data(), written);
  result.len = written;
  return result;
}

template <typename T>
inline T CastStringToNumeric(StringStruct a, void *exec_context) {
  T val{};
  if (const auto error = ParseStringToInteger(a, &val); error != std::errc{}) {
    static_cast<ExecContext *>(exec_context)->AddError(StringToIntegerErrorMessage(error));
    return T{};
  }
  return val;
}

llvm::Value *CallBuiltinStringLenFunction(const FunctionSignature & /*sign*/,
                                          const std::vector<llvm::Type *> & /*arg_llvm_type_list*/,
                                          const std::vector<llvm::Value *> &arg_llvm_value_list,
                                          IRCodeGenContext &ctx) {
  llvm::Value *len_value = ctx.builder.CreateExtractValue(arg_llvm_value_list[0], {1}, "len_value");
  return len_value;
}

}  // namespace

Status InitStringInternalFunc(FunctionRegistry *reg) {
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFuncWithExecCtx(
      FunctionSignature("StringConcat", {ValueType::kString, ValueType::kString}, ValueType::kString),
      reinterpret_cast<void *>(StringConcat)));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFunc(
      FunctionSignature("StringCmp", {ValueType::kString, ValueType::kString}, ValueType::kI32),
      reinterpret_cast<void *>(StringCmp)));
  JF_RETURN_NOT_OK(reg->RegisterLLVMIntrinicFunc(FunctionSignature("StringLen", {ValueType::kString}, ValueType::kU32),
                                                 CallBuiltinStringLenFunction));
  JF_RETURN_NOT_OK(reg->RegisterReadOnlyCFunc(
      FunctionSignature("StringContains", {ValueType::kString, ValueType::kString}, ValueType::kU8),
      reinterpret_cast<void *>(StringContains)));

  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("CastString", {ValueType::kU8}, ValueType::kString),
                                            reinterpret_cast<void *>(CastNumericToString<uint8_t>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("CastString", {ValueType::kI8}, ValueType::kString),
                                            reinterpret_cast<void *>(CastNumericToString<int8_t>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("CastString", {ValueType::kU16}, ValueType::kString),
                                            reinterpret_cast<void *>(CastNumericToString<uint16_t>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("CastString", {ValueType::kI16}, ValueType::kString),
                                            reinterpret_cast<void *>(CastNumericToString<int16_t>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("CastString", {ValueType::kU32}, ValueType::kString),
                                            reinterpret_cast<void *>(CastNumericToString<uint32_t>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("CastString", {ValueType::kI32}, ValueType::kString),
                                            reinterpret_cast<void *>(CastNumericToString<int32_t>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("CastString", {ValueType::kU64}, ValueType::kString),
                                            reinterpret_cast<void *>(CastNumericToString<uint64_t>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("CastString", {ValueType::kI64}, ValueType::kString),
                                            reinterpret_cast<void *>(CastNumericToString<int64_t>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("CastString", {ValueType::kF32}, ValueType::kString),
                                            reinterpret_cast<void *>(CastNumericToString<float>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("CastString", {ValueType::kF64}, ValueType::kString),
                                            reinterpret_cast<void *>(CastNumericToString<double>)));

  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("CastU8", {ValueType::kString}, ValueType::kU8),
                                            reinterpret_cast<void *>(CastStringToNumeric<uint8_t>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("CastI8", {ValueType::kString}, ValueType::kI8),
                                            reinterpret_cast<void *>(CastStringToNumeric<int8_t>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("CastU16", {ValueType::kString}, ValueType::kU16),
                                            reinterpret_cast<void *>(CastStringToNumeric<uint16_t>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("CastI16", {ValueType::kString}, ValueType::kI16),
                                            reinterpret_cast<void *>(CastStringToNumeric<int16_t>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("CastU32", {ValueType::kString}, ValueType::kU32),
                                            reinterpret_cast<void *>(CastStringToNumeric<uint32_t>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("CastI32", {ValueType::kString}, ValueType::kI32),
                                            reinterpret_cast<void *>(CastStringToNumeric<int32_t>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("CastU64", {ValueType::kString}, ValueType::kU64),
                                            reinterpret_cast<void *>(CastStringToNumeric<uint64_t>)));
  JF_RETURN_NOT_OK(
      reg->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("CastI64", {ValueType::kString}, ValueType::kI64),
                                            reinterpret_cast<void *>(CastStringToNumeric<int64_t>)));

  return Status::OK();
}

}  // namespace jitfusion
