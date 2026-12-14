/*
 * @Author: victorika
 * @Date: 2026-12-08 19:18:21
 * @Last Modified by: victorika
 * @Last Modified time: 2026-12-14 12:42:34
 */
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>
#include "batch_exec_engine.h"
#include "exec_engine.h"
#include "exec_node.h"
#include "function_registry.h"
#include "gtest/gtest.h"
#include "llvm/AsmParser/Parser.h"
#include "llvm/IR/DerivedTypes.h"
#include "llvm/IR/Instructions.h"
#include "llvm/IR/LLVMContext.h"
#include "llvm/IR/Module.h"
#include "llvm/Support/Casting.h"
#include "llvm/Support/SourceMgr.h"
#include "llvm/TargetParser/Triple.h"
#include "type.h"

using namespace jitfusion;

namespace {

constexpr bool HostExtendsNarrowReturns() {
#if defined(__i386__) || defined(_M_IX86) || defined(__arm__) || defined(__thumb__) || defined(_M_ARM)
  return true;
#elif (defined(__x86_64__) && !defined(_WIN32)) || (defined(__aarch64__) && defined(__APPLE__))
  return true;
#elif defined(__linux__) && (defined(__riscv) || defined(__powerpc__) || defined(__mips__) || defined(__s390x__))
  return true;
#else
  return false;
#endif
}

template <typename T>
class CFunctionABITest : public ::testing::Test {
 public:
  static constexpr ValueType NarrowType() {
    if constexpr (sizeof(T) == 1) {
      return std::is_signed_v<T> ? ValueType::kI8 : ValueType::kU8;
    }
    return std::is_signed_v<T> ? ValueType::kI16 : ValueType::kU16;
  }

  static const char* CastName() {
    if constexpr (sizeof(T) == 1) {
      return std::is_signed_v<T> ? "CastI8" : "CastU8";
    }
    return std::is_signed_v<T> ? "CastI16" : "CastU16";
  }

  static uint32_t Load(void* input, int32_t index) { return static_cast<uint32_t*>(input)[index]; }
  static int32_t Widen(T value) { return value; }
  static T Echo(T value) { return value; }
  static T NarrowReturn(uint32_t value) { return static_cast<T>(value); }
  static int32_t Add(T lhs, T rhs) { return int32_t(lhs) + int32_t(rhs); }
  static int32_t WithContext(T value, void* ctx) { return ctx != nullptr ? int32_t(value) : 1000000; }
  static void Store(void* output, T value) { *static_cast<int32_t*>(output) = value; }

  void SetUp() override {
    ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry_).ok());
    ASSERT_TRUE(
        registry_
            ->RegisterReadOnlyCFunc(FunctionSignature("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kU32),
                                    reinterpret_cast<void*>(Load))
            .ok());
    ASSERT_TRUE(registry_
                    ->RegisterReadOnlyCFunc(FunctionSignature("widen", {NarrowType()}, ValueType::kI32),
                                            reinterpret_cast<void*>(Widen))
                    .ok());
    ASSERT_TRUE(registry_
                    ->RegisterReadOnlyCFunc(FunctionSignature("echo", {NarrowType()}, NarrowType()),
                                            reinterpret_cast<void*>(Echo))
                    .ok());
    ASSERT_TRUE(registry_
                    ->RegisterReadOnlyCFunc(FunctionSignature("narrow_return", {ValueType::kU32}, NarrowType()),
                                            reinterpret_cast<void*>(NarrowReturn))
                    .ok());
    ASSERT_TRUE(registry_
                    ->RegisterReadOnlyCFunc(FunctionSignature("add", {NarrowType(), NarrowType()}, ValueType::kI32),
                                            reinterpret_cast<void*>(Add))
                    .ok());
    ASSERT_TRUE(registry_
                    ->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("with_ctx", {NarrowType()}, ValueType::kI32),
                                                       reinterpret_cast<void*>(WithContext))
                    .ok());
    ASSERT_TRUE(registry_
                    ->RegisterStoreCFunc(FunctionSignature("store", {ValueType::kPtr, NarrowType()}, ValueType::kVoid),
                                         reinterpret_cast<void*>(Store), 1)
                    .ok());
  }

  static std::unique_ptr<ExecNode> Call(const char* name, std::unique_ptr<ExecNode> arg) {
    std::vector<std::unique_ptr<ExecNode>> args;
    args.emplace_back(std::move(arg));
    return std::make_unique<FunctionNode>(name, std::move(args));
  }

  static std::unique_ptr<ExecNode> WideInput(int32_t index = 0) {
    std::vector<std::unique_ptr<ExecNode>> args;
    args.emplace_back(std::make_unique<EntryArgumentNode>());
    args.emplace_back(std::make_unique<ConstantValueNode>(index));
    return std::make_unique<FunctionNode>("load", std::move(args));
  }

  static std::unique_ptr<ExecNode> NarrowInput(int32_t index = 0) { return Call(CastName(), WideInput(index)); }

  static std::array<uint32_t, 14> Inputs() {
    return {0, 1, 127, 128, 255, 256, 511, 32767, 32768, 65535, 65536, 131071, 0xDEADBEEF, 0xFFFFFFFF};
  }

  void CheckWideResults(ExecEngine& engine) {
    for (auto input : Inputs()) {
      SCOPED_TRACE(input);
      RetType result;
      auto status = engine.Execute(&input, &result);
      ASSERT_TRUE(status.ok()) << status.ToString();
      EXPECT_EQ(std::get<int32_t>(result), int32_t(static_cast<T>(input)));
    }
  }

  std::unique_ptr<FunctionRegistry> registry_;
};

using NarrowTypes = ::testing::Types<uint8_t, int8_t, uint16_t, int16_t>;
TYPED_TEST_SUITE(CFunctionABITest, NarrowTypes);

TYPED_TEST(CFunctionABITest, DynamicArgumentsMatchCppConversion) {
  auto node = this->Call("widen", this->NarrowInput());
  ExecEngine engine;
  auto status = engine.Compile(node, this->registry_);
  ASSERT_TRUE(status.ok()) << status.ToString();
  ASSERT_NO_FATAL_FAILURE(this->CheckWideResults(engine));
}

TYPED_TEST(CFunctionABITest, ConstantArgumentsMatchCppConversion) {
  auto node = this->Call("widen", std::make_unique<ConstantValueNode>(static_cast<TypeParam>(-1)));
  ExecEngine engine;
  ASSERT_TRUE(engine.Compile(node, this->registry_).ok());
  RetType result;
  ASSERT_TRUE(engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<int32_t>(result), int32_t(static_cast<TypeParam>(-1)));
}

TYPED_TEST(CFunctionABITest, MultipleNarrowArgumentsMatchCppConversion) {
  std::vector<std::unique_ptr<ExecNode>> args;
  args.emplace_back(this->NarrowInput(0));
  args.emplace_back(this->NarrowInput(1));
  std::unique_ptr<ExecNode> node = std::make_unique<FunctionNode>("add", std::move(args));
  ExecEngine engine;
  ASSERT_TRUE(engine.Compile(node, this->registry_).ok());
  for (auto value : this->Inputs()) {
    std::array<uint32_t, 2> input{value, value + 1};
    RetType result;
    ASSERT_TRUE(engine.Execute(input.data(), &result).ok());
    EXPECT_EQ(std::get<int32_t>(result),
              int32_t(static_cast<TypeParam>(input[0])) + int32_t(static_cast<TypeParam>(input[1])));
  }
}

TYPED_TEST(CFunctionABITest, NarrowReturnValueAndEntryPreserveType) {
  auto node = this->Call("echo", this->NarrowInput());
  ExecEngine engine;
  ASSERT_TRUE(engine.Compile(node, this->registry_).ok());
  for (auto input : this->Inputs()) {
    RetType result;
    ASSERT_TRUE(engine.Execute(&input, &result).ok());
    EXPECT_EQ(std::get<TypeParam>(result), static_cast<TypeParam>(input));
  }
}

TYPED_TEST(CFunctionABITest, NarrowReturnCanBePassedToAnotherCFunction) {
  auto node = this->Call("widen", this->Call("echo", this->NarrowInput()));
  ExecEngine engine;
  ASSERT_TRUE(engine.Compile(node, this->registry_).ok());
  ASSERT_NO_FATAL_FAILURE(this->CheckWideResults(engine));
}

TYPED_TEST(CFunctionABITest, WideInputToNarrowReturnCanBeWidened) {
  auto node = this->Call("CastI32", this->Call("narrow_return", this->WideInput()));
  ExecEngine engine;
  ASSERT_TRUE(engine.Compile(node, this->registry_).ok());
  ASSERT_NO_FATAL_FAILURE(this->CheckWideResults(engine));
}

TYPED_TEST(CFunctionABITest, OptimizedIRPreservesABIExtensionAttributes) {
  auto node = this->Call("echo", this->Call("narrow_return", this->WideInput()));
  ExecEngineOption option;
  option.dump_ir = true;
  ExecEngine engine(option);
  ASSERT_TRUE(engine.Compile(node, this->registry_).ok());

  llvm::LLVMContext context;
  llvm::SMDiagnostic error;
  const auto ir = engine.GetIRCode();
  auto module = llvm::parseAssemblyString(llvm::StringRef(ir.data(), ir.size()), error, context);
  ASSERT_NE(module, nullptr) << error.getMessage().str();
  const auto extension = std::is_signed_v<TypeParam> ? llvm::Attribute::SExt : llvm::Attribute::ZExt;
  const auto other_extension = std::is_signed_v<TypeParam> ? llvm::Attribute::ZExt : llvm::Attribute::SExt;
  const auto echo_name = FunctionSignature("echo", {this->NarrowType()}, this->NarrowType()).ToString();
  const auto return_name = FunctionSignature("narrow_return", {ValueType::kU32}, this->NarrowType()).ToString();
  auto* entry = module->getFunction("entry");
  auto* echo = module->getFunction(echo_name);
  auto* narrow_return = module->getFunction(return_name);
  ASSERT_NE(entry, nullptr);
  ASSERT_NE(echo, nullptr);
  ASSERT_NE(narrow_return, nullptr);
  EXPECT_TRUE(echo->hasParamAttribute(0, extension));
  EXPECT_FALSE(echo->hasParamAttribute(0, other_extension));
  EXPECT_FALSE(narrow_return->hasParamAttribute(0, llvm::Attribute::SExt));
  EXPECT_FALSE(narrow_return->hasParamAttribute(0, llvm::Attribute::ZExt));
  for (auto* function : {entry, echo, narrow_return}) {
    EXPECT_EQ(function->hasRetAttribute(extension), HostExtendsNarrowReturns());
    EXPECT_FALSE(function->hasRetAttribute(other_extension));
  }
  unsigned checked_calls = 0;
  for (const auto& block : *entry) {
    for (const auto& instruction : block) {
      const auto* call = llvm::dyn_cast<llvm::CallBase>(&instruction);
      if (call == nullptr || (call->getCalledFunction() != echo && call->getCalledFunction() != narrow_return)) {
        continue;
      }
      ++checked_calls;
      EXPECT_EQ(call->getAttributes().hasParamAttr(0, extension), call->getCalledFunction() == echo);
      EXPECT_FALSE(call->getAttributes().hasParamAttr(0, other_extension));
      EXPECT_EQ(call->getAttributes().hasRetAttr(extension), HostExtendsNarrowReturns());
      EXPECT_FALSE(call->getAttributes().hasRetAttr(other_extension));
    }
  }
  EXPECT_EQ(checked_calls, 2u);
}

TYPED_TEST(CFunctionABITest, ImplicitAndLegacyContextArgumentsPreserveExtension) {
  for (const bool explicit_ctx : {false, true}) {
    std::vector<std::unique_ptr<ExecNode>> args;
    args.emplace_back(this->NarrowInput());
    if (explicit_ctx) {
      args.emplace_back(std::make_unique<ExecContextNode>());
    }
    std::unique_ptr<ExecNode> node = std::make_unique<FunctionNode>("with_ctx", std::move(args));
    ExecEngine engine;
    ASSERT_TRUE(engine.Compile(node, this->registry_).ok());
    ASSERT_NO_FATAL_FAILURE(this->CheckWideResults(engine));
  }
}

TYPED_TEST(CFunctionABITest, VoidStoreCallPreservesExtension) {
  std::vector<std::unique_ptr<ExecNode>> args;
  args.emplace_back(std::make_unique<OutputNode>());
  args.emplace_back(this->NarrowInput());
  std::vector<std::unique_ptr<ExecNode>> statements;
  statements.emplace_back(std::make_unique<FunctionNode>("store", std::move(args)));
  std::unique_ptr<ExecNode> node = std::make_unique<NoOPNode>(std::move(statements));
  ExecEngine engine;
  ASSERT_TRUE(engine.Compile(node, this->registry_).ok());
  for (auto input : this->Inputs()) {
    int32_t output = 1000000;
    ASSERT_TRUE(engine.Execute(&input, static_cast<void*>(&output)).ok());
    EXPECT_EQ(output, int32_t(static_cast<TypeParam>(input)));
  }
}

TYPED_TEST(CFunctionABITest, SaveLoadPreservesExtension) {
  auto node = this->Call("widen", this->Call("echo", this->NarrowInput()));
  ExecEngineOption option;
  option.enable_save_compiled = true;
  ExecEngine engine(option);
  ASSERT_TRUE(engine.Compile(node, this->registry_).ok());
  std::string bytes;
  ASSERT_TRUE(engine.SaveCompiled(&bytes).ok());
  ExecEngine loaded;
  ASSERT_TRUE(loaded.LoadCompiled(bytes, this->registry_).ok());
  ASSERT_NO_FATAL_FAILURE(this->CheckWideResults(loaded));
}

TYPED_TEST(CFunctionABITest, BatchRootsShareDeclarationsWithMatchingExtension) {
  std::vector<std::unique_ptr<ExecNode>> nodes;
  nodes.emplace_back(this->Call("echo", this->NarrowInput()));
  nodes.emplace_back(this->Call("widen", this->Call("echo", this->NarrowInput())));
  BatchExecEngine engine;
  ASSERT_TRUE(engine.Compile(nodes, this->registry_).ok());
  for (auto input : this->Inputs()) {
    std::vector<RetType> results;
    ASSERT_TRUE(engine.ExecuteAll(&input, &results).ok());
    EXPECT_EQ(std::get<TypeParam>(results[0]), static_cast<TypeParam>(input));
    EXPECT_EQ(std::get<int32_t>(results[1]), int32_t(static_cast<TypeParam>(input)));
  }
}

uint64_t ReadListAfterFiveIntegers(uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e, I32ListStruct list,
                                   uint16_t last) {
  return a + b + c + d + e + list.len + last;
}

uint64_t ReadListAfterSevenIntegers(uint64_t a, uint64_t b, uint64_t c, uint64_t d, uint64_t e, uint64_t f, uint64_t g,
                                    I32ListStruct list, uint64_t last) {
  return a + b + c + d + e + f + g + list.len + last;
}

uint64_t ReadListAndString(double scale, uint64_t a, uint64_t b, uint64_t c, uint64_t d, I32ListStruct list,
                           StringStruct string, void* ctx) {
  return static_cast<uint64_t>(scale) + a + b + c + d + (list.len * 10) + string.len + (ctx != nullptr ? 1 : 0);
}

using CallArgs = std::vector<std::unique_ptr<ExecNode>>;

CallArgs MakeIntegerArguments(unsigned count) {
  CallArgs args;
  for (uint64_t value = 1; value <= count; ++value) {
    args.emplace_back(std::make_unique<ConstantValueNode>(value));
  }
  return args;
}

void CheckAggregateCall(const std::unique_ptr<FunctionRegistry>& registry, const FunctionSignature& callee_signature,
                        CallArgs args, uint64_t expected, unsigned aggregate_index, unsigned other_arg_index,
                        bool aarch64_needs_array = false) {
  const std::unique_ptr<ExecNode> node = std::make_unique<FunctionNode>(callee_signature.GetName(), std::move(args));
  ExecEngineOption option;
  option.dump_ir = true;
  ExecEngine engine(option);
  auto status = engine.Compile(node, registry);
  ASSERT_TRUE(status.ok()) << status.ToString();
  RetType result;
  status = engine.Execute(nullptr, &result);
  ASSERT_TRUE(status.ok()) << status.ToString();
  EXPECT_EQ(std::get<uint64_t>(result), expected);

  llvm::LLVMContext context;
  llvm::SMDiagnostic error;
  auto module = llvm::parseAssemblyString(engine.GetIRCode(), error, context);
  ASSERT_NE(module, nullptr) << error.getMessage().str();
  const llvm::Triple target(module->getTargetTriple());
  const bool sysv = target.getArch() == llvm::Triple::x86_64 && !target.isX32() &&
                    (target.isOSBinFormatELF() || target.isOSBinFormatMachO());
  const bool aarch64 = target.isAArch64(64) && (target.isOSBinFormatELF() || target.isOSBinFormatMachO());
  auto* callee = module->getFunction(callee_signature.ToString());
  ASSERT_NE(callee, nullptr);
  EXPECT_EQ(callee->hasParamAttribute(aggregate_index, llvm::Attribute::ByVal), sysv);
  auto* arg_type = callee->getFunctionType()->getParamType(aggregate_index);
  auto* pair_type = llvm::ArrayType::get(llvm::Type::getInt64Ty(context), 2);
  EXPECT_EQ(arg_type == pair_type, aarch64 && aarch64_needs_array);
  EXPECT_FALSE(callee->hasParamAttribute(other_arg_index, llvm::Attribute::ByVal));
  ASSERT_TRUE(callee->hasOneUse());
  const auto* call = llvm::dyn_cast<llvm::CallBase>(*callee->user_begin());
  ASSERT_NE(call, nullptr);
  EXPECT_EQ(call->getAttributes().hasParamAttr(aggregate_index, llvm::Attribute::ByVal), sysv);
  EXPECT_FALSE(call->getAttributes().hasParamAttr(other_arg_index, llvm::Attribute::ByVal));
}

TEST(CFunctionAggregateABITest, ListOnStackLeavesRegisterForTrailingInteger) {
  using V = ValueType;
  const FunctionSignature signature("abi_list_after_five",
                                    {V::kU64, V::kU64, V::kU64, V::kU64, V::kU64, V::kI32List, V::kU16}, V::kU64);
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  ASSERT_TRUE(registry->RegisterReadOnlyCFunc(signature, reinterpret_cast<void*>(ReadListAfterFiveIntegers)).ok());
  auto args = MakeIntegerArguments(5);
  args.emplace_back(std::make_unique<ConstantListValueNode>(std::vector<int32_t>{1, 2}));
  args.emplace_back(std::make_unique<ConstantValueNode>(uint16_t{40}));
  CheckAggregateCall(registry, signature, std::move(args), 57, 5, 6);
}

TEST(CFunctionAggregateABITest, ListAfterSevenIntegersMatchesHostABI) {
  using V = ValueType;
  auto params = std::vector<V>(7, V::kU64);
  params.insert(params.end(), {V::kI32List, V::kU64});
  const FunctionSignature signature("abi_list_after_seven", std::move(params), V::kU64);
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  ASSERT_TRUE(registry->RegisterReadOnlyCFunc(signature, reinterpret_cast<void*>(ReadListAfterSevenIntegers)).ok());
  auto args = MakeIntegerArguments(7);
  args.emplace_back(std::make_unique<ConstantListValueNode>(std::vector<int32_t>{1, 2}));
  args.emplace_back(std::make_unique<ConstantValueNode>(uint64_t{40}));
  CheckAggregateCall(registry, signature, std::move(args), 70, 7, 8, /*aarch64_needs_array=*/true);
}

TEST(CFunctionAggregateABITest, FloatingArgumentDoesNotUseIntegerRegisterAndContextStaysLast) {
  using V = ValueType;
  const std::vector<V> params{V::kF64, V::kU64, V::kU64, V::kU64, V::kU64, V::kI32List, V::kString};
  const FunctionSignature signature("abi_list_and_string", params, V::kU64);
  auto ctx_params = params;
  ctx_params.push_back(V::kPtr);
  const FunctionSignature ctx_signature(signature.GetName(), std::move(ctx_params), V::kU64);
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  ASSERT_TRUE(registry->RegisterReadOnlyCFuncWithExecCtx(signature, reinterpret_cast<void*>(ReadListAndString)).ok());
  auto args = MakeIntegerArguments(4);
  args.insert(args.begin(), std::make_unique<ConstantValueNode>(2.0));
  args.emplace_back(std::make_unique<ConstantListValueNode>(std::vector<int32_t>{1, 2, 3}));
  args.emplace_back(std::make_unique<ConstantValueNode>(std::string("test")));
  CheckAggregateCall(registry, ctx_signature, std::move(args), 47, 6, 5);
}

}  // namespace
