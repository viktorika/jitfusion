/*
 * @Author: victorika 
 * @Date: 2026-12-08 11:45:05 
 * @Last Modified by:   victorika 
 * @Last Modified time: 2026-12-08 11:45:05 
 */
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>
#include "batch_exec_engine.h"
#include "exec_engine.h"
#include "exec_node.h"
#include "exec_options.h"
#include "function_registry.h"
#include "gtest/gtest.h"
#include "type.h"

using namespace jitfusion;

namespace {

template <typename T>
class FPMathModeTest : public ::testing::Test {
 public:
  void SetUp() override {
    ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry_).ok());
    const auto type = std::is_same_v<T, float> ? ValueType::kF32 : ValueType::kF64;
    ASSERT_TRUE(registry_
                    ->RegisterReadOnlyCFunc(FunctionSignature("load", {ValueType::kPtr, ValueType::kI32}, type),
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
  EXPECT_EQ(ExecEngineOption{}.fp_math_mode, FPMathMode::kStrict);
  ExecEngine engine;
  auto node = this->MultiplyAdd();
  auto status = engine.Compile(node, this->registry_);
  ASSERT_TRUE(status.ok()) << status.ToString();
  auto input = this->FusionInputs();
  RetType result;
  status = engine.Execute(input.data(), &result);
  ASSERT_TRUE(status.ok()) << status.ToString();
  EXPECT_EQ(std::get<TypeParam>(result), TypeParam(0));
}

TYPED_TEST(FPMathModeTest, StrictPreservesSeparateRounding) {
  ExecEngineOption option;
  option.fp_math_mode = FPMathMode::kStrict;
  auto input = this->FusionInputs();
  ASSERT_NO_FATAL_FAILURE(this->CheckResult(option, this->MultiplyAdd(), input.data(), TypeParam(0)));
}

TYPED_TEST(FPMathModeTest, FastAllowsMultiplyAddFusion) {
  ExecEngineOption option;
  option.fp_math_mode = FPMathMode::kFast;
  ExecEngine engine(option);
  auto node = this->MultiplyAdd();
  auto status = engine.Compile(node, this->registry_);
  ASSERT_TRUE(status.ok()) << status.ToString();
  auto input = this->FusionInputs();
  const TypeParam fused = std::fma(input[0], input[1], input[2]);
  ASSERT_NE(fused, TypeParam(0));
  RetType result;
  status = engine.Execute(input.data(), &result);
  ASSERT_TRUE(status.ok()) << status.ToString();
  const auto actual = std::get<TypeParam>(result);
  // These native targets provide FMA; other targets may keep separate operations.
#if defined(__aarch64__) || defined(__FMA__)
  EXPECT_EQ(actual, fused);
#else
  EXPECT_TRUE(actual == TypeParam(0) || actual == fused);
#endif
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
  std::unique_ptr<ExecNode> node = std::make_unique<BinaryOPNode>(BinaryOPType::kMul, this->LoadValue(0),
                                                                  std::make_unique<ConstantValueNode>(TypeParam(0)));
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
      const auto actual = std::get<TypeParam>(result);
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
  std::unique_ptr<ExecNode> node =
      std::make_unique<BinaryOPNode>(BinaryOPType::kAdd, std::move(sum), this->LoadValue(2));
  for (const auto mode : {FPMathMode::kStrict, FPMathMode::kFast}) {
    SCOPED_TRACE(static_cast<int>(mode));
    ExecEngineOption option;
    option.fp_math_mode = mode;
    ASSERT_NO_FATAL_FAILURE(this->CheckResult(option, node, input.data(), TypeParam(1)));
  }
}

TYPED_TEST(FPMathModeTest, SavedSingleArtifactPreservesBehavior) {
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

    option.fp_math_mode = mode == FPMathMode::kStrict ? FPMathMode::kFast : FPMathMode::kStrict;
    ExecEngine loaded(option);
    status = loaded.LoadCompiled(blob, this->registry_);
    ASSERT_TRUE(status.ok()) << status.ToString();
    RetType actual;
    ASSERT_TRUE(loaded.Execute(input.data(), &actual).ok());
    EXPECT_EQ(actual, expected);

    // Recompiling checks restored mode through behavior, without decoding the blob.
    status = loaded.Compile(node, this->registry_);
    ASSERT_TRUE(status.ok()) << status.ToString();
    ASSERT_TRUE(loaded.Execute(input.data(), &actual).ok());
    EXPECT_EQ(actual, expected);
  }
}

TYPED_TEST(FPMathModeTest, SavedBatchArtifactPreservesBehavior) {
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
    ASSERT_EQ(expected.size(), 2u);
    std::string blob;
    ASSERT_TRUE(source.SaveCompiled(&blob).ok());

    option.fp_math_mode = mode == FPMathMode::kStrict ? FPMathMode::kFast : FPMathMode::kStrict;
    BatchExecEngine loaded(option);
    status = loaded.LoadCompiled(blob, this->registry_);
    ASSERT_TRUE(status.ok()) << status.ToString();
    ASSERT_EQ(loaded.GetFunctionCount(), 2U);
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
