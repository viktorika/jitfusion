/*
 * @Author: victorika
 * @Date: 2026-05-07 16:13:43
 * @Last Modified by: victorika
 * @Last Modified time: 2026-12-11 14:25:06
 */
/*
 * End-to-end tests for ExecEngine::SaveCompiled / LoadCompiled.
 *
 * Covers the intended round-trip contract:
 *   1. Simple scalar expression.
 *   2. Expression that uses a ReadOnlyCFunc — Load must reuse the freshly
 *      supplied registry addresses, not any captured-at-save addresses.
 *   3. Expression with constant list / string payloads — exercises the
 *      relocatable-constant globals path end-to-end (SaveCompiled captures
 *      the relocatable .o, LoadCompiled links it in a fresh JIT).
 *   4. BatchCompile round-trip with multiple entry symbols / ret types.
 *   5. Negative paths: bad magic, truncated blob, LLVM version mismatch,
 *      missing function on Load side, SaveCompiled after LoadCompiled.
 */
#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
#include "batch_exec_engine.h"
#include "exec_engine.h"
#include "exec_node.h"
#include "function_registry.h"
#include "gtest/gtest.h"
#include "ir_codegen_context.h"
#include "llvm/Support/Endian.h"
#include "status.h"
#include "type.h"

using namespace jitfusion;

namespace {

int32_t LoadI32(void* data, int32_t i) { return reinterpret_cast<int32_t*>(data)[i]; }
int32_t LoadI32WithOffset(void* data, int32_t i) { return LoadI32(data, i) + 100; }
double LoadF64(void* data) { return *reinterpret_cast<double*>(data); }
int32_t ValueWithExecCtx(int32_t value, void* exec_ctx) { return exec_ctx != nullptr ? value : -1; }
void StoreI32(void* output, int32_t value) { *static_cast<int32_t*>(output) = value; }

std::unique_ptr<FunctionRegistry> MakeRegistry() {
  std::unique_ptr<FunctionRegistry> reg;
  (void)FunctionRegistryFactory::CreateFunctionRegistry(&reg);
  return reg;
}

std::unique_ptr<FunctionRegistry> MakeRegistryWithLoadI32() {
  auto reg = MakeRegistry();
  FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kI32);
  EXPECT_TRUE(reg->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadI32)).ok());
  return reg;
}

std::unique_ptr<FunctionRegistry> MakeRegistryWithStoreI32() {
  auto reg = MakeRegistry();
  FunctionSignature sign("store", {ValueType::kPtr, ValueType::kI32}, ValueType::kVoid);
  EXPECT_TRUE(reg->RegisterStoreCFunc(sign, reinterpret_cast<void*>(StoreI32), 1).ok());
  return reg;
}

std::unique_ptr<ExecNode> MakeStoreI32Call() {
  std::vector<std::unique_ptr<ExecNode>> args;
  args.emplace_back(std::make_unique<OutputNode>());
  args.emplace_back(std::make_unique<ConstantValueNode>(int32_t{42}));
  return std::make_unique<FunctionNode>("store", std::move(args));
}

std::unique_ptr<FunctionRegistry> MakeRegistryWithExecCtxValue() {
  auto reg = MakeRegistry();
  FunctionSignature sign("ctx_value", {ValueType::kI32}, ValueType::kI32);
  EXPECT_TRUE(reg->RegisterReadOnlyCFuncWithExecCtx(sign, reinterpret_cast<void*>(ValueWithExecCtx)).ok());
  return reg;
}

std::unique_ptr<ExecNode> MakeExecCtxValueCall(bool explicit_ctx) {
  std::vector<std::unique_ptr<ExecNode>> args;
  args.emplace_back(std::make_unique<ConstantValueNode>(int32_t{42}));
  if (explicit_ctx) {
    args.emplace_back(std::make_unique<ExecContextNode>());
  }
  return std::make_unique<FunctionNode>("ctx_value", std::move(args));
}

std::unique_ptr<ExecNode> MakeMissingDependencyCall(FunctionRegistry& registry) {
  auto codegen = [](const FunctionSignature&, const std::vector<llvm::Type*>&, const std::vector<llvm::Value*>&,
                    IRCodeGenContext& ctx) {
    auto* type = llvm::FunctionType::get(llvm::Type::getInt32Ty(ctx.context), false);
    return ctx.builder.CreateCall(ctx.module.getOrInsertFunction("__jitfusion_test_missing_dependency", type));
  };
  EXPECT_TRUE(registry.RegisterLLVMIntrinicFunc({"missing_dependency", {}, ValueType::kI32}, codegen).ok());
  return std::make_unique<FunctionNode>("missing_dependency", std::vector<std::unique_ptr<ExecNode>>{});
}

std::unique_ptr<ExecNode> MakeConstantIf(bool condition, std::unique_ptr<ExecNode> then_node,
                                         std::unique_ptr<ExecNode> else_node) {
  std::vector<std::unique_ptr<ExecNode>> args;
  args.emplace_back(std::make_unique<ConstantValueNode>(static_cast<uint8_t>(condition)));
  args.emplace_back(std::move(then_node));
  args.emplace_back(std::move(else_node));
  return std::make_unique<IfNode>(std::move(args));
}

std::unique_ptr<ExecNode> MakeListCall(std::string name, ConstantListValueType left, ConstantListValueType right) {
  std::vector<std::unique_ptr<ExecNode>> args;
  args.emplace_back(std::make_unique<ConstantListValueNode>(std::move(left)));
  args.emplace_back(std::make_unique<ConstantListValueNode>(std::move(right)));
  return std::make_unique<FunctionNode>(std::move(name), std::move(args));
}

// Build an ExecEngine configured so that SaveCompiled is usable after
// Compile. Using this everywhere makes the opt-in nature of save
// capture explicit in every test, and catches regressions where a new
// code path forgets to set the option.
ExecEngineOption SaveCapableOption() {
  ExecEngineOption opt;
  opt.enable_save_compiled = true;
  return opt;
}

void CheckSingleLoadFailurePreservesState(bool previously_loaded) {
  auto registry = MakeRegistry();
  auto option = SaveCapableOption();
  option.dump_ir = true;
  std::unique_ptr<ExecNode> original = std::make_unique<ConstantValueNode>(std::string("original"));
  ExecEngine engine(option);
  ASSERT_TRUE(engine.Compile(original, registry).ok());
  std::string original_blob;
  ASSERT_TRUE(engine.SaveCompiled(&original_blob).ok());
  if (previously_loaded) {
    ASSERT_TRUE(engine.LoadCompiled(original_blob, registry).ok());
  }
  const std::string original_ir(engine.GetIRCode());

  auto replacement_registry = MakeRegistryWithExecCtxValue();
  auto replacement = MakeExecCtxValueCall(false);
  auto replacement_option = SaveCapableOption();
  replacement_option.fp_math_mode = FPMathMode::kFast;
  ExecEngine source(replacement_option);
  ASSERT_TRUE(source.Compile(replacement, replacement_registry).ok());
  std::string replacement_blob;
  ASSERT_TRUE(source.SaveCompiled(&replacement_blob).ok());

  for (const auto& bytes : {std::string("invalid artifact"), replacement_blob}) {
    auto status = engine.LoadCompiled(bytes, registry);
    ASSERT_FALSE(status.ok());
    EXPECT_EQ(engine.GetIRCode(), original_ir);
    RetType result;
    ASSERT_TRUE(engine.Execute(nullptr, &result).ok());
    ASSERT_TRUE(std::holds_alternative<std::string>(result));
    EXPECT_EQ(std::get<std::string>(result), "original");
    std::string saved = "unchanged";
    status = engine.SaveCompiled(&saved);
    EXPECT_EQ(status.ok(), !previously_loaded);
    EXPECT_EQ(saved, previously_loaded ? "unchanged" : original_blob);
  }

  ASSERT_TRUE(engine.LoadCompiled(replacement_blob, replacement_registry).ok());
  EXPECT_TRUE(engine.GetIRCode().empty());
  RetType result;
  ASSERT_TRUE(engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<int32_t>(result), 42);
}

void CheckBatchLoadFailurePreservesState(bool previously_loaded) {
  auto registry = MakeRegistry();
  auto option = SaveCapableOption();
  option.dump_ir = true;
  std::vector<std::unique_ptr<ExecNode>> originals;
  originals.emplace_back(std::make_unique<ConstantValueNode>(std::string("original")));
  originals.emplace_back(std::make_unique<ConstantValueNode>(2.5));
  BatchExecEngine engine(option);
  ASSERT_TRUE(engine.Compile(originals, registry).ok());
  std::string original_blob;
  ASSERT_TRUE(engine.SaveCompiled(&original_blob).ok());
  if (previously_loaded) {
    ASSERT_TRUE(engine.LoadCompiled(original_blob, registry).ok());
  }
  const std::string original_ir(engine.GetIRCode());

  auto replacement_registry = MakeRegistryWithExecCtxValue();
  std::vector<std::unique_ptr<ExecNode>> replacements;
  replacements.emplace_back(MakeExecCtxValueCall(false));
  auto replacement_option = SaveCapableOption();
  replacement_option.fp_math_mode = FPMathMode::kFast;
  BatchExecEngine source(replacement_option);
  ASSERT_TRUE(source.Compile(replacements, replacement_registry).ok());
  std::string replacement_blob;
  ASSERT_TRUE(source.SaveCompiled(&replacement_blob).ok());

  for (const auto& bytes : {std::string("invalid artifact"), replacement_blob}) {
    auto status = engine.LoadCompiled(bytes, registry);
    ASSERT_FALSE(status.ok());
    ASSERT_EQ(engine.GetFunctionCount(), 2U);
    EXPECT_EQ(engine.GetReturnType(0), ValueType::kString);
    EXPECT_EQ(engine.GetReturnType(1), ValueType::kF64);
    EXPECT_EQ(engine.GetIRCode(), original_ir);
    std::vector<RetType> results;
    ASSERT_TRUE(engine.ExecuteAll(nullptr, &results).ok());
    ASSERT_EQ(results.size(), 2U);
    ASSERT_TRUE(std::holds_alternative<std::string>(results[0]));
    EXPECT_EQ(std::get<std::string>(results[0]), "original");
    EXPECT_DOUBLE_EQ(std::get<double>(results[1]), 2.5);
    std::string saved = "unchanged";
    status = engine.SaveCompiled(&saved);
    EXPECT_EQ(status.ok(), !previously_loaded);
    EXPECT_EQ(saved, previously_loaded ? "unchanged" : original_blob);
  }

  ASSERT_TRUE(engine.LoadCompiled(replacement_blob, replacement_registry).ok());
  ASSERT_EQ(engine.GetFunctionCount(), 1U);
  EXPECT_EQ(engine.GetReturnType(0), ValueType::kI32);
  EXPECT_TRUE(engine.GetIRCode().empty());
  RetType result;
  ASSERT_TRUE(engine.ExecuteAt(0, nullptr, &result).ok());
  EXPECT_EQ(std::get<int32_t>(result), 42);
}

}  // namespace

// ---------------------------------------------------------------------------
// Scenario 1: trivial scalar constant — no functions, no payloads.
// Purpose: confirm the wire format is well-formed for the smallest case
// and that LoadCompiled produces an engine that behaves identically.
// ---------------------------------------------------------------------------
TEST(SaveLoadTest, ScalarConstantRoundTrip) {
  auto reg = MakeRegistry();
  auto node = std::unique_ptr<ExecNode>(new ConstantValueNode(static_cast<int32_t>(42)));

  ExecEngine src(SaveCapableOption());
  ASSERT_TRUE(src.Compile(node, reg).ok());

  std::string blob;
  ASSERT_TRUE(src.SaveCompiled(&blob).ok()) << "SaveCompiled failed";
  EXPECT_GT(blob.size(), 32u) << "Artifact should be at least header + object bytes";

  // Load into a completely separate engine + registry to prove no hidden
  // state leaks from the source engine.
  auto reg2 = MakeRegistry();
  ExecEngine dst;
  ASSERT_TRUE(dst.LoadCompiled(blob, reg2).ok()) << "LoadCompiled failed";

  ExecContext context(4096);
  for (ExecEngine* engine : {&src, &dst}) {
    RetType r;
    ASSERT_TRUE(engine->Execute(nullptr, &r).ok());
    EXPECT_EQ(std::get<int32_t>(r), 42);
    ASSERT_TRUE(engine->Execute(context, nullptr, &r).ok());
    EXPECT_EQ(std::get<int32_t>(r), 42);
  }
}

TEST(SaveLoadTest, VoidOutputRoundTrip) {
  auto registry = MakeRegistryWithStoreI32();
  auto node = MakeStoreI32Call();
  ExecEngine source(SaveCapableOption());
  ASSERT_TRUE(source.Compile(node, registry).ok());
  std::string blob;
  ASSERT_TRUE(source.SaveCompiled(&blob).ok());
  auto load_registry = MakeRegistryWithStoreI32();
  ExecEngine loaded;
  ASSERT_TRUE(loaded.LoadCompiled(blob, load_registry).ok());

  ExecContext context(4096);
  for (ExecEngine* engine : {&source, &loaded}) {
    int32_t output = 0;
    ASSERT_TRUE(engine->Execute(nullptr, &output).ok());
    EXPECT_EQ(output, 42);
    output = 0;
    ASSERT_TRUE(engine->Execute(context, nullptr, &output).ok());
    EXPECT_EQ(output, 42);
  }
}

TEST(SaveLoadTest, SaveReplacesOutputOnRepeatedCalls) {
  auto registry = MakeRegistry();
  std::unique_ptr<ExecNode> node = std::make_unique<ConstantValueNode>(int32_t{42});
  ExecEngine engine(SaveCapableOption());
  ASSERT_TRUE(engine.Compile(node, registry).ok());
  std::string bytes = "previous contents";
  ASSERT_TRUE(engine.SaveCompiled(&bytes).ok());
  const std::string first = bytes;
  ASSERT_TRUE(engine.SaveCompiled(&bytes).ok());
  EXPECT_EQ(bytes, first);
  ExecEngine loaded;
  ASSERT_TRUE(loaded.LoadCompiled(bytes, registry).ok());
  RetType result;
  ASSERT_TRUE(loaded.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<int32_t>(result), 42);
}

TEST(SaveLoadTest, BatchSaveReplacesOutputOnRepeatedCalls) {
  auto registry = MakeRegistry();
  std::vector<std::unique_ptr<ExecNode>> nodes;
  nodes.emplace_back(std::make_unique<ConstantValueNode>(int32_t{42}));
  nodes.emplace_back(std::make_unique<ConstantValueNode>(2.5));
  BatchExecEngine engine(SaveCapableOption());
  ASSERT_TRUE(engine.Compile(nodes, registry).ok());
  std::string bytes = "previous contents";
  ASSERT_TRUE(engine.SaveCompiled(&bytes).ok());
  const std::string first = bytes;
  ASSERT_TRUE(engine.SaveCompiled(&bytes).ok());
  EXPECT_EQ(bytes, first);
  BatchExecEngine loaded;
  ASSERT_TRUE(loaded.LoadCompiled(bytes, registry).ok());
  std::vector<RetType> results;
  ASSERT_TRUE(loaded.ExecuteAll(nullptr, &results).ok());
  ASSERT_EQ(results.size(), 2U);
  EXPECT_EQ(std::get<int32_t>(results[0]), 42);
  EXPECT_DOUBLE_EQ(std::get<double>(results[1]), 2.5);
}

TEST(SaveLoadTest, FailedLoadPreservesCompilation) { CheckSingleLoadFailurePreservesState(false); }

TEST(SaveLoadTest, FailedLoadPreservesLoadedCode) { CheckSingleLoadFailurePreservesState(true); }

TEST(SaveLoadTest, BatchFailedLoadPreservesCompilation) { CheckBatchLoadFailurePreservesState(false); }

TEST(SaveLoadTest, BatchFailedLoadPreservesLoadedCode) { CheckBatchLoadFailurePreservesState(true); }

TEST(SaveLoadTest, BatchFailedLoadKeepsFreshEngineEmpty) {
  auto registry = MakeRegistryWithExecCtxValue();
  std::vector<std::unique_ptr<ExecNode>> nodes;
  nodes.emplace_back(MakeExecCtxValueCall(false));
  BatchExecEngine source(SaveCapableOption());
  ASSERT_TRUE(source.Compile(nodes, registry).ok());
  std::string blob;
  ASSERT_TRUE(source.SaveCompiled(&blob).ok());
  auto missing_registry = MakeRegistry();
  BatchExecEngine engine;
  ASSERT_FALSE(engine.LoadCompiled(blob, missing_registry).ok());
  EXPECT_EQ(engine.GetFunctionCount(), 0U);
  EXPECT_TRUE(engine.GetIRCode().empty());
}

// ---------------------------------------------------------------------------
// Scenario 2: expression that calls a ReadOnlyCFunc.
// Purpose: the saved .o contains an undefined reference to "load(...)";
// LoadCompiled must resolve it from the Load-side registry, not from any
// address encoded at Save time. We demonstrate this by giving the Load
// side a freshly-constructed registry pointing to a different C function.
// ---------------------------------------------------------------------------
TEST(SaveLoadTest, ReadOnlyCFuncResolvesOnLoadSideRegistry) {
  auto reg_save = MakeRegistryWithLoadI32();

  auto arg = std::unique_ptr<ExecNode>(new EntryArgumentNode);
  auto idx = std::unique_ptr<ExecNode>(new ConstantValueNode(static_cast<int32_t>(2)));
  std::vector<std::unique_ptr<ExecNode>> args;
  args.emplace_back(std::move(arg));
  args.emplace_back(std::move(idx));
  auto call = std::unique_ptr<ExecNode>(new FunctionNode("load", std::move(args)));

  ExecEngine src(SaveCapableOption());
  ASSERT_TRUE(src.Compile(call, reg_save).ok());

  std::string blob;
  ASSERT_TRUE(src.SaveCompiled(&blob).ok());

  auto reg_load = MakeRegistryWithLoadI32();  // distinct registry instance
  FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kI32);
  ASSERT_TRUE(reg_load->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadI32WithOffset), true).ok());
  ExecEngine dst;
  ASSERT_TRUE(dst.LoadCompiled(blob, reg_load).ok());

  std::vector<int32_t> input = {10, 20, 30, 40};
  RetType r;
  ASSERT_TRUE(dst.Execute(input.data(), &r).ok());
  EXPECT_EQ(std::get<int32_t>(r), 130);
}

TEST(SaveLoadTest, IntrinsicOverrideDoesNotResolveOldCSymbolOnLoad) {
  auto registry = MakeRegistryWithExecCtxValue();
  auto node = MakeExecCtxValueCall(true);
  ExecEngine source(SaveCapableOption());
  ASSERT_TRUE(source.Compile(node, registry).ok());
  std::string blob;
  ASSERT_TRUE(source.SaveCompiled(&blob).ok());

  const FunctionSignature physical_signature("ctx_value", {ValueType::kI32, ValueType::kPtr}, ValueType::kI32);
  auto emit = [](const auto&, const auto&, const auto&, IRCodeGenContext& ctx) -> llvm::Value* {
    return ctx.builder.getInt32(7);
  };
  ASSERT_TRUE(registry->RegisterLLVMIntrinicFunc(physical_signature, emit, true).ok());
  ExecEngine loaded;
  EXPECT_FALSE(loaded.LoadCompiled(blob, registry).ok());
  ASSERT_TRUE(loaded.Compile(node, registry).ok());
  RetType result;
  ASSERT_TRUE(loaded.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<int32_t>(result), 7);

  ASSERT_TRUE(
      registry->RegisterReadOnlyCFunc(physical_signature, reinterpret_cast<void*>(ValueWithExecCtx), true).ok());
  ASSERT_TRUE(loaded.LoadCompiled(blob, registry).ok());
  ASSERT_TRUE(loaded.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<int32_t>(result), 42);
}

TEST(SaveLoadTest, ImplicitExecContextRoundTrip) {
  auto reg = MakeRegistryWithExecCtxValue();
  auto node = MakeExecCtxValueCall(false);
  ExecEngine src(SaveCapableOption());
  ASSERT_TRUE(src.Compile(node, reg).ok());
  reg.reset();
  RetType result;
  ASSERT_TRUE(src.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<int32_t>(result), 42);

  std::string blob;
  ASSERT_TRUE(src.SaveCompiled(&blob).ok());
  auto reg_load = MakeRegistryWithExecCtxValue();
  ExecEngine dst;
  ASSERT_TRUE(dst.LoadCompiled(blob, reg_load).ok());
  reg_load.reset();
  ASSERT_TRUE(dst.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<int32_t>(result), 42);
}

TEST(SaveLoadTest, LegacyExecContextRoundTrip) {
  auto reg = MakeRegistryWithExecCtxValue();
  auto node = MakeExecCtxValueCall(true);
  ExecEngine src(SaveCapableOption());
  ASSERT_TRUE(src.Compile(node, reg).ok());
  RetType result;
  ASSERT_TRUE(src.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<int32_t>(result), 42);

  std::string blob;
  ASSERT_TRUE(src.SaveCompiled(&blob).ok());
  auto reg_load = MakeRegistryWithExecCtxValue();
  ExecEngine dst;
  ASSERT_TRUE(dst.LoadCompiled(blob, reg_load).ok());
  ASSERT_TRUE(dst.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<int32_t>(result), 42);
}

TEST(SaveLoadTest, DeadBranchCFuncRoundTrip) {
  auto reg = MakeRegistryWithExecCtxValue();
  auto node = MakeConstantIf(true, std::make_unique<ConstantValueNode>(int32_t{7}), MakeExecCtxValueCall(false));
  auto option = SaveCapableOption();
  option.dump_ir = true;
  ExecEngine src(option);
  ASSERT_TRUE(src.Compile(node, reg).ok());
  EXPECT_EQ(src.GetIRCode().find("ctx_value("), std::string_view::npos);
  reg.reset();
  RetType result;
  ASSERT_TRUE(src.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<int32_t>(result), 7);

  std::string blob;
  ASSERT_TRUE(src.SaveCompiled(&blob).ok());
  auto reg_load = MakeRegistry();
  ExecEngine dst;
  ASSERT_TRUE(dst.LoadCompiled(blob, reg_load).ok());
  ASSERT_TRUE(dst.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<int32_t>(result), 7);
}

TEST(SaveLoadTest, CompileRecoversFromMissingCodegenDependency) {
  auto reg = MakeRegistry();
  auto node = MakeMissingDependencyCall(*reg);
  ExecEngine engine;
  auto status = engine.Compile(node, reg);
  EXPECT_FALSE(status.ok());
  reg.reset();

  auto reg_retry = MakeRegistryWithExecCtxValue();
  node = MakeExecCtxValueCall(false);
  ASSERT_TRUE(engine.Compile(node, reg_retry).ok());
  reg_retry.reset();
  RetType result;
  ASSERT_TRUE(engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<int32_t>(result), 42);
}

TEST(SaveLoadTest, FailedRecompilePreservesCompilation) {
  auto reg = MakeRegistry();
  auto replacement_reg = MakeRegistry();
  auto option = SaveCapableOption();
  option.dump_ir = true;
  ExecEngine engine(option);
  const std::unique_ptr<ExecNode> original = std::make_unique<ConstantValueNode>(2.5);
  ASSERT_TRUE(engine.Compile(original, reg).ok());
  const std::string original_ir(engine.GetIRCode());
  std::string original_blob;
  ASSERT_TRUE(engine.SaveCompiled(&original_blob).ok());

  auto replacement = MakeMissingDependencyCall(*replacement_reg);
  ASSERT_FALSE(engine.Compile(replacement, reg).ok());  // Not registered.
  const auto status = engine.Compile(replacement, replacement_reg);
  ASSERT_FALSE(status.ok());
  EXPECT_NE(status.ToString().find("Failed to lookup function"), std::string::npos) << status.ToString();

  EXPECT_EQ(engine.GetIRCode(), original_ir);
  RetType result;
  ASSERT_TRUE(engine.Execute(nullptr, &result).ok());
  ASSERT_TRUE(std::holds_alternative<double>(result));
  EXPECT_DOUBLE_EQ(std::get<double>(result), 2.5);
  std::string saved;
  ASSERT_TRUE(engine.SaveCompiled(&saved).ok());
  EXPECT_EQ(saved, original_blob);
}

TEST(SaveLoadTest, BatchFailedRecompilePreservesCompilation) {
  auto reg = MakeRegistry();
  auto option = SaveCapableOption();
  option.dump_ir = true;
  std::vector<std::unique_ptr<ExecNode>> nodes;
  nodes.emplace_back(std::make_unique<ConstantValueNode>(int32_t{7}));
  BatchExecEngine engine(option);
  ASSERT_TRUE(engine.Compile(nodes, reg).ok());
  const std::string original_ir(engine.GetIRCode());
  std::string original_blob;
  ASSERT_TRUE(engine.SaveCompiled(&original_blob).ok());

  std::vector<std::unique_ptr<ExecNode>> replacements;
  const auto check_preserved = [&] {
    ASSERT_EQ(engine.GetFunctionCount(), 1U);
    EXPECT_EQ(engine.GetReturnType(0), ValueType::kI32);
    EXPECT_EQ(engine.GetIRCode(), original_ir);
    RetType result;
    ASSERT_TRUE(engine.ExecuteAt(0, nullptr, &result).ok());
    ASSERT_TRUE(std::holds_alternative<int32_t>(result));
    EXPECT_EQ(std::get<int32_t>(result), 7);
    std::string saved;
    ASSERT_TRUE(engine.SaveCompiled(&saved).ok());
    EXPECT_EQ(saved, original_blob);
  };
  ASSERT_FALSE(engine.Compile(replacements, reg).ok());
  ASSERT_NO_FATAL_FAILURE(check_preserved());

  replacements.emplace_back(std::make_unique<ConstantValueNode>(2.5));
  replacements.emplace_back(MakeMissingDependencyCall(*reg));
  const auto status = engine.Compile(replacements, reg);
  ASSERT_FALSE(status.ok());
  EXPECT_NE(status.ToString().find("Failed to lookup function"), std::string::npos) << status.ToString();
  ASSERT_NO_FATAL_FAILURE(check_preserved());

  replacements.pop_back();
  ASSERT_TRUE(engine.Compile(replacements, reg).ok());
  ASSERT_EQ(engine.GetFunctionCount(), 1U);
  EXPECT_EQ(engine.GetReturnType(0), ValueType::kF64);
  RetType result;
  ASSERT_TRUE(engine.ExecuteAt(0, nullptr, &result).ok());
  ASSERT_TRUE(std::holds_alternative<double>(result));
  EXPECT_DOUBLE_EQ(std::get<double>(result), 2.5);
}

TEST(SaveLoadTest, GroupIndex64BitIDsRoundTrip) {
  auto reg = MakeRegistry();
  for (bool string_keys : {false, true}) {
    SCOPED_TRACE(string_keys);
    std::vector<std::unique_ptr<ExecNode>> args;
    if (string_keys) {
      args.emplace_back(std::make_unique<ConstantListValueNode>(std::vector<std::string>{"a", "b", "a"}));
    } else {
      args.emplace_back(std::make_unique<ConstantListValueNode>(std::vector<int32_t>{10, 20, 10}));
    }
    std::unique_ptr<ExecNode> node = std::make_unique<FunctionNode>("GroupIndex", std::move(args));
    ExecEngine source(SaveCapableOption());
    auto status = source.Compile(node, reg);
    ASSERT_TRUE(status.ok()) << status.ToString();
    std::string blob;
    ASSERT_TRUE(source.SaveCompiled(&blob).ok());
    ExecEngine loaded;
    status = loaded.LoadCompiled(blob, reg);
    ASSERT_TRUE(status.ok()) << status.ToString();
    for (ExecEngine* current : {&source, &loaded}) {
      RetType result;
      status = current->Execute(nullptr, &result);
      ASSERT_TRUE(status.ok()) << status.ToString();
      EXPECT_EQ(std::get<std::vector<uint64_t>>(result), (std::vector<uint64_t>{0, 1, 0}));
    }
  }
}

TEST(SaveLoadTest, GroupSumSugarRoundTrip) {
  auto reg = MakeRegistry();
  auto node = MakeListCall("GroupSum", std::vector<int64_t>{10, 20, 30}, std::vector<uint64_t>{0, 1, 0});
  ExecEngine src(SaveCapableOption());
  ASSERT_TRUE(src.Compile(node, reg).ok());
  RetType result;
  ASSERT_TRUE(src.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<std::vector<int64_t>>(result), (std::vector<int64_t>{40, 20}));

  std::string blob;
  ASSERT_TRUE(src.SaveCompiled(&blob).ok());
  auto reg_load = MakeRegistry();
  ExecEngine dst;
  ASSERT_TRUE(dst.LoadCompiled(blob, reg_load).ok());
  ASSERT_TRUE(dst.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<std::vector<int64_t>>(result), (std::vector<int64_t>{40, 20}));
}

TEST(SaveLoadTest, FilterByBitmapInternalHelpersRoundTrip) {
  auto registry = MakeRegistry();
  for (int form : {0, 1, 2}) {
    SCOPED_TRACE(form);
    std::vector<std::unique_ptr<ExecNode>> args;
    args.emplace_back(std::make_unique<ConstantListValueNode>(std::vector<int32_t>{10, 20, 30}));
    args.emplace_back(std::make_unique<ConstantListValueNode>(std::vector<uint8_t>{5}));
    if (form != 0) {
      args.emplace_back(std::make_unique<ConstantValueNode>(uint64_t{form == 1 ? 2U : 0U}));
    }
    std::unique_ptr<ExecNode> node = std::make_unique<FunctionNode>("FilterByBitmap", std::move(args));
    ExecEngine source(SaveCapableOption());
    auto status = source.Compile(node, registry);
    ASSERT_TRUE(status.ok()) << status.ToString();
    std::string blob;
    ASSERT_TRUE(source.SaveCompiled(&blob).ok());
    auto load_registry = MakeRegistry();
    const auto wrong_count = +[](U8ListStruct) { return uint64_t{0}; };
    ASSERT_TRUE(load_registry
                    ->RegisterReadOnlyCFunc({"CountBits", {ValueType::kU8List}, ValueType::kU64},
                                            reinterpret_cast<void*>(wrong_count), true)
                    .ok());
    ExecEngine loaded;
    status = loaded.LoadCompiled(blob, load_registry);
    ASSERT_TRUE(status.ok()) << status.ToString();
    for (ExecEngine* engine : {&source, &loaded}) {
      RetType result;
      status = engine->Execute(nullptr, &result);
      ASSERT_TRUE(status.ok()) << status.ToString();
      const std::vector<int32_t> expected = form == 2 ? std::vector<int32_t>{} : std::vector<int32_t>{10, 30};
      EXPECT_EQ(std::get<std::vector<int32_t>>(result), expected);
    }
  }
}

TEST(SaveLoadTest, LookupIndexInternalHelpersRoundTrip) {
  auto reg = MakeRegistry();
  auto node = MakeListCall("ListLookupIndex", std::vector<int32_t>{10, 20, 30}, std::vector<int32_t>{30, 10});
  const std::vector<uint64_t> expected{1, std::numeric_limits<uint64_t>::max(), 0};
  ExecEngine src(SaveCapableOption());
  ASSERT_TRUE(src.Compile(node, reg).ok());
  RetType result;
  ASSERT_TRUE(src.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<std::vector<uint64_t>>(result), expected);

  std::string blob;
  ASSERT_TRUE(src.SaveCompiled(&blob).ok());
  auto reg_load = MakeRegistry();
  ExecEngine dst;
  ASSERT_TRUE(dst.LoadCompiled(blob, reg_load).ok());
  ASSERT_TRUE(dst.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<std::vector<uint64_t>>(result), expected);
}

TEST(SaveLoadTest, Compact64BitPositionsRoundTrip) {
  const uint64_t miss = std::numeric_limits<uint64_t>::max();
  const std::vector<uint64_t> raw = {uint64_t{1} << 32, miss, std::numeric_limits<uint32_t>::max(), uint64_t{1} << 63};
  auto reg = MakeRegistry();
  for (const std::string name : {"ListCompactPositions", "ListCompactIndex"}) {
    SCOPED_TRACE(name);
    std::vector<std::unique_ptr<ExecNode>> args;
    args.emplace_back(std::make_unique<ConstantListValueNode>(raw));
    std::unique_ptr<ExecNode> node = std::make_unique<FunctionNode>(name, std::move(args));
    ExecEngine source(SaveCapableOption());
    auto status = source.Compile(node, reg);
    ASSERT_TRUE(status.ok()) << status.ToString();
    std::string blob;
    ASSERT_TRUE(source.SaveCompiled(&blob).ok());
    ExecEngine loaded;
    auto load_reg = MakeRegistry();
    status = loaded.LoadCompiled(blob, load_reg);
    ASSERT_TRUE(status.ok()) << status.ToString();
    const std::vector<uint64_t> expected =
        name == "ListCompactPositions" ? std::vector<uint64_t>{0, 2, 3} : std::vector<uint64_t>{raw[0], raw[2], raw[3]};
    for (ExecEngine* current : {&source, &loaded}) {
      RetType result;
      status = current->Execute(nullptr, &result);
      ASSERT_TRUE(status.ok()) << status.ToString();
      EXPECT_EQ(std::get<std::vector<uint64_t>>(result), expected);
    }
  }
}

TEST(SaveLoadTest, Gather64BitPositionsRoundTrip) {
  auto reg = MakeRegistry();
  std::vector<std::unique_ptr<ExecNode>> args;
  args.emplace_back(std::make_unique<ConstantListValueNode>(std::vector<int32_t>{10, 20}));
  args.emplace_back(std::make_unique<ConstantListValueNode>(
      std::vector<uint64_t>{1, uint64_t{1} << 32, uint64_t{1} << 63, std::numeric_limits<uint64_t>::max()}));
  args.emplace_back(std::make_unique<ConstantValueNode>(int32_t{-1}));
  std::unique_ptr<ExecNode> node = std::make_unique<FunctionNode>("ListGather", std::move(args));
  ExecEngine source(SaveCapableOption());
  auto status = source.Compile(node, reg);
  ASSERT_TRUE(status.ok()) << status.ToString();
  std::string blob;
  ASSERT_TRUE(source.SaveCompiled(&blob).ok());
  ExecEngine loaded;
  auto load_reg = MakeRegistry();
  status = loaded.LoadCompiled(blob, load_reg);
  ASSERT_TRUE(status.ok()) << status.ToString();
  for (ExecEngine* current : {&source, &loaded}) {
    RetType result;
    status = current->Execute(nullptr, &result);
    ASSERT_TRUE(status.ok()) << status.ToString();
    EXPECT_EQ(std::get<std::vector<int32_t>>(result), (std::vector<int32_t>{20, -1, -1, -1}));
  }
}

TEST(SaveLoadTest, Bucketize64BitResultRoundTrip) {
  auto reg = MakeRegistry();
  auto node = MakeListCall("Bucketize", std::vector<uint32_t>{0, 10, 20, 30}, std::vector<uint32_t>{10, 20});
  ExecEngine source(SaveCapableOption());
  auto status = source.Compile(node, reg);
  ASSERT_TRUE(status.ok()) << status.ToString();
  std::string blob;
  ASSERT_TRUE(source.SaveCompiled(&blob).ok());
  ExecEngine loaded;
  auto load_reg = MakeRegistry();
  status = loaded.LoadCompiled(blob, load_reg);
  ASSERT_TRUE(status.ok()) << status.ToString();
  for (ExecEngine* current : {&source, &loaded}) {
    RetType result;
    status = current->Execute(nullptr, &result);
    ASSERT_TRUE(status.ok()) << status.ToString();
    EXPECT_EQ(std::get<std::vector<uint64_t>>(result), (std::vector<uint64_t>{0, 1, 2, 2}));
  }
}

TEST(SaveLoadTest, MathLibraryCallRoundTrip) {
  auto reg = MakeRegistry();
  FunctionSignature sign("load_f64", {ValueType::kPtr}, ValueType::kF64);
  ASSERT_TRUE(reg->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadF64)).ok());
  std::vector<std::unique_ptr<ExecNode>> load_args;
  load_args.emplace_back(std::make_unique<EntryArgumentNode>());
  std::vector<std::unique_ptr<ExecNode>> exp_args;
  exp_args.emplace_back(std::make_unique<FunctionNode>("load_f64", std::move(load_args)));
  std::unique_ptr<ExecNode> node = std::make_unique<FunctionNode>("exp", std::move(exp_args));
  ExecEngine src(SaveCapableOption());
  ASSERT_TRUE(src.Compile(node, reg).ok());
  double input = 1.25;
  RetType result;
  ASSERT_TRUE(src.Execute(&input, &result).ok());
  EXPECT_DOUBLE_EQ(std::get<double>(result), std::exp(input));

  std::string blob;
  ASSERT_TRUE(src.SaveCompiled(&blob).ok());
  auto reg_load = MakeRegistry();
  ASSERT_TRUE(reg_load->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadF64)).ok());
  ExecEngine dst;
  ASSERT_TRUE(dst.LoadCompiled(blob, reg_load).ok());
  ASSERT_TRUE(dst.Execute(&input, &result).ok());
  EXPECT_DOUBLE_EQ(std::get<double>(result), std::exp(input));
}

// ---------------------------------------------------------------------------
// Scenario 3: constant list + string payloads.
// Purpose: this is the exact path that required the "relocatable globals"
// refactor. If the codegen ever regresses to inttoptr-based payloads, the
// .o file would embed process-local addresses and LoadCompiled would
// either crash or produce garbage. Running SaveCompiled + LoadCompiled in
// the same process still exercises the serialization/deserialization
// logic, and — since the globals are baked into the .o — proves they
// travel with the artifact rather than being resolved from live memory.
// ---------------------------------------------------------------------------
TEST(SaveLoadTest, ConstantStringAndListRoundTrip) {
  // String literal.
  {
    auto reg = MakeRegistry();
    auto node = std::unique_ptr<ExecNode>(new ConstantValueNode(std::string("jitfusion")));
    ExecEngine src(SaveCapableOption());
    ASSERT_TRUE(src.Compile(node, reg).ok());
    std::string blob;
    ASSERT_TRUE(src.SaveCompiled(&blob).ok());

    ExecEngine dst;
    auto reg2 = MakeRegistry();
    ASSERT_TRUE(dst.LoadCompiled(blob, reg2).ok());
    RetType r;
    ASSERT_TRUE(dst.Execute(nullptr, &r).ok());
    EXPECT_EQ(std::get<std::string>(r), "jitfusion");
  }
  // Numeric list (exercises EmitTypedArrayGlobal).
  {
    auto reg = MakeRegistry();
    std::vector<int32_t> data = {7, 8, 9, 10, 11, 12};
    auto node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
    ExecEngine src(SaveCapableOption());
    ASSERT_TRUE(src.Compile(node, reg).ok());
    std::string blob;
    ASSERT_TRUE(src.SaveCompiled(&blob).ok());

    ExecEngine dst;
    auto reg2 = MakeRegistry();
    ASSERT_TRUE(dst.LoadCompiled(blob, reg2).ok());
    RetType r;
    ASSERT_TRUE(dst.Execute(nullptr, &r).ok());
    EXPECT_EQ(std::get<std::vector<int32_t>>(r), data);
  }
  // String list (exercises the two-level global path).
  {
    auto reg = MakeRegistry();
    std::vector<std::string> data = {"alpha", "beta", "", "gamma"};
    auto node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
    ExecEngine src(SaveCapableOption());
    ASSERT_TRUE(src.Compile(node, reg).ok());
    std::string blob;
    ASSERT_TRUE(src.SaveCompiled(&blob).ok());

    ExecEngine dst;
    auto reg2 = MakeRegistry();
    ASSERT_TRUE(dst.LoadCompiled(blob, reg2).ok());
    RetType r;
    ASSERT_TRUE(dst.Execute(nullptr, &r).ok());
    EXPECT_EQ(std::get<std::vector<std::string>>(r), data);
  }
}

// ---------------------------------------------------------------------------
// Scenario 4: BatchCompile round-trip.
// Purpose: exercises the multi-symbol + per-entry ret_type path through
// the format. We deliberately mix return types so a missing per-entry
// ret_type would surface as a type-mismatched Execute.
// ---------------------------------------------------------------------------
TEST(SaveLoadTest, BatchCompileRoundTrip) {
  auto reg = MakeRegistry();
  std::vector<std::unique_ptr<ExecNode>> nodes;
  nodes.emplace_back(new ConstantValueNode(static_cast<int32_t>(111)));
  nodes.emplace_back(new ConstantValueNode(2.5));
  nodes.emplace_back(new ConstantValueNode(std::string("batched")));

  BatchExecEngine src(SaveCapableOption());
  ASSERT_TRUE(src.Compile(nodes, reg).ok());
  ASSERT_EQ(src.GetFunctionCount(), 3U);

  std::string blob;
  ASSERT_TRUE(src.SaveCompiled(&blob).ok());

  BatchExecEngine dst;
  auto reg2 = MakeRegistry();
  ASSERT_TRUE(dst.LoadCompiled(blob, reg2).ok());
  ASSERT_EQ(dst.GetFunctionCount(), 3U);
  EXPECT_EQ(dst.GetReturnType(0), ValueType::kI32);
  EXPECT_EQ(dst.GetReturnType(1), ValueType::kF64);
  EXPECT_EQ(dst.GetReturnType(2), ValueType::kString);

  RetType r;
  ASSERT_TRUE(dst.ExecuteAt(0, nullptr, &r).ok());
  EXPECT_EQ(std::get<int32_t>(r), 111);
  ASSERT_TRUE(dst.ExecuteAt(1, nullptr, &r).ok());
  EXPECT_DOUBLE_EQ(std::get<double>(r), 2.5);
  ASSERT_TRUE(dst.ExecuteAt(2, nullptr, &r).ok());
  EXPECT_EQ(std::get<std::string>(r), "batched");

  ExecContext context(4096);
  for (BatchExecEngine* engine : {&src, &dst}) {
    std::vector<RetType> results;
    ASSERT_TRUE(engine->ExecuteAll(context, nullptr, &results).ok());
    ASSERT_EQ(results.size(), 3U);
    EXPECT_EQ(std::get<int32_t>(results[0]), 111);
    EXPECT_DOUBLE_EQ(std::get<double>(results[1]), 2.5);
    EXPECT_EQ(std::get<std::string>(results[2]), "batched");
  }
}

TEST(SaveLoadTest, BatchVoidOutputRoundTrip) {
  auto registry = MakeRegistryWithStoreI32();
  std::vector<std::unique_ptr<ExecNode>> nodes;
  nodes.emplace_back(MakeStoreI32Call());
  BatchExecEngine source(SaveCapableOption());
  ASSERT_TRUE(source.Compile(nodes, registry).ok());
  std::string blob;
  ASSERT_TRUE(source.SaveCompiled(&blob).ok());
  auto load_registry = MakeRegistryWithStoreI32();
  BatchExecEngine loaded;
  ASSERT_TRUE(loaded.LoadCompiled(blob, load_registry).ok());

  ExecContext context(4096);
  for (BatchExecEngine* engine : {&source, &loaded}) {
    int32_t output = 0;
    ASSERT_TRUE(engine->ExecuteAt(0, nullptr, &output).ok());
    EXPECT_EQ(output, 42);
    output = 0;
    ASSERT_TRUE(engine->ExecuteAt(0, context, nullptr, &output).ok());
    EXPECT_EQ(output, 42);
  }
}

TEST(SaveLoadTest, BatchFunctionDependenciesRoundTrip) {
  auto reg = MakeRegistryWithExecCtxValue();
  std::vector<std::unique_ptr<ExecNode>> nodes;
  nodes.emplace_back(MakeExecCtxValueCall(false));
  nodes.emplace_back(MakeListCall("GroupSum", std::vector<int64_t>{10, 20, 30}, std::vector<uint64_t>{0, 1, 0}));
  BatchExecEngine src(SaveCapableOption());
  ASSERT_TRUE(src.Compile(nodes, reg).ok());
  std::vector<RetType> results;
  ASSERT_TRUE(src.ExecuteAll(nullptr, &results).ok());
  ASSERT_EQ(results.size(), 2U);
  EXPECT_EQ(std::get<int32_t>(results[0]), 42);
  EXPECT_EQ(std::get<std::vector<int64_t>>(results[1]), (std::vector<int64_t>{40, 20}));

  std::string blob;
  ASSERT_TRUE(src.SaveCompiled(&blob).ok());
  auto reg_load = MakeRegistryWithExecCtxValue();
  BatchExecEngine dst;
  ASSERT_TRUE(dst.LoadCompiled(blob, reg_load).ok());
  ASSERT_TRUE(dst.ExecuteAll(nullptr, &results).ok());
  ASSERT_EQ(results.size(), 2U);
  EXPECT_EQ(std::get<int32_t>(results[0]), 42);
  EXPECT_EQ(std::get<std::vector<int64_t>>(results[1]), (std::vector<int64_t>{40, 20}));
}

TEST(SaveLoadTest, BatchDeadAndLiveCFuncRoundTrip) {
  auto reg = MakeRegistryWithExecCtxValue();
  std::vector<std::unique_ptr<ExecNode>> nodes;
  nodes.emplace_back(
      MakeConstantIf(false, MakeExecCtxValueCall(false), std::make_unique<ConstantValueNode>(int32_t{7})));
  nodes.emplace_back(MakeExecCtxValueCall(false));
  BatchExecEngine src(SaveCapableOption());
  ASSERT_TRUE(src.Compile(nodes, reg).ok());
  reg.reset();
  std::vector<RetType> results;
  ASSERT_TRUE(src.ExecuteAll(nullptr, &results).ok());
  ASSERT_EQ(results.size(), 2U);
  EXPECT_EQ(std::get<int32_t>(results[0]), 7);
  EXPECT_EQ(std::get<int32_t>(results[1]), 42);

  std::string blob;
  ASSERT_TRUE(src.SaveCompiled(&blob).ok());
  auto reg_load = MakeRegistryWithExecCtxValue();
  BatchExecEngine dst;
  ASSERT_TRUE(dst.LoadCompiled(blob, reg_load).ok());
  reg_load.reset();
  ASSERT_TRUE(dst.ExecuteAll(nullptr, &results).ok());
  ASSERT_EQ(results.size(), 2U);
  EXPECT_EQ(std::get<int32_t>(results[0]), 7);
  EXPECT_EQ(std::get<int32_t>(results[1]), 42);
}

// ---------------------------------------------------------------------------
// Scenario 5a: SaveCompiled before Compile is an error (nothing to save).
// ---------------------------------------------------------------------------
TEST(SaveLoadTest, SaveBeforeCompileFails) {
  ExecEngine engine;
  std::string blob = "unchanged";
  auto st = engine.SaveCompiled(&blob);
  EXPECT_FALSE(st.ok()) << st.ToString();
  EXPECT_EQ(blob, "unchanged");
  EXPECT_FALSE(engine.SaveCompiled(nullptr).ok());
}

TEST(SaveLoadTest, BatchSaveBeforeCompilePreservesOutput) {
  BatchExecEngine engine;
  std::string blob = "unchanged";
  EXPECT_FALSE(engine.SaveCompiled(&blob).ok());
  EXPECT_EQ(blob, "unchanged");
  EXPECT_FALSE(engine.SaveCompiled(nullptr).ok());
}

// ---------------------------------------------------------------------------
// Scenario 5a': Compile ran, but enable_save_compiled was left at its
// default (false) — SaveCompiled must fail with a message that points at
// the opt-in, not just "nothing to save". We verify the message mentions
// the option name so users can fix their setup without reading source.
// ---------------------------------------------------------------------------
TEST(SaveLoadTest, SaveWithoutOptInFails) {
  auto reg = MakeRegistry();
  auto node = std::unique_ptr<ExecNode>(new ConstantValueNode(static_cast<int32_t>(1)));
  ExecEngine engine;  // default option: enable_save_compiled=false
  ASSERT_TRUE(engine.Compile(node, reg).ok());

  std::string blob = "unchanged";
  auto st = engine.SaveCompiled(&blob);
  ASSERT_FALSE(st.ok());
  EXPECT_EQ(blob, "unchanged");
  // Spot-check that the error message is actionable. We don't pin the
  // exact wording, just the identifier of the option the user needs to
  // flip — that's what makes the message useful.
  EXPECT_NE(st.ToString().find("enable_save_compiled"), std::string::npos)
      << "Error should reference enable_save_compiled. Actual: " << st.ToString();
}

// ---------------------------------------------------------------------------
// Scenario 5b: Re-save after Load is rejected (we deliberately do not
// keep the loaded bytes around — documented in the header).
// ---------------------------------------------------------------------------
TEST(SaveLoadTest, ResaveAfterLoadFails) {
  auto reg = MakeRegistry();
  auto node = std::unique_ptr<ExecNode>(new ConstantValueNode(static_cast<int32_t>(1)));
  ExecEngine src(SaveCapableOption());
  ASSERT_TRUE(src.Compile(node, reg).ok());
  std::string blob;
  ASSERT_TRUE(src.SaveCompiled(&blob).ok());

  // Note: dst intentionally does NOT enable_save_compiled — LoadCompiled
  // shouldn't care about that option, and we want to verify the re-save
  // block still kicks in. Flipping the option on the load side would not
  // change the outcome because LoadCompiled deliberately leaves
  // compiled_object_bytes_ empty.
  ExecEngine dst;
  ASSERT_TRUE(dst.LoadCompiled(blob, reg).ok());

  std::string blob2;
  auto st = dst.SaveCompiled(&blob2);
  EXPECT_FALSE(st.ok()) << "Re-save after load should be rejected; got: " << st.ToString();
}

// ---------------------------------------------------------------------------
// Scenario 5c: corrupted / foreign input is rejected cleanly
// (no crash, meaningful error message).
// ---------------------------------------------------------------------------
TEST(SaveLoadTest, LoadRejectsGarbage) {
  auto reg = MakeRegistry();
  ExecEngine dst;

  // Completely empty
  EXPECT_FALSE(dst.LoadCompiled("", reg).ok());
  // Too short to contain even the magic
  EXPECT_FALSE(dst.LoadCompiled("JF", reg).ok());
  // Wrong magic
  EXPECT_FALSE(dst.LoadCompiled("ZZZZZZZZZZZZZZZZ", reg).ok());
}

TEST(SaveLoadTest, LoadRejectsTruncatedBlob) {
  auto reg = MakeRegistry();
  auto node = std::unique_ptr<ExecNode>(new ConstantValueNode(static_cast<int32_t>(1)));
  ExecEngine src(SaveCapableOption());
  ASSERT_TRUE(src.Compile(node, reg).ok());
  std::string blob;
  ASSERT_TRUE(src.SaveCompiled(&blob).ok());

  // Drop the footer and some of the object bytes. The parser should
  // surface a truncation error on the footer read, not crash.
  std::string truncated = blob.substr(0, blob.size() - 8);
  ExecEngine dst;
  auto st = dst.LoadCompiled(truncated, reg);
  EXPECT_FALSE(st.ok()) << "Truncated blob should be rejected";
}

TEST(SaveLoadTest, BatchLoadRejectsCorruptedArtifactLengths) {
  auto registry = MakeRegistry();
  std::vector<std::unique_ptr<ExecNode>> nodes;
  nodes.emplace_back(std::make_unique<ConstantValueNode>(int32_t{7}));
  BatchExecEngine engine(SaveCapableOption());
  ASSERT_TRUE(engine.Compile(nodes, registry).ok());
  std::string blob;
  ASSERT_TRUE(engine.SaveCompiled(&blob).ok());

  // Skip magic and version, three length-prefixed strings, then mode and FP policy.
  size_t entries_offset = 8;
  for (int i = 0; i < 3; ++i) {
    ASSERT_LE(entries_offset + 4, blob.size());
    entries_offset += 4 + llvm::support::endian::read32le(blob.data() + entries_offset);
  }
  entries_offset += 2;
  const size_t object_size_offset = entries_offset + 4 + nodes.size();
  ASSERT_LE(object_size_offset + 8, blob.size());
  const size_t extensions_offset =
      object_size_offset + 8 + llvm::support::endian::read64le(blob.data() + object_size_offset);
  ASSERT_EQ(extensions_offset + 8, blob.size());  // Empty extension table and footer.

  BatchExecEngine loaded;
  std::string corrupted = blob;
  llvm::support::endian::write64le(corrupted.data() + object_size_offset, std::numeric_limits<uint64_t>::max());
  auto status = loaded.LoadCompiled(corrupted, registry);
  ASSERT_FALSE(status.ok());
  EXPECT_NE(status.ToString().find("truncated blob"), std::string::npos) << status.ToString();

  corrupted = blob;
  llvm::support::endian::write32le(corrupted.data() + entries_offset, 4096);
  status = loaded.LoadCompiled(corrupted, registry);
  ASSERT_FALSE(status.ok());
  EXPECT_NE(status.ToString().find("truncated entry table"), std::string::npos) << status.ToString();

  corrupted = blob;
  llvm::support::endian::write32le(corrupted.data() + extensions_offset, 1);
  status = loaded.LoadCompiled(corrupted, registry);
  ASSERT_FALSE(status.ok());
  EXPECT_NE(status.ToString().find("truncated extension area"), std::string::npos) << status.ToString();
  EXPECT_EQ(loaded.GetFunctionCount(), 0U);
  EXPECT_TRUE(loaded.LoadCompiled(blob, registry).ok());
}

TEST(SaveLoadTest, LoadRejectsLegacy32BitLengthABI) {
  auto reg = MakeRegistry();
  std::unique_ptr<ExecNode> node = std::make_unique<ConstantValueNode>(int32_t{1});
  ExecEngine source(SaveCapableOption());
  ASSERT_TRUE(source.Compile(node, reg).ok());
  std::string blob;
  ASSERT_TRUE(source.SaveCompiled(&blob).ok());
  ASSERT_GE(blob.size(), 8U);
  EXPECT_EQ(static_cast<uint8_t>(blob[4]), 3U);
  // The u32 little-endian format version follows the four-byte magic.
  blob[4] = 2;
  blob[5] = blob[6] = blob[7] = 0;
  ExecEngine loaded;
  const auto status = loaded.LoadCompiled(blob, reg);
  ASSERT_FALSE(status.ok());
  EXPECT_NE(status.ToString().find("format version 2"), std::string::npos) << status.ToString();
}

TEST(SaveLoadTest, LoadRejectsTamperedLLVMVersion) {
  auto reg = MakeRegistry();
  auto node = std::unique_ptr<ExecNode>(new ConstantValueNode(static_cast<int32_t>(1)));
  ExecEngine src(SaveCapableOption());
  ASSERT_TRUE(src.Compile(node, reg).ok());
  std::string blob;
  ASSERT_TRUE(src.SaveCompiled(&blob).ok());

  // The llvm version string lives right after magic(4) + format_version(4).
  // Its length prefix is at offset 8. Mutate one byte of the payload so
  // the stored version no longer matches the runtime's.
  ASSERT_GT(blob.size(), 20U);
  // offset 8..11: u32 length. offset 12: first byte of llvm version string.
  // Flip first character of the version string; will cause strict compare
  // to fail.
  blob[12] = (blob[12] == 'X' ? 'Y' : 'X');
  ExecEngine dst;
  auto st = dst.LoadCompiled(blob, reg);
  EXPECT_FALSE(st.ok()) << "Tampered LLVM version must be rejected; got: " << st.ToString();
}

// ---------------------------------------------------------------------------
// Scenario 5d: Load-side registry missing the function referenced by the
// artifact. Must fail at LoadCompiled (symbol lookup stage), not silently
// succeed and then crash on Execute.
// ---------------------------------------------------------------------------
TEST(SaveLoadTest, LoadFailsWhenRegistryMissesFunction) {
  auto reg_save = MakeRegistryWithLoadI32();
  auto arg = std::unique_ptr<ExecNode>(new EntryArgumentNode);
  auto idx = std::unique_ptr<ExecNode>(new ConstantValueNode(static_cast<int32_t>(0)));
  std::vector<std::unique_ptr<ExecNode>> args;
  args.emplace_back(std::move(arg));
  args.emplace_back(std::move(idx));
  auto call = std::unique_ptr<ExecNode>(new FunctionNode("load", std::move(args)));

  ExecEngine src(SaveCapableOption());
  ASSERT_TRUE(src.Compile(call, reg_save).ok());
  std::string blob;
  ASSERT_TRUE(src.SaveCompiled(&blob).ok());

  // Load side supplies a bare registry with no "load" function.
  auto reg_load = MakeRegistry();
  ExecEngine dst;
  auto st = dst.LoadCompiled(blob, reg_load);
  EXPECT_FALSE(st.ok()) << "Load should fail fast if a required function is missing; got: " << st.ToString();
}
