#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>
#include "../src/compiled_artifact.h"
#include "batch_exec_engine.h"
#include "exec_engine.h"
#include "exec_node.h"
#include "exec_options.h"
#include "function_registry.h"
#include "gtest/gtest.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/IR/Intrinsics.h"
#include "llvm/TargetParser/Host.h"
#include "llvm/TargetParser/Triple.h"

using namespace jitfusion;

namespace {

bool HostSupportsFMA() {
  const llvm::Triple triple(llvm::sys::getProcessTriple());
  return triple.isAArch64() || (triple.isX86() && llvm::sys::getHostCPUFeatures().lookup("fma"));
}

template <typename T>
class FPMathModeTest : public ::testing::Test {
 public:
  static constexpr ValueType kType = std::is_same_v<T, float> ? ValueType::kF32 : ValueType::kF64;

  void SetUp() override {
    ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry_).ok());
    ASSERT_TRUE(registry_
                    ->RegisterReadOnlyCFunc(FunctionSignature("load", {ValueType::kPtr, ValueType::kI32}, kType),
                                            reinterpret_cast<void*>(Load))
                    .ok());
  }

  static T Load(void* input, int32_t index) { return static_cast<T*>(input)[index]; }

  static std::unique_ptr<ExecNode> LoadValue(int32_t index) {
    std::vector<std::unique_ptr<ExecNode>> args;
    args.emplace_back(std::make_unique<EntryArgumentNode>());
    args.emplace_back(std::make_unique<ConstantValueNode>(index));
    return std::make_unique<FunctionNode>("load", std::move(args));
  }

  static std::unique_ptr<ExecNode> MultiplyAdd() {
    auto product = std::make_unique<BinaryOPNode>(BinaryOPType::kMul, LoadValue(0), LoadValue(1));
    return std::make_unique<BinaryOPNode>(BinaryOPType::kAdd, std::move(product), LoadValue(2));
  }

  static std::array<T, 3> FusionInputs() {
    const T delta = std::ldexp(T(1), std::is_same_v<T, float> ? -13 : -30);
    return {T(1) + delta, T(1) - delta, T(-1)};
  }

  void CheckResult(const ExecEngineOption& option, const std::unique_ptr<ExecNode>& node, void* input, T expected) {
    ExecEngine engine(option);
    auto status = engine.Compile(node, registry_);
    ASSERT_TRUE(status.ok()) << status.ToString();
    RetType result;
    status = engine.Execute(input, &result);
    ASSERT_TRUE(status.ok()) << status.ToString();
    EXPECT_EQ(std::get<T>(result), expected);
  }

  std::unique_ptr<FunctionRegistry> registry_;
};

using FloatingTypes = ::testing::Types<float, double>;
TYPED_TEST_SUITE(FPMathModeTest, FloatingTypes);

TYPED_TEST(FPMathModeTest, DefaultPreservesSeparateRounding) {
  const ExecEngineOption option;
  EXPECT_EQ(option.fp_math_mode, FPMathMode::kStrict);
  auto input = this->FusionInputs();
  ASSERT_NO_FATAL_FAILURE(this->CheckResult(option, this->MultiplyAdd(), input.data(), TypeParam(0)));
}

TYPED_TEST(FPMathModeTest, StrictPreservesSeparateRounding) {
  ExecEngineOption option;
  option.fp_math_mode = FPMathMode::kStrict;
  auto input = this->FusionInputs();
  ASSERT_NO_FATAL_FAILURE(this->CheckResult(option, this->MultiplyAdd(), input.data(), TypeParam(0)));
}

TYPED_TEST(FPMathModeTest, FastAllowsFusionOnSupportedHosts) {
  if (!HostSupportsFMA()) {
    GTEST_SKIP() << "Fusion regression requires a native AArch64 or x86 FMA target";
  }
  ExecEngineOption option;
  option.fp_math_mode = FPMathMode::kFast;
  auto input = this->FusionInputs();
  const TypeParam expected = std::fma(input[0], input[1], input[2]);
  ASSERT_NE(expected, TypeParam(0));
  ASSERT_NO_FATAL_FAILURE(this->CheckResult(option, this->MultiplyAdd(), input.data(), expected));
}

TYPED_TEST(FPMathModeTest, DivisionDoesNotUseApproximateReciprocal) {
  TypeParam input = 5;
  const TypeParam expected = TypeParam(5) / TypeParam(3);
  ASSERT_NE(expected, TypeParam(5) * (TypeParam(1) / TypeParam(3)));
  std::unique_ptr<ExecNode> node = std::make_unique<BinaryOPNode>(BinaryOPType::kDiv, this->LoadValue(0),
                                                                  std::make_unique<ConstantValueNode>(TypeParam(3)));
  for (const auto mode : {FPMathMode::kStrict, FPMathMode::kFast}) {
    SCOPED_TRACE(static_cast<int>(mode));
    ExecEngineOption option;
    option.fp_math_mode = mode;
    ASSERT_NO_FATAL_FAILURE(this->CheckResult(option, node, &input, expected));
  }
}

TYPED_TEST(FPMathModeTest, PreserveNaNInfinityAndSignedZero) {
  auto node = std::unique_ptr<ExecNode>(
      new BinaryOPNode(BinaryOPType::kMul, this->LoadValue(0), std::make_unique<ConstantValueNode>(TypeParam(0))));
  const TypeParam infinity = std::numeric_limits<TypeParam>::infinity();
  const std::array<TypeParam, 7> inputs = {TypeParam(0),
                                           TypeParam(-0.0),
                                           TypeParam(1),
                                           TypeParam(-1),
                                           infinity,
                                           -infinity,
                                           std::numeric_limits<TypeParam>::quiet_NaN()};
  for (const auto mode : {FPMathMode::kStrict, FPMathMode::kFast}) {
    SCOPED_TRACE(static_cast<int>(mode));
    ExecEngineOption option;
    option.fp_math_mode = mode;
    ExecEngine engine(option);
    auto status = engine.Compile(node, this->registry_);
    ASSERT_TRUE(status.ok()) << status.ToString();
    for (TypeParam input : inputs) {
      SCOPED_TRACE(input);
      RetType result;
      status = engine.Execute(&input, &result);
      ASSERT_TRUE(status.ok()) << status.ToString();
      const TypeParam actual = std::get<TypeParam>(result);
      if (!std::isfinite(input)) {
        EXPECT_TRUE(std::isnan(actual));
      } else {
        EXPECT_EQ(actual, TypeParam(0));
        EXPECT_EQ(std::signbit(actual), std::signbit(input));
      }
    }
  }
}

TYPED_TEST(FPMathModeTest, AdditionDoesNotReassociate) {
  const TypeParam large = std::ldexp(TypeParam(1), std::numeric_limits<TypeParam>::digits + 1);
  std::array<TypeParam, 3> input = {large, -large, TypeParam(1)};
  auto sum = std::make_unique<BinaryOPNode>(BinaryOPType::kAdd, this->LoadValue(0), this->LoadValue(1));
  auto node = std::unique_ptr<ExecNode>(new BinaryOPNode(BinaryOPType::kAdd, std::move(sum), this->LoadValue(2)));
  for (const auto mode : {FPMathMode::kStrict, FPMathMode::kFast}) {
    SCOPED_TRACE(static_cast<int>(mode));
    ExecEngineOption option;
    option.fp_math_mode = mode;
    ASSERT_NO_FATAL_FAILURE(this->CheckResult(option, node, input.data(), TypeParam(1)));
  }
}

TYPED_TEST(FPMathModeTest, ExplicitFMARemainsFused) {
  ASSERT_TRUE(this->registry_
                  ->RegisterLLVMIntrinicFunc(
                      FunctionSignature("explicit_fma", {this->kType, this->kType, this->kType}, this->kType),
                      [](const FunctionSignature&, const std::vector<llvm::Type*>& types,
                         const std::vector<llvm::Value*>& values, IRCodeGenContext& context) -> llvm::Value* {
                        auto* function =
                            llvm::Intrinsic::getDeclaration(&context.module, llvm::Intrinsic::fma, {types[0]});
                        return context.builder.CreateCall(function, values);
                      })
                  .ok());
  std::vector<std::unique_ptr<ExecNode>> args;
  for (int32_t index = 0; index < 3; ++index) {
    args.emplace_back(this->LoadValue(index));
  }
  auto node = std::unique_ptr<ExecNode>(new FunctionNode("explicit_fma", std::move(args)));
  auto input = this->FusionInputs();
  const TypeParam expected = std::fma(input[0], input[1], input[2]);
  ASSERT_NE(expected, TypeParam(0));
  for (const auto mode : {FPMathMode::kStrict, FPMathMode::kFast}) {
    SCOPED_TRACE(static_cast<int>(mode));
    ExecEngineOption option;
    option.fp_math_mode = mode;
    ASSERT_NO_FATAL_FAILURE(this->CheckResult(option, node, input.data(), expected));
  }
}

TYPED_TEST(FPMathModeTest, SavedSingleArtifactPreservesModeAndCode) {
  auto input = this->FusionInputs();
  for (const auto mode : {FPMathMode::kStrict, FPMathMode::kFast}) {
    SCOPED_TRACE(static_cast<int>(mode));
    ExecEngineOption option;
    option.fp_math_mode = mode;
    option.enable_save_compiled = true;
    ExecEngine source(option);
    auto node = this->MultiplyAdd();
    auto status = source.Compile(node, this->registry_);
    ASSERT_TRUE(status.ok()) << status.ToString();
    RetType expected;
    ASSERT_TRUE(source.Execute(input.data(), &expected).ok());
    std::string blob;
    ASSERT_TRUE(source.SaveCompiled(&blob).ok());
    ArtifactHeader header;
    std::string_view object;
    ASSERT_TRUE(DeserializeArtifact(blob, &header, &object).ok());
    EXPECT_EQ(header.fp_math_mode, mode);

    option.fp_math_mode = mode == FPMathMode::kStrict ? FPMathMode::kFast : FPMathMode::kStrict;
    ExecEngine loaded(option);
    status = loaded.LoadCompiled(blob, this->registry_);
    ASSERT_TRUE(status.ok()) << status.ToString();
    EXPECT_TRUE(loaded.GetIRCode().empty());
    RetType actual;
    ASSERT_TRUE(loaded.Execute(input.data(), &actual).ok());
    EXPECT_EQ(actual, expected);

    // A later compilation must also use the mode restored from the artifact.
    status = loaded.Compile(node, this->registry_);
    ASSERT_TRUE(status.ok()) << status.ToString();
    ASSERT_TRUE(loaded.Execute(input.data(), &actual).ok());
    EXPECT_EQ(actual, expected);
  }
}

TYPED_TEST(FPMathModeTest, SavedBatchArtifactPreservesModeAndCode) {
  auto input = this->FusionInputs();
  for (const auto mode : {FPMathMode::kStrict, FPMathMode::kFast}) {
    SCOPED_TRACE(static_cast<int>(mode));
    ExecEngineOption option;
    option.fp_math_mode = mode;
    option.enable_save_compiled = true;
    BatchExecEngine source(option);
    std::vector<std::unique_ptr<ExecNode>> nodes;
    nodes.emplace_back(this->MultiplyAdd());
    nodes.emplace_back(this->LoadValue(0));
    auto status = source.Compile(nodes, this->registry_);
    ASSERT_TRUE(status.ok()) << status.ToString();
    std::vector<RetType> expected;
    ASSERT_TRUE(source.ExecuteAll(input.data(), &expected).ok());
    ASSERT_EQ(expected.size(), 2U);
    std::string blob;
    ASSERT_TRUE(source.SaveCompiled(&blob).ok());
    ArtifactHeader header;
    std::string_view object;
    ASSERT_TRUE(DeserializeArtifact(blob, &header, &object).ok());
    EXPECT_EQ(header.fp_math_mode, mode);

    option.fp_math_mode = mode == FPMathMode::kStrict ? FPMathMode::kFast : FPMathMode::kStrict;
    BatchExecEngine loaded(option);
    status = loaded.LoadCompiled(blob, this->registry_);
    ASSERT_TRUE(status.ok()) << status.ToString();
    EXPECT_TRUE(loaded.GetIRCode().empty());
    std::vector<RetType> actual;
    ASSERT_TRUE(loaded.ExecuteAll(input.data(), &actual).ok());
    EXPECT_EQ(actual, expected);

    status = loaded.Compile(nodes, this->registry_);
    ASSERT_TRUE(status.ok()) << status.ToString();
    ASSERT_TRUE(loaded.ExecuteAll(input.data(), &actual).ok());
    EXPECT_EQ(actual, expected);
  }
}

}  // namespace
