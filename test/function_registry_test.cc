/*
 * @Author: victorika
 * @Date: 2026-12-11 15:08:20
 * @Last Modified by: victorika
 * @Last Modified time: 2026-12-14 13:50:46
 */
#include "function_registry.h"

#include <cstdint>
#include <limits>
#include <memory>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "exec_engine.h"
#include "exec_node.h"
#include "gtest/gtest.h"
#include "ir_codegen_context.h"
#include "llvm/ExecutionEngine/Orc/LLJIT.h"
#include "llvm/IR/BasicBlock.h"
#include "llvm/IR/DerivedTypes.h"
#include "llvm/IR/Function.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/LLVMContext.h"
#include "llvm/IR/Module.h"
#include "llvm/IR/Type.h"
#include "llvm/Support/Error.h"
#include "llvm/Support/TargetSelect.h"
#include "type.h"

namespace jitfusion {
namespace {

int32_t Sum(int32_t lhs, int32_t rhs) { return lhs + rhs; }
int32_t AlternateSum(int32_t lhs, int32_t rhs) { return Sum(lhs, rhs) + 1; }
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
    EXPECT_EQ(function.func_type, FunctionType::kCFunc);
    EXPECT_EQ(function.c_func_ptr, expected_pointer);
    EXPECT_EQ(function.needs_exec_ctx, needs_exec_ctx);
  }

  void CheckExecution(int32_t expected, bool explicit_context = false) {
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
    ASSERT_TRUE(std::holds_alternative<int32_t>(result));
    EXPECT_EQ(std::get<int32_t>(result), expected);
  }

  std::unique_ptr<FunctionRegistry> registry_;
};

TEST_F(FunctionRegistryTest, InternalReadOnlyFunctionHasReadOnlyAndNoThrowAttributes) {
  const auto signature = SumSignature(ValueType::kI32);
  ASSERT_TRUE(registry_->RegisterInternalReadOnlyCFunc(signature, reinterpret_cast<void*>(Sum)).ok());
  llvm::LLVMContext context;
  llvm::Module module("internal_function_attributes", context);
  auto* int_type = llvm::Type::getInt32Ty(context);
  auto* type = llvm::FunctionType::get(int_type, {int_type, int_type}, false);
  auto* function = llvm::Function::Create(type, llvm::Function::ExternalLinkage, signature.ToString(), module);
  ASSERT_TRUE(registry_->SetCFuncAttr(&module).ok());
  EXPECT_TRUE(function->onlyReadsMemory());
  EXPECT_TRUE(function->doesNotThrow());
}

TEST_F(FunctionRegistryTest, InternalReadOnlyFunctionCannotBeCalledOrOverridden) {
  auto signature = SumSignature(ValueType::kI32);
  ASSERT_TRUE(registry_->RegisterInternalReadOnlyCFunc(signature, reinterpret_cast<void*>(Sum)).ok());
  FunctionStructure function;
  auto status = registry_->GetFuncBySign(signature, &function);
  ASSERT_FALSE(status.ok());
  EXPECT_NE(status.ToString().find("not found"), std::string::npos);
  std::vector<std::unique_ptr<ExecNode>> args;
  args.emplace_back(std::make_unique<ConstantValueNode>(int32_t{1}));
  args.emplace_back(std::make_unique<ConstantValueNode>(int32_t{2}));
  std::unique_ptr<ExecNode> node = std::make_unique<FunctionNode>("registered_sum", std::move(args));
  ExecEngine engine;
  status = engine.Compile(node, registry_);
  ASSERT_FALSE(status.ok());
  EXPECT_NE(status.ToString().find("not found"), std::string::npos);
  status = registry_->RegisterReadOnlyCFunc(signature, reinterpret_cast<void*>(AlternateSum), true);
  ASSERT_FALSE(status.ok());
  EXPECT_NE(status.ToString().find("cannot override internal function"), std::string::npos);
  EXPECT_FALSE(registry_->RegisterInternalReadOnlyCFunc(signature, reinterpret_cast<void*>(AlternateSum)).ok());
}

TEST_F(FunctionRegistryTest, InternalReadOnlyNullCallbackLeavesSignatureAbsent) {
  const auto signature = SumSignature(ValueType::kI32);
  EXPECT_FALSE(registry_->RegisterInternalReadOnlyCFunc(signature, nullptr).ok());
  ASSERT_TRUE(registry_->RegisterReadOnlyCFunc(signature, reinterpret_cast<void*>(Sum)).ok());
  ASSERT_NO_FATAL_FAILURE(CheckExecution(int32_t{3}));
}

TEST_F(FunctionRegistryTest, OverrideRejectsDifferentReturnType) {
  ASSERT_TRUE(registry_->RegisterReadOnlyCFunc(SumSignature(ValueType::kI32), reinterpret_cast<void*>(Sum)).ok());
  auto status =
      registry_->RegisterReadOnlyCFunc(SumSignature(ValueType::kF64), reinterpret_cast<void*>(FractionalSum), true);
  ASSERT_FALSE(status.ok());
  EXPECT_NE(status.ToString().find("Argument Invalid"), std::string::npos);
  EXPECT_NE(status.ToString().find("return type must remain i32 (got f64)"), std::string::npos);
  ASSERT_NO_FATAL_FAILURE(CheckRegisteredFunction(ValueType::kI32, reinterpret_cast<void*>(Sum)));
  ASSERT_NO_FATAL_FAILURE(CheckExecution(int32_t{3}));
}

TEST_F(FunctionRegistryTest, CompatibleOverrideUpdatesCallbackAndAttributes) {
  auto signature = SumSignature(ValueType::kI32);
  auto initial = FunctionStructure{FunctionType::kCFunc, reinterpret_cast<void*>(Sum), nullptr};
  ASSERT_TRUE(registry_->RegisterFunc(signature, std::move(initial)).ok());

  ASSERT_TRUE(registry_->RegisterCommutativeCFunc(signature, reinterpret_cast<void*>(AlternateSum), true).ok());
  FunctionStructure function;
  ASSERT_TRUE(registry_->GetFuncBySign(signature, &function).ok());
  EXPECT_TRUE(static_cast<bool>(function.func_attr_setter));
  ASSERT_NO_FATAL_FAILURE(CheckRegisteredFunction(ValueType::kI32, reinterpret_cast<void*>(AlternateSum)));
  ASSERT_NO_FATAL_FAILURE(CheckExecution(int32_t{4}));
}

TEST_F(FunctionRegistryTest, AttributesApplyOnlyToPhysicalCDeclarations) {
  const auto signature = SumSignature(ValueType::kI32);
  ASSERT_TRUE(registry_->RegisterReadOnlyCFunc(signature, reinterpret_cast<void*>(Sum)).ok());
  const FunctionSignature definition_signature("defined_sum", {ValueType::kI32, ValueType::kI32}, ValueType::kI32);
  ASSERT_TRUE(registry_->RegisterReadOnlyCFunc(definition_signature, reinterpret_cast<void*>(Sum)).ok());
  const FunctionSignature context_signature("context_sum", {ValueType::kI32, ValueType::kI32}, ValueType::kI32);
  ASSERT_TRUE(
      registry_->RegisterReadOnlyCFuncWithExecCtx(context_signature, reinterpret_cast<void*>(SumWithContext)).ok());
  const FunctionSignature physical_signature("context_sum", {ValueType::kI32, ValueType::kI32, ValueType::kPtr},
                                             ValueType::kI32);

  llvm::LLVMContext context;
  llvm::Module module("c_function_attributes", context);
  auto* int_type = llvm::Type::getInt32Ty(context);
  auto* type = llvm::FunctionType::get(int_type, {int_type, int_type}, false);
  auto declare = [&](const std::string& name, llvm::FunctionType* function_type) {
    return llvm::Function::Create(function_type, llvm::Function::ExternalLinkage, name, module);
  };
  auto* function = declare(signature.ToString(), type);
  auto* unknown = declare("unregistered_sum", type);
  auto* natural_context = declare(context_signature.ToString(), type);
  auto* context_type =
      llvm::FunctionType::get(int_type, {int_type, int_type, llvm::PointerType::getUnqual(context)}, false);
  auto* physical_context = declare(physical_signature.ToString(), context_type);
  auto* definition = declare(definition_signature.ToString(), type);
  llvm::IRBuilder<> builder(llvm::BasicBlock::Create(context, "entry", definition));
  builder.CreateRet(builder.getInt32(0));

  ASSERT_TRUE(registry_->SetCFuncAttr(&module).ok());
  EXPECT_TRUE(function->onlyReadsMemory());
  EXPECT_TRUE(function->doesNotThrow());
  EXPECT_TRUE(physical_context->onlyReadsMemory());
  EXPECT_TRUE(physical_context->doesNotThrow());
  for (auto* unchanged : {unknown, natural_context, definition}) {
    EXPECT_FALSE(unchanged->onlyReadsMemory());
    EXPECT_FALSE(unchanged->doesNotThrow());
  }
}

TEST_F(FunctionRegistryTest, AttributeIndexTracksOverridesAndRemovesIntrinsicSymbols) {
  const auto signature = SumSignature(ValueType::kI32);
  ASSERT_TRUE(registry_->RegisterReadOnlyCFunc(signature, reinterpret_cast<void*>(Sum)).ok());
  const auto check_attributes = [&](bool expected_readonly, bool expected_commutative) {
    llvm::LLVMContext context;
    llvm::Module module("overridden_attributes", context);
    auto* int_type = llvm::Type::getInt32Ty(context);
    auto* type = llvm::FunctionType::get(int_type, {int_type, int_type}, false);
    auto* function = llvm::Function::Create(type, llvm::Function::ExternalLinkage, signature.ToString(), module);
    ASSERT_TRUE(registry_->SetCFuncAttr(&module).ok());
    EXPECT_EQ(function->onlyReadsMemory(), expected_readonly);
    EXPECT_EQ(function->doesNotThrow(), expected_readonly);
    EXPECT_EQ(function->hasFnAttribute(kCommutative), expected_commutative);
  };
  ASSERT_NO_FATAL_FAILURE(check_attributes(true, false));
  ASSERT_TRUE(registry_->RegisterCommutativeCFunc(signature, reinterpret_cast<void*>(AlternateSum), true).ok());
  ASSERT_NO_FATAL_FAILURE(check_attributes(true, true));
  auto emit = [](const auto&, const auto&, const auto& args, IRCodeGenContext& ctx) {
    return ctx.builder.CreateAdd(args[0], args[1]);
  };
  ASSERT_TRUE(registry_->RegisterLLVMIntrinicFunc(signature, emit, true).ok());
  ASSERT_NO_FATAL_FAILURE(check_attributes(false, false));
  ASSERT_TRUE(registry_->RegisterReadOnlyCFunc(signature, reinterpret_cast<void*>(Sum), true).ok());
  ASSERT_NO_FATAL_FAILURE(check_attributes(true, false));
  ASSERT_NO_FATAL_FAILURE(CheckExecution(int32_t{3}));
}

TEST_F(FunctionRegistryTest, SymbolIndexSurvivesRegistryGrowthAndCopy) {
  const auto signature = SumSignature(ValueType::kI32);
  ASSERT_TRUE(registry_->RegisterReadOnlyCFunc(signature, reinterpret_cast<void*>(Sum)).ok());
  for (int i = 0; i < 2048; ++i) {
    const FunctionSignature extra("unused_sum_" + std::to_string(i), {ValueType::kI32, ValueType::kI32},
                                  ValueType::kI32);
    ASSERT_TRUE(registry_->RegisterReadOnlyCFunc(extra, reinterpret_cast<void*>(AlternateSum)).ok());
  }
  auto copied = std::make_unique<FunctionRegistry>(*registry_);
  ASSERT_TRUE(registry_->RegisterReadOnlyCFunc(signature, reinterpret_cast<void*>(AlternateSum), true).ok());
  ASSERT_NO_FATAL_FAILURE(CheckExecution(int32_t{4}));
  registry_ = std::move(copied);
  ASSERT_NO_FATAL_FAILURE(CheckExecution(int32_t{3}));
}

TEST_F(FunctionRegistryTest, ModuleMappingIncludesOnlyUsedCDeclarations) {
  const auto signature = SumSignature(ValueType::kI32);
  ASSERT_TRUE(registry_->RegisterInternalReadOnlyCFunc(signature, reinterpret_cast<void*>(Sum)).ok());
  const FunctionSignature unused_signature("unused_sum", {ValueType::kI32, ValueType::kI32}, ValueType::kI32);
  ASSERT_TRUE(registry_->RegisterReadOnlyCFunc(unused_signature, reinterpret_cast<void*>(AlternateSum)).ok());
  const FunctionSignature definition_signature("defined_sum", {ValueType::kI32, ValueType::kI32}, ValueType::kI32);
  ASSERT_TRUE(registry_->RegisterReadOnlyCFunc(definition_signature, reinterpret_cast<void*>(Sum)).ok());
  ASSERT_FALSE(llvm::InitializeNativeTarget());
  ASSERT_FALSE(llvm::InitializeNativeTargetAsmPrinter());
  auto jit = llvm::orc::LLJITBuilder().create();
  ASSERT_TRUE(static_cast<bool>(jit)) << llvm::toString(jit.takeError());
  llvm::LLVMContext context;
  llvm::Module module("required_c_functions", context);
  auto* int_type = llvm::Type::getInt32Ty(context);
  auto* type = llvm::FunctionType::get(int_type, {int_type, int_type}, false);
  auto* function = llvm::Function::Create(type, llvm::Function::ExternalLinkage, signature.ToString(), module);
  llvm::Function::Create(type, llvm::Function::ExternalLinkage, unused_signature.ToString(), module);
  auto* definition =
      llvm::Function::Create(type, llvm::Function::ExternalLinkage, definition_signature.ToString(), module);
  llvm::IRBuilder<> builder(llvm::BasicBlock::Create(context, "entry", definition));
  builder.CreateRet(builder.CreateCall(function, {definition->getArg(0), definition->getArg(1)}));
  ASSERT_TRUE(registry_->MappingToJIT(jit->get(), module).ok());
  auto address = (*jit)->lookup(signature.ToString());
  ASSERT_TRUE(static_cast<bool>(address)) << llvm::toString(address.takeError());
  EXPECT_EQ(address->toPtr<void*>(), reinterpret_cast<void*>(Sum));
  for (const auto& name : {unused_signature.ToString(), definition_signature.ToString()}) {
    auto missing = (*jit)->lookup(name);
    EXPECT_FALSE(static_cast<bool>(missing));
    llvm::consumeError(missing.takeError());
  }
}

TEST_F(FunctionRegistryTest, AllSymbolMappingIncludesPhysicalContextAndInternalFunctions) {
  const auto signature = SumSignature(ValueType::kI32);
  ASSERT_TRUE(registry_->RegisterReadOnlyCFuncWithExecCtx(signature, reinterpret_cast<void*>(SumWithContext)).ok());
  const FunctionSignature internal_signature("__internal_sum", {ValueType::kI32, ValueType::kI32}, ValueType::kI32);
  ASSERT_TRUE(registry_->RegisterInternalReadOnlyCFunc(internal_signature, reinterpret_cast<void*>(Sum)).ok());
  ASSERT_FALSE(llvm::InitializeNativeTarget());
  ASSERT_FALSE(llvm::InitializeNativeTargetAsmPrinter());
  auto jit = llvm::orc::LLJITBuilder().create();
  ASSERT_TRUE(static_cast<bool>(jit)) << llvm::toString(jit.takeError());
  ASSERT_TRUE(registry_->MappingToJIT(jit->get()).ok());
  auto physical = (*jit)->lookup(SumSignature(ValueType::kI32, true).ToString());
  ASSERT_TRUE(static_cast<bool>(physical)) << llvm::toString(physical.takeError());
  EXPECT_EQ(physical->toPtr<void*>(), reinterpret_cast<void*>(SumWithContext));
  auto internal = (*jit)->lookup(internal_signature.ToString());
  ASSERT_TRUE(static_cast<bool>(internal)) << llvm::toString(internal.takeError());
  EXPECT_EQ(internal->toPtr<void*>(), reinterpret_cast<void*>(Sum));
  auto natural = (*jit)->lookup(signature.ToString());
  EXPECT_FALSE(static_cast<bool>(natural));
  llvm::consumeError(natural.takeError());
}

TEST_F(FunctionRegistryTest, OverrideCanChangeFunctionKindInBothDirections) {
  auto signature = SumSignature(ValueType::kI32);
  ASSERT_TRUE(registry_->RegisterReadOnlyCFunc(signature, reinterpret_cast<void*>(Sum)).ok());
  ASSERT_NO_FATAL_FAILURE(CheckExecution(int32_t{3}));
  auto emit = [](const auto&, const auto&, const auto& args, IRCodeGenContext& ctx) {
    return ctx.builder.CreateAdd(ctx.builder.CreateAdd(args[0], args[1]), ctx.builder.getInt32(2));
  };
  ASSERT_TRUE(registry_->RegisterLLVMIntrinicFunc(signature, emit, true).ok());
  ASSERT_NO_FATAL_FAILURE(CheckExecution(int32_t{5}));
  ASSERT_TRUE(registry_->RegisterReadOnlyCFunc(signature, reinterpret_cast<void*>(AlternateSum), true).ok());
  ASSERT_NO_FATAL_FAILURE(CheckExecution(int32_t{4}));
}

TEST_F(FunctionRegistryTest, CrossKindOverrideDoesNotChangeExistingCompiledEngine) {
  auto signature = SumSignature(ValueType::kI32);
  ASSERT_TRUE(registry_->RegisterReadOnlyCFunc(signature, reinterpret_cast<void*>(Sum)).ok());
  std::vector<std::unique_ptr<ExecNode>> args;
  args.emplace_back(std::make_unique<ConstantValueNode>(int32_t{1}));
  args.emplace_back(std::make_unique<ConstantValueNode>(int32_t{2}));
  std::unique_ptr<ExecNode> node = std::make_unique<FunctionNode>("registered_sum", std::move(args));
  ExecEngine engine;
  ASSERT_TRUE(engine.Compile(node, registry_).ok());
  ASSERT_TRUE(registry_
                  ->RegisterLLVMIntrinicFunc(
                      signature,
                      [](const auto&, const auto&, const auto&, IRCodeGenContext& ctx) -> llvm::Value* {
                        return ctx.builder.getInt32(7);
                      },
                      true)
                  .ok());
  RetType result;
  ASSERT_TRUE(engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<int32_t>(result), 3);
  ASSERT_NO_FATAL_FAILURE(CheckExecution(int32_t{7}));
}

TEST_F(FunctionRegistryTest, CrossKindOverrideSupportsImplicitExecutionContext) {
  auto signature = SumSignature(ValueType::kI32);
  auto emit = [](const auto&, const auto&, const auto& args, IRCodeGenContext& ctx) {
    return ctx.builder.CreateAdd(args[0], args[1]);
  };
  ASSERT_TRUE(registry_->RegisterLLVMIntrinicFunc(signature, emit).ok());
  ASSERT_TRUE(
      registry_->RegisterReadOnlyCFuncWithExecCtx(signature, reinterpret_cast<void*>(AlternateSumWithContext), true)
          .ok());
  ASSERT_NO_FATAL_FAILURE(CheckExecution(int32_t{4}));
  ASSERT_NO_FATAL_FAILURE(CheckExecution(int32_t{4}, true));
  ASSERT_TRUE(registry_->RegisterLLVMIntrinicFunc(signature, emit, true).ok());
  ASSERT_TRUE(registry_->RegisterLLVMIntrinicFunc(SumSignature(ValueType::kI32, true), emit, true).ok());
  ASSERT_NO_FATAL_FAILURE(CheckExecution(int32_t{3}));
  ASSERT_NO_FATAL_FAILURE(CheckExecution(int32_t{3}, true));
  ASSERT_TRUE(
      registry_->RegisterReadOnlyCFuncWithExecCtx(signature, reinterpret_cast<void*>(AlternateSumWithContext), true)
          .ok());
  ASSERT_NO_FATAL_FAILURE(CheckExecution(int32_t{4}));
  ASSERT_NO_FATAL_FAILURE(CheckExecution(int32_t{4}, true));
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

  status = RegisterWithContext(ValueType::kF64, reinterpret_cast<void*>(FractionalSumWithContext), true);
  ASSERT_FALSE(status.ok());
  EXPECT_NE(status.ToString().find("return type must remain i32"), std::string::npos);
  EXPECT_FALSE(registry_->GetFuncBySign(modern, &function).ok());
  ASSERT_NO_FATAL_FAILURE(CheckRegisteredFunction(ValueType::kI32, reinterpret_cast<void*>(SumWithContext), true));
  ASSERT_NO_FATAL_FAILURE(CheckExecution(int32_t{3}, true));

  ASSERT_TRUE(RegisterWithContext(ValueType::kI32, reinterpret_cast<void*>(AlternateSumWithContext), true).ok());
  ASSERT_NO_FATAL_FAILURE(
      CheckRegisteredFunction(ValueType::kI32, reinterpret_cast<void*>(AlternateSumWithContext), false, true));
  ASSERT_NO_FATAL_FAILURE(
      CheckRegisteredFunction(ValueType::kI32, reinterpret_cast<void*>(AlternateSumWithContext), true));
  ASSERT_NO_FATAL_FAILURE(CheckExecution(int32_t{4}));
  ASSERT_NO_FATAL_FAILURE(CheckExecution(int32_t{4}, true));
}

TEST_P(ContextFunctionRegistryTest, ModernConflictLeavesLegacySignatureAbsent) {
  ASSERT_TRUE(registry_->RegisterReadOnlyCFunc(SumSignature(ValueType::kI32), reinterpret_cast<void*>(Sum)).ok());
  auto status = RegisterWithContext(ValueType::kI32, reinterpret_cast<void*>(SumWithContext), true);
  ASSERT_FALSE(status.ok());
  EXPECT_NE(status.ToString().find("implicit execution-context requirement"), std::string::npos);
  auto legacy = SumSignature(ValueType::kUnknown, true);
  FunctionStructure function;
  EXPECT_FALSE(registry_->GetFuncBySign(legacy, &function).ok());
  ASSERT_NO_FATAL_FAILURE(CheckRegisteredFunction(ValueType::kI32, reinterpret_cast<void*>(Sum)));
  ASSERT_NO_FATAL_FAILURE(CheckExecution(int32_t{3}));
}

TEST_P(ContextFunctionRegistryTest, CompatibleOverrideUpdatesBothCallbacks) {
  ASSERT_TRUE(RegisterWithContext(ValueType::kI32, reinterpret_cast<void*>(SumWithContext)).ok());
  ASSERT_TRUE(RegisterWithContext(ValueType::kI32, reinterpret_cast<void*>(AlternateSumWithContext), true).ok());
  ASSERT_NO_FATAL_FAILURE(
      CheckRegisteredFunction(ValueType::kI32, reinterpret_cast<void*>(AlternateSumWithContext), false, true));
  ASSERT_NO_FATAL_FAILURE(
      CheckRegisteredFunction(ValueType::kI32, reinterpret_cast<void*>(AlternateSumWithContext), true));
  ASSERT_NO_FATAL_FAILURE(CheckExecution(int32_t{4}));
  ASSERT_NO_FATAL_FAILURE(CheckExecution(int32_t{4}, true));
}

TEST_P(ContextFunctionRegistryTest, RejectsExplicitAliasReturnTypeOverride) {
  ASSERT_TRUE(RegisterWithContext(ValueType::kI32, reinterpret_cast<void*>(SumWithContext)).ok());
  auto status = registry_->RegisterReadOnlyCFunc(SumSignature(ValueType::kF64, true),
                                                 reinterpret_cast<void*>(FractionalSumWithContext), true);
  ASSERT_FALSE(status.ok());
  EXPECT_NE(status.ToString().find("return type must remain i32"), std::string::npos);
  ASSERT_NO_FATAL_FAILURE(CheckExecution(int32_t{3}));
  ASSERT_NO_FATAL_FAILURE(CheckExecution(int32_t{3}, true));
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
