/*
 * @Author: victorika
 * @Date: 2026-12-11 15:08:20
 * @Last Modified by: victorika
 * @Last Modified time: 2026-12-11 17:21:31
 */
#include "function_registry.h"

#include <cstdint>
#include <limits>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "exec_engine.h"
#include "exec_node.h"
#include "gtest/gtest.h"
#include "type.h"

namespace jitfusion {
namespace {

int32_t Sum(int32_t lhs, int32_t rhs) { return lhs + rhs; }
double FractionalSum(int32_t lhs, int32_t rhs) { return lhs + rhs + 0.5; }
int32_t SumWithContext(int32_t lhs, int32_t rhs, void* context) { return context != nullptr ? Sum(lhs, rhs) : -1; }
int32_t AlternateSumWithContext(int32_t lhs, int32_t rhs, void* context) {
  return context != nullptr ? Sum(lhs, rhs) + 1 : -1;
}
double FractionalSumWithContext(int32_t lhs, int32_t rhs, void* context) {
  return context != nullptr ? FractionalSum(lhs, rhs) : -1;
}
void Store(void* output, int32_t value) { *static_cast<int32_t*>(output) = value; }
void StoreLast(int32_t value, void* output) { Store(output, value); }

FunctionSignature SumSignature(ValueType return_type, bool explicit_context = false) {
  std::vector<ValueType> params{ValueType::kI32, ValueType::kI32};
  if (explicit_context) {
    params.emplace_back(ValueType::kPtr);
  }
  return {"registered_sum", std::move(params), return_type};
}

class FunctionRegistryTest : public ::testing::Test {
 public:
  void SetUp() override { ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry_).ok()); }

  void CheckRegisteredFunction(ValueType expected_type, void* expected_pointer, bool explicit_context = false,
                               bool needs_exec_ctx = false) {
    auto signature = SumSignature(ValueType::kUnknown, explicit_context);
    FunctionStructure function;
    auto status = registry_->GetFuncBySign(signature, &function);
    ASSERT_TRUE(status.ok()) << status.ToString();
    EXPECT_EQ(signature.GetRetType(), expected_type);
    EXPECT_EQ(function.c_func_ptr, expected_pointer);
    EXPECT_EQ(function.needs_exec_ctx, needs_exec_ctx);
  }

  template <typename T>
  void CheckExecution(T expected, bool explicit_context = false) {
    std::vector<std::unique_ptr<ExecNode>> args;
    args.emplace_back(std::make_unique<ConstantValueNode>(int32_t{1}));
    args.emplace_back(std::make_unique<ConstantValueNode>(int32_t{2}));
    if (explicit_context) {
      args.emplace_back(std::make_unique<ExecContextNode>());
    }
    std::unique_ptr<ExecNode> node = std::make_unique<FunctionNode>("registered_sum", std::move(args));
    ExecEngine engine;
    auto status = engine.Compile(node, registry_);
    ASSERT_TRUE(status.ok()) << status.ToString();
    RetType result;
    status = engine.Execute(nullptr, &result);
    ASSERT_TRUE(status.ok()) << status.ToString();
    ASSERT_TRUE(std::holds_alternative<T>(result));
    EXPECT_EQ(std::get<T>(result), expected);
  }

  std::unique_ptr<FunctionRegistry> registry_;
};

TEST_F(FunctionRegistryTest, OverrideUpdatesReturnTypeAndCallback) {
  ASSERT_TRUE(registry_->RegisterReadOnlyCFunc(SumSignature(ValueType::kI32), reinterpret_cast<void*>(Sum)).ok());
  ASSERT_TRUE(
      registry_->RegisterReadOnlyCFunc(SumSignature(ValueType::kF64), reinterpret_cast<void*>(FractionalSum), true)
          .ok());
  ASSERT_NO_FATAL_FAILURE(CheckRegisteredFunction(ValueType::kF64, reinterpret_cast<void*>(FractionalSum)));
  ASSERT_NO_FATAL_FAILURE(CheckExecution(3.5));

  ASSERT_TRUE(registry_->RegisterReadOnlyCFunc(SumSignature(ValueType::kI32), reinterpret_cast<void*>(Sum), true).ok());
  ASSERT_NO_FATAL_FAILURE(CheckRegisteredFunction(ValueType::kI32, reinterpret_cast<void*>(Sum)));
  ASSERT_NO_FATAL_FAILURE(CheckExecution(int32_t{3}));
}

TEST_F(FunctionRegistryTest, DuplicateDoesNotChangeReturnTypeOrCallback) {
  ASSERT_TRUE(registry_->RegisterReadOnlyCFunc(SumSignature(ValueType::kI32), reinterpret_cast<void*>(Sum)).ok());
  auto status = registry_->RegisterReadOnlyCFunc(SumSignature(ValueType::kF64), reinterpret_cast<void*>(FractionalSum));
  ASSERT_FALSE(status.ok());
  EXPECT_NE(status.ToString().find("already registered"), std::string::npos);
  ASSERT_NO_FATAL_FAILURE(CheckRegisteredFunction(ValueType::kI32, reinterpret_cast<void*>(Sum)));
  ASSERT_NO_FATAL_FAILURE(CheckExecution(int32_t{3}));
}

class ContextFunctionRegistryTest : public FunctionRegistryTest, public ::testing::WithParamInterface<bool> {
 protected:
  Status RegisterWithContext(ValueType return_type, void* pointer, bool allow_override = false) {
    auto signature = SumSignature(return_type);
    if (GetParam()) {
      return registry_->RegisterCommutativeCFuncWithExecCtx(signature, pointer, allow_override);
    }
    return registry_->RegisterReadOnlyCFuncWithExecCtx(signature, pointer, allow_override);
  }
};

TEST_P(ContextFunctionRegistryTest, LegacyConflictLeavesModernSignatureAbsentAndCanRetry) {
  ASSERT_TRUE(
      registry_->RegisterReadOnlyCFunc(SumSignature(ValueType::kI32, true), reinterpret_cast<void*>(SumWithContext))
          .ok());
  auto status = RegisterWithContext(ValueType::kF64, reinterpret_cast<void*>(FractionalSumWithContext));
  ASSERT_FALSE(status.ok());
  EXPECT_NE(status.ToString().find("already registered"), std::string::npos);
  auto modern = SumSignature(ValueType::kUnknown);
  FunctionStructure function;
  EXPECT_FALSE(registry_->GetFuncBySign(modern, &function).ok());
  ASSERT_NO_FATAL_FAILURE(CheckRegisteredFunction(ValueType::kI32, reinterpret_cast<void*>(SumWithContext), true));
  ASSERT_NO_FATAL_FAILURE(CheckExecution(int32_t{3}, true));

  ASSERT_TRUE(RegisterWithContext(ValueType::kF64, reinterpret_cast<void*>(FractionalSumWithContext), true).ok());
  ASSERT_NO_FATAL_FAILURE(
      CheckRegisteredFunction(ValueType::kF64, reinterpret_cast<void*>(FractionalSumWithContext), false, true));
  ASSERT_NO_FATAL_FAILURE(
      CheckRegisteredFunction(ValueType::kF64, reinterpret_cast<void*>(FractionalSumWithContext), true));
  ASSERT_NO_FATAL_FAILURE(CheckExecution(3.5));
  ASSERT_NO_FATAL_FAILURE(CheckExecution(3.5, true));
}

TEST_P(ContextFunctionRegistryTest, ModernConflictLeavesLegacySignatureAbsent) {
  ASSERT_TRUE(registry_->RegisterReadOnlyCFunc(SumSignature(ValueType::kI32), reinterpret_cast<void*>(Sum)).ok());
  auto status = RegisterWithContext(ValueType::kF64, reinterpret_cast<void*>(FractionalSumWithContext));
  ASSERT_FALSE(status.ok());
  auto legacy = SumSignature(ValueType::kUnknown, true);
  FunctionStructure function;
  EXPECT_FALSE(registry_->GetFuncBySign(legacy, &function).ok());
  ASSERT_NO_FATAL_FAILURE(CheckRegisteredFunction(ValueType::kI32, reinterpret_cast<void*>(Sum)));
  ASSERT_NO_FATAL_FAILURE(CheckExecution(int32_t{3}));
}

TEST_P(ContextFunctionRegistryTest, OverrideUpdatesBothReturnTypesAndCallbacks) {
  ASSERT_TRUE(RegisterWithContext(ValueType::kI32, reinterpret_cast<void*>(SumWithContext)).ok());
  ASSERT_TRUE(RegisterWithContext(ValueType::kF64, reinterpret_cast<void*>(FractionalSumWithContext), true).ok());
  ASSERT_NO_FATAL_FAILURE(
      CheckRegisteredFunction(ValueType::kF64, reinterpret_cast<void*>(FractionalSumWithContext), false, true));
  ASSERT_NO_FATAL_FAILURE(
      CheckRegisteredFunction(ValueType::kF64, reinterpret_cast<void*>(FractionalSumWithContext), true));
  ASSERT_NO_FATAL_FAILURE(CheckExecution(3.5));
  ASSERT_NO_FATAL_FAILURE(CheckExecution(3.5, true));
}

TEST_P(ContextFunctionRegistryTest, RejectsNaturalCallAfterExplicitAliasReturnTypeOverride) {
  ASSERT_TRUE(RegisterWithContext(ValueType::kI32, reinterpret_cast<void*>(SumWithContext)).ok());
  ASSERT_TRUE(registry_
                  ->RegisterReadOnlyCFunc(SumSignature(ValueType::kF64, true),
                                          reinterpret_cast<void*>(FractionalSumWithContext), true)
                  .ok());
  std::vector<std::unique_ptr<ExecNode>> args;
  args.emplace_back(std::make_unique<ConstantValueNode>(int32_t{1}));
  args.emplace_back(std::make_unique<ConstantValueNode>(int32_t{2}));
  std::unique_ptr<ExecNode> node = std::make_unique<FunctionNode>("registered_sum", std::move(args));
  ExecEngine engine;
  auto status = engine.Compile(node, registry_);
  ASSERT_FALSE(status.ok());
  EXPECT_NE(status.ToString().find("inconsistent execution-context alias"), std::string::npos);
  ASSERT_NO_FATAL_FAILURE(CheckExecution(3.5, true));
  ASSERT_TRUE(RegisterWithContext(ValueType::kF64, reinterpret_cast<void*>(FractionalSumWithContext), true).ok());
  ASSERT_NO_FATAL_FAILURE(CheckExecution(3.5));
}

TEST_P(ContextFunctionRegistryTest, RejectsNaturalCallAfterExplicitAliasCallbackOverride) {
  ASSERT_TRUE(RegisterWithContext(ValueType::kI32, reinterpret_cast<void*>(SumWithContext)).ok());
  ASSERT_TRUE(registry_
                  ->RegisterReadOnlyCFunc(SumSignature(ValueType::kI32, true),
                                          reinterpret_cast<void*>(AlternateSumWithContext), true)
                  .ok());
  std::vector<std::unique_ptr<ExecNode>> args;
  args.emplace_back(std::make_unique<ConstantValueNode>(int32_t{1}));
  args.emplace_back(std::make_unique<ConstantValueNode>(int32_t{2}));
  std::unique_ptr<ExecNode> node = std::make_unique<FunctionNode>("registered_sum", std::move(args));
  ExecEngine engine;
  auto status = engine.Compile(node, registry_);
  ASSERT_FALSE(status.ok());
  EXPECT_NE(status.ToString().find("inconsistent execution-context alias"), std::string::npos);
  ASSERT_NO_FATAL_FAILURE(CheckExecution(int32_t{4}, true));
}

TEST_P(ContextFunctionRegistryTest, NullCallbackLeavesBothSignaturesAbsent) {
  auto status = RegisterWithContext(ValueType::kI32, nullptr);
  ASSERT_FALSE(status.ok());
  for (bool explicit_context : {false, true}) {
    auto signature = SumSignature(ValueType::kUnknown, explicit_context);
    FunctionStructure function;
    EXPECT_FALSE(registry_->GetFuncBySign(signature, &function).ok());
  }
  ASSERT_TRUE(RegisterWithContext(ValueType::kI32, reinterpret_cast<void*>(SumWithContext)).ok());
  ASSERT_NO_FATAL_FAILURE(CheckExecution(int32_t{3}));
}

INSTANTIATE_TEST_SUITE_P(ReadOnlyAndCommutative, ContextFunctionRegistryTest, ::testing::Bool());

TEST_F(FunctionRegistryTest, InvalidStorePositionDoesNotRegisterFunction) {
  FunctionSignature signature("registered_store", {ValueType::kPtr, ValueType::kI32}, ValueType::kVoid);
  for (uint32_t position : {0u, 2u, 3u, std::numeric_limits<uint32_t>::max()}) {
    SCOPED_TRACE(position);
    auto status = registry_->RegisterStoreCFunc(signature, reinterpret_cast<void*>(Store), position);
    ASSERT_FALSE(status.ok());
    EXPECT_NE(status.ToString().find("Argument Invalid"), std::string::npos);
    EXPECT_NE(status.ToString().find("output_arg_position"), std::string::npos);
    FunctionStructure function;
    EXPECT_FALSE(registry_->GetFuncBySign(signature, &function).ok());
  }
  ASSERT_TRUE(registry_->RegisterStoreCFunc(signature, reinterpret_cast<void*>(Store), 1).ok());
}

TEST_F(FunctionRegistryTest, StorePositionRequiresNonemptyParameters) {
  FunctionSignature signature("registered_store", {}, ValueType::kVoid);
  auto status = registry_->RegisterStoreCFunc(signature, reinterpret_cast<void*>(Store), 1);
  ASSERT_FALSE(status.ok());
  FunctionStructure function;
  EXPECT_FALSE(registry_->GetFuncBySign(signature, &function).ok());
}

TEST_F(FunctionRegistryTest, InvalidStoreOverridePreservesExistingRegistration) {
  FunctionSignature signature("registered_store", {ValueType::kPtr, ValueType::kI32}, ValueType::kVoid);
  ASSERT_TRUE(registry_->RegisterStoreCFunc(signature, reinterpret_cast<void*>(Store), 1).ok());
  auto status = registry_->RegisterStoreCFunc(signature, reinterpret_cast<void*>(Store), 0, true);
  ASSERT_FALSE(status.ok());
  FunctionStructure function;
  status = registry_->GetFuncBySign(signature, &function);
  ASSERT_TRUE(status.ok());
  EXPECT_EQ(signature.GetRetType(), ValueType::kVoid);
  EXPECT_EQ(function.c_func_ptr, reinterpret_cast<void*>(Store));
  std::vector<std::unique_ptr<ExecNode>> args;
  args.emplace_back(std::make_unique<OutputNode>());
  args.emplace_back(std::make_unique<ConstantValueNode>(int32_t{42}));
  std::unique_ptr<ExecNode> node = std::make_unique<FunctionNode>("registered_store", std::move(args));
  ExecEngine engine;
  status = engine.Compile(node, registry_);
  ASSERT_TRUE(status.ok()) << status.ToString();
  int32_t result = 0;
  status = engine.Execute(nullptr, static_cast<void*>(&result));
  ASSERT_TRUE(status.ok()) << status.ToString();
  EXPECT_EQ(result, 42);
}

TEST_F(FunctionRegistryTest, StorePositionCanIdentifyLastPointerParameter) {
  FunctionSignature signature("registered_store", {ValueType::kI32, ValueType::kPtr}, ValueType::kVoid);
  ASSERT_TRUE(registry_->RegisterStoreCFunc(signature, reinterpret_cast<void*>(StoreLast), 2).ok());
  std::vector<std::unique_ptr<ExecNode>> args;
  args.emplace_back(std::make_unique<ConstantValueNode>(int32_t{42}));
  args.emplace_back(std::make_unique<OutputNode>());
  std::unique_ptr<ExecNode> node = std::make_unique<FunctionNode>("registered_store", std::move(args));
  ExecEngine engine;
  auto status = engine.Compile(node, registry_);
  ASSERT_TRUE(status.ok()) << status.ToString();
  int32_t result = 0;
  status = engine.Execute(nullptr, static_cast<void*>(&result));
  ASSERT_TRUE(status.ok()) << status.ToString();
  EXPECT_EQ(result, 42);
}

}  // namespace
}  // namespace jitfusion
