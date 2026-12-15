/*
 * @Author: victorika
 * @Date: 2025-01-24 10:40:25
 * @Last Modified by: victorika
 * @Last Modified time: 2026-12-15 16:34:46
 */
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <type_traits>
#include <vector>
#include "exec_engine.h"
#include "exec_node.h"
#include "function_registry.h"
#include "gtest/gtest.h"
#include "status.h"
#include "type.h"

using namespace jitfusion;

TEST(FunctionTest, ExpTest) {
  uint32_t arg = 8;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantValueNode(arg));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("exp", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<double>(result), std::exp(arg));
}

TEST(FunctionTest, LogTest) {
  float arg = 233213.12312;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantValueNode(arg));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("log", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<float>(result), std::log(arg));
}

TEST(FunctionTest, Log2Test) {
  int64_t arg = 3432432;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantValueNode(arg));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("log2", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<double>(result), std::log2(arg));
}

TEST(FunctionTest, Log10Test) {
  double arg = 3432432.12312;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantValueNode(arg));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("log10", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<double>(result), std::log10(arg));
}

TEST(FunctionTest, FracTest) {
  double arg = 3432432.12312;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantValueNode(arg));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("frac", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<double>(result), arg - std::trunc(arg));
}

TEST(FunctionTest, TruncTest) {
  float arg = 3432432.12312;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantValueNode(arg));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("trunc", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<float>(result), std::trunc(arg));
}

TEST(FunctionTest, PowTest) {
  int32_t arg = 400;
  int32_t x = 3;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantValueNode(arg));
  auto x_node = std::unique_ptr<ExecNode>(new ConstantValueNode(x));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  args_list.emplace_back(std::move(x_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("pow", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<double>(result), std::pow(arg, x));
}

TEST(FunctionTest, PowTestLargeExponent) {
  int32_t bases[] = {2, -2, 0};
  int32_t exponents[] = {32767, 32768, 65536, -1, -32768, -32769, -65536, 100000, -100000};
  for (int32_t base : bases) {
    for (int32_t exponent : exponents) {
      std::unique_ptr<FunctionRegistry> func_registry;
      EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
      std::vector<std::unique_ptr<ExecNode>> args_list;
      args_list.emplace_back(new ConstantValueNode(base));
      args_list.emplace_back(new ConstantValueNode(exponent));
      auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("pow", std::move(args_list)));
      ExecEngine exec_engine;
      auto st = exec_engine.Compile(op_node, func_registry);
      ASSERT_TRUE(st.ok()) << "pow(" << base << ", " << exponent << ")";
      RetType result;
      EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
      double expected = std::pow(base, exponent);
      double actual = std::get<double>(result);
      if (std::isinf(expected)) {
        EXPECT_TRUE(std::isinf(actual)) << "pow(" << base << ", " << exponent << ")";
      } else {
        EXPECT_EQ(actual, expected) << "pow(" << base << ", " << exponent << ")";
      }
    }
  }
}

TEST(FunctionTest, PowTestI64Base) {
  int64_t bases[] = {2, -2, 0};
  int32_t exponents[] = {3, 10, -3, 32768, -32769};
  for (int64_t base : bases) {
    for (int32_t exponent : exponents) {
      std::unique_ptr<FunctionRegistry> func_registry;
      EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
      std::vector<std::unique_ptr<ExecNode>> args_list;
      args_list.emplace_back(new ConstantValueNode(base));
      args_list.emplace_back(new ConstantValueNode(exponent));
      auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("pow", std::move(args_list)));
      ExecEngine exec_engine;
      auto st = exec_engine.Compile(op_node, func_registry);
      ASSERT_TRUE(st.ok()) << "pow(" << base << ", " << exponent << ")";
      RetType result;
      EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
      double expected = std::pow(static_cast<double>(base), exponent);
      double actual = std::get<double>(result);
      if (std::isinf(expected)) {
        EXPECT_TRUE(std::isinf(actual)) << "pow(" << base << ", " << exponent << ")";
      } else {
        EXPECT_EQ(actual, expected) << "pow(" << base << ", " << exponent << ")";
      }
    }
  }
}

TEST(FunctionTest, PowTestExplicitExponentCast) {
  int64_t exponent = 65536;
  std::unique_ptr<FunctionRegistry> func_registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  std::vector<std::unique_ptr<ExecNode>> cast_args;
  cast_args.emplace_back(new ConstantValueNode(exponent));
  auto cast_node = std::unique_ptr<ExecNode>(new FunctionNode("CastI32", std::move(cast_args)));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(new ConstantValueNode(2));
  args_list.emplace_back(std::move(cast_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("pow", std::move(args_list)));
  ExecEngine exec_engine;
  ASSERT_TRUE(exec_engine.Compile(op_node, func_registry).ok());
  RetType result;
  ASSERT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<double>(result), std::pow(2, static_cast<int32_t>(exponent)));
}

TEST(FunctionTest, PowTestUnsupportedExponentType) {
  std::unique_ptr<FunctionRegistry> func_registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(new ConstantValueNode(2));
  args_list.emplace_back(new ConstantValueNode(int64_t{3}));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("pow", std::move(args_list)));
  ExecEngine exec_engine;
  EXPECT_FALSE(exec_engine.Compile(op_node, func_registry).ok());
}

namespace {

template <typename T>
constexpr ValueType PowArgumentType() {
  if constexpr (std::is_same_v<T, float>) {
    return ValueType::kF32;
  } else if constexpr (std::is_same_v<T, double>) {
    return ValueType::kF64;
  } else if constexpr (std::is_same_v<T, int32_t>) {
    return ValueType::kI32;
  } else {
    return ValueType::kI64;
  }
}

template <typename T>
void ExpectPowResult(T actual, T expected) {
  if (std::isnan(expected)) {
    EXPECT_TRUE(std::isnan(actual));
    return;
  }
  if constexpr (std::is_same_v<T, float>) {
    EXPECT_FLOAT_EQ(actual, expected);
  } else {
    EXPECT_DOUBLE_EQ(actual, expected);
  }
  if (expected == T{0} || std::isinf(expected)) {
    EXPECT_EQ(std::signbit(actual), std::signbit(expected));
  }
}

template <typename T, typename Exponent>
class PowFunctionTestBase : public ::testing::Test {
 protected:
  struct Input {
    T base;
    Exponent exponent;
  };
  using Result = decltype(std::pow(T{}, Exponent{}));

  void SetUp() override {
    ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry_).ok());
    ASSERT_TRUE(registry_
                    ->RegisterReadOnlyCFunc(FunctionSignature("pow_base", {ValueType::kPtr}, PowArgumentType<T>()),
                                            reinterpret_cast<void*>(LoadBase))
                    .ok());
    ASSERT_TRUE(
        registry_
            ->RegisterReadOnlyCFunc(FunctionSignature("pow_exponent", {ValueType::kPtr}, PowArgumentType<Exponent>()),
                                    reinterpret_cast<void*>(LoadExponent))
            .ok());
  }

  static T LoadBase(void* input) { return static_cast<Input*>(input)->base; }
  static Exponent LoadExponent(void* input) { return static_cast<Input*>(input)->exponent; }

  static std::unique_ptr<ExecNode> Load(const char* name) {
    std::vector<std::unique_ptr<ExecNode>> args;
    args.emplace_back(std::make_unique<EntryArgumentNode>());
    return std::make_unique<FunctionNode>(name, std::move(args));
  }

  void CheckPow(Input input, bool constant_exponent, FPMathMode mode) {
    SCOPED_TRACE(::testing::Message() << "base=" << input.base << ", exponent=" << input.exponent
                                      << ", constant_exponent=" << constant_exponent
                                      << ", mode=" << static_cast<int>(mode));
    std::vector<std::unique_ptr<ExecNode>> args;
    args.emplace_back(Load("pow_base"));
    if (constant_exponent) {
      args.emplace_back(std::make_unique<ConstantValueNode>(input.exponent));
    } else {
      args.emplace_back(Load("pow_exponent"));
    }
    std::unique_ptr<ExecNode> node = std::make_unique<FunctionNode>("pow", std::move(args));
    ExecEngineOption option;
    option.fp_math_mode = mode;
    ExecEngine engine(option);
    auto status = engine.Compile(node, registry_);
    ASSERT_TRUE(status.ok()) << status.ToString();
    RetType result;
    status = engine.Execute(&input, &result);
    ASSERT_TRUE(status.ok()) << status.ToString();
    ASSERT_TRUE(std::holds_alternative<Result>(result));
    const Result expected = std::pow(input.base, input.exponent);
    ExpectPowResult(std::get<Result>(result), expected);
  }

  void CheckPow(Input input) {
    for (const auto mode : {FPMathMode::kStrict, FPMathMode::kFast}) {
      for (bool constant_exponent : {false, true}) {
        ASSERT_NO_FATAL_FAILURE(CheckPow(input, constant_exponent, mode));
      }
    }
  }

  std::unique_ptr<FunctionRegistry> registry_;
};

template <typename T>
class PowFunctionTest : public PowFunctionTestBase<T, int32_t> {};

using PowIntegerBaseTypes = ::testing::Types<float, double, int32_t, int64_t>;
TYPED_TEST_SUITE(PowFunctionTest, PowIntegerBaseTypes);

TYPED_TEST(PowFunctionTest, IntegerExponentPreservesSubnormalResults) {
  ASSERT_NO_FATAL_FAILURE(this->CheckPow({TypeParam{10}, -310}));
}

TYPED_TEST(PowFunctionTest, IntegerExponentPreservesParity) {
  const std::array<int32_t, 5> exponents{
      {3, -3, 16777217, std::numeric_limits<int32_t>::max(), std::numeric_limits<int32_t>::min()}};
  for (int32_t exponent : exponents) {
    ASSERT_NO_FATAL_FAILURE(this->CheckPow({TypeParam{-1}, exponent}));
  }
}

using PowF64FunctionTest = PowFunctionTest<double>;

TEST_F(PowF64FunctionTest, LargeIntegerExponentMatchesFloatingPow) {
  ASSERT_NO_FATAL_FAILURE(CheckPow({1.0000001, 16777216}));
}

using PowF32FunctionTest = PowFunctionTest<float>;

TEST_F(PowF32FunctionTest, IntegerExponentReturnsDoublePrecision) {
  const float base = 1.0000001f;
  const double expected = std::pow(base, 3);
  ASSERT_NE(expected, static_cast<double>(static_cast<float>(expected)));
  ASSERT_NO_FATAL_FAILURE(CheckPow({base, 3}));
}

TEST_F(PowF32FunctionTest, IntegerExponentPreservesSpecialValues) {
  const float infinity = std::numeric_limits<float>::infinity();
  const std::array<float, 6> bases{{0.0f, -0.0f, infinity, -infinity, std::numeric_limits<float>::quiet_NaN(), -1.25f}};
  for (float base : bases) {
    ASSERT_NO_FATAL_FAILURE(CheckPow({base, 3}));
    ASSERT_NO_FATAL_FAILURE(CheckPow({base, -3}));
  }
}

using PowF32FloatingExponentTest = PowFunctionTestBase<float, float>;
using PowF64FloatingExponentTest = PowFunctionTestBase<double, double>;

TEST_F(PowF32FloatingExponentTest, FloatingExponentMatchesFloatPow) {
  ASSERT_NO_FATAL_FAILURE(CheckPow({1.25f, 1.5f}));
}

TEST_F(PowF64FloatingExponentTest, FloatingExponentMatchesDoublePow) { ASSERT_NO_FATAL_FAILURE(CheckPow({1.25, 1.5})); }

}  // namespace

TEST(FunctionTest, SinTest) {
  double arg = 3432432;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantValueNode(arg));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("sin", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<double>(result), std::sin(arg));
}

TEST(FunctionTest, CosTest) {
  float arg = 3432432;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantValueNode(arg));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("cos", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<float>(result), std::cos(arg));
}

TEST(FunctionTest, tanTest) {
  float arg = 3432432;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantValueNode(arg));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("tan", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<float>(result), std::tan(arg));
}

TEST(FunctionTest, SqrtTest) {
  double arg = 3432432;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantValueNode(arg));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("sqrt", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<double>(result), std::sqrt(arg));
}

TEST(FunctionTest, AbsTest1) {
  int8_t arg = -4;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantValueNode(arg));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("abs", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<int32_t>(result), std::abs(arg));
}

TEST(FunctionTest, AbsTest2) {
  float arg = -4;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantValueNode(arg));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("abs", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<float>(result), std::abs(arg));
}

TEST(FunctionTest, CeilTest) {
  float arg = -4;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantValueNode(arg));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("ceil", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<float>(result), std::ceil(arg));
}

TEST(FunctionTest, FloorTest) {
  float arg = -4;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantValueNode(arg));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("floor", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<float>(result), std::floor(arg));
}

TEST(FunctionTest, RoundTest) {
  float arg = -4;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantValueNode(arg));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("round", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<float>(result), std::round(arg));
}

TEST(FunctionTest, MinTest) {
  float l = -4;
  float r = 100;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto l_node = std::unique_ptr<ExecNode>(new ConstantValueNode(l));
  auto r_node = std::unique_ptr<ExecNode>(new ConstantValueNode(r));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(l_node));
  args_list.emplace_back(std::move(r_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("min", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<float>(result), std::min(l, r));
}

TEST(FunctionTest, MaxTest) {
  double l = -4;
  double r = 100;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto l_node = std::unique_ptr<ExecNode>(new ConstantValueNode(l));
  auto r_node = std::unique_ptr<ExecNode>(new ConstantValueNode(r));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(l_node));
  args_list.emplace_back(std::move(r_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("max", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<double>(result), std::max(l, r));
}

namespace {

template <typename T>
class ScalarMinMaxTest : public ::testing::Test {
 protected:
  void SetUp() override {
    ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry_).ok());
    const auto type = std::is_same_v<T, float> ? ValueType::kF32 : ValueType::kF64;
    ASSERT_TRUE(registry_
                    ->RegisterReadOnlyCFunc({"load_minmax", {ValueType::kPtr, ValueType::kI32}, type},
                                            reinterpret_cast<void*>(Load))
                    .ok());
  }

  static T Load(void* input, int32_t index) { return static_cast<T*>(input)[index]; }

  static std::unique_ptr<ExecNode> LoadValue(int32_t index) {
    std::vector<std::unique_ptr<ExecNode>> args;
    args.emplace_back(std::make_unique<EntryArgumentNode>());
    args.emplace_back(std::make_unique<ConstantValueNode>(index));
    return std::make_unique<FunctionNode>("load_minmax", std::move(args));
  }

  static uint64_t ValueBits(T value) {
    uint64_t bits = 0;
    std::memcpy(&bits, &value, sizeof(value));
    return bits;
  }

  void CheckFunction(bool is_min, FPMathMode mode) {
    SCOPED_TRACE(static_cast<int>(mode));
    std::vector<std::unique_ptr<ExecNode>> args;
    args.emplace_back(LoadValue(0));
    args.emplace_back(LoadValue(1));
    std::unique_ptr<ExecNode> node = std::make_unique<FunctionNode>(is_min ? "min" : "max", std::move(args));
    ExecEngineOption option;
    option.fp_math_mode = mode;
    ExecEngine engine(option);
    auto status = engine.Compile(node, registry_);
    ASSERT_TRUE(status.ok()) << status.ToString();
    const T nan = std::numeric_limits<T>::quiet_NaN();
    const T infinity = std::numeric_limits<T>::infinity();
    const std::array<T, 8> values{{nan, -nan, -infinity, T{-2}, -T{0}, T{0}, T{2}, infinity}};
    for (T lhs : values) {
      for (T rhs : values) {
        SCOPED_TRACE(::testing::Message() << "lhs=" << lhs << ", rhs=" << rhs);
        std::array<T, 2> input{{lhs, rhs}};
        RetType result;
        status = engine.Execute(input.data(), &result);
        ASSERT_TRUE(status.ok()) << status.ToString();
        ASSERT_TRUE(std::holds_alternative<T>(result));
        const T expected = is_min ? std::min(lhs, rhs) : std::max(lhs, rhs);
        EXPECT_EQ(ValueBits(std::get<T>(result)), ValueBits(expected));
      }
    }
  }

  std::unique_ptr<FunctionRegistry> registry_;
};

using ScalarMinMaxTypes = ::testing::Types<float, double>;
TYPED_TEST_SUITE(ScalarMinMaxTest, ScalarMinMaxTypes);

TYPED_TEST(ScalarMinMaxTest, MinSpecialValuesPreserveOperandOrder) {
  for (auto mode : {FPMathMode::kStrict, FPMathMode::kFast}) {
    ASSERT_NO_FATAL_FAILURE(this->CheckFunction(true, mode));
  }
}

TYPED_TEST(ScalarMinMaxTest, MaxSpecialValuesPreserveOperandOrder) {
  for (auto mode : {FPMathMode::kStrict, FPMathMode::kFast}) {
    ASSERT_NO_FATAL_FAILURE(this->CheckFunction(false, mode));
  }
}

}  // namespace

TEST(FunctionTest, StringConcatTest) {
  std::string l = "abc";
  std::string r = "def";
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto l_node = std::unique_ptr<ExecNode>(new ConstantValueNode(l));
  auto r_node = std::unique_ptr<ExecNode>(new ConstantValueNode(r));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(l_node));
  args_list.emplace_back(std::move(r_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("StringConcat", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<std::string>(result), l + r);
}

TEST(FunctionTest, StringCmpTest) {
  std::string l = "abc";
  std::string r = "def";
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto l_node = std::unique_ptr<ExecNode>(new ConstantValueNode(l));
  auto r_node = std::unique_ptr<ExecNode>(new ConstantValueNode(r));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(l_node));
  args_list.emplace_back(std::move(r_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("StringCmp", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_LT(std::get<int32_t>(result), 0);
}

TEST(FunctionTest, StringLenTest) {
  std::string l = "abc";
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto l_node = std::unique_ptr<ExecNode>(new ConstantValueNode(l));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(l_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("StringLen", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<uint64_t>(result), l.length());
}

TEST(FunctionTest, StringContainsFoundTest) {
  std::string haystack = "hello world";
  std::string needle = "world";
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto haystack_node = std::unique_ptr<ExecNode>(new ConstantValueNode(haystack));
  auto needle_node = std::unique_ptr<ExecNode>(new ConstantValueNode(needle));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(haystack_node));
  args_list.emplace_back(std::move(needle_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("StringContains", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<uint8_t>(result), 1);
}

TEST(FunctionTest, StringContainsNotFoundTest) {
  std::string haystack = "hello world";
  std::string needle = "xyz";
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto haystack_node = std::unique_ptr<ExecNode>(new ConstantValueNode(haystack));
  auto needle_node = std::unique_ptr<ExecNode>(new ConstantValueNode(needle));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(haystack_node));
  args_list.emplace_back(std::move(needle_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("StringContains", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<uint8_t>(result), 0);
}

TEST(FunctionTest, StringContainsEmptyNeedleTest) {
  std::string haystack = "hello";
  std::string needle;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto haystack_node = std::unique_ptr<ExecNode>(new ConstantValueNode(haystack));
  auto needle_node = std::unique_ptr<ExecNode>(new ConstantValueNode(needle));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(haystack_node));
  args_list.emplace_back(std::move(needle_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("StringContains", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<uint8_t>(result), 1);
}

TEST(FunctionTest, CastTest) {
  uint32_t arg = 8;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantValueNode(arg));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("CastU8", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<uint8_t>(result), arg);
}

TEST(FunctionTest, CastStringFromI32Test) {
  int32_t arg = -12345;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantValueNode(arg));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("CastString", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<std::string>(result), "-12345");
}

TEST(FunctionTest, CastStringFromU64Test) {
  uint64_t arg = 9876543210ULL;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantValueNode(arg));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("CastString", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<std::string>(result), "9876543210");
}

TEST(FunctionTest, CastStringFromF64Test) {
  double arg = 3.14;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantValueNode(arg));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("CastString", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::stod(std::get<std::string>(result)), arg);
}

TEST(FunctionTest, CastStringFromU8Test) {
  uint8_t arg = 255;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantValueNode(arg));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("CastString", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<std::string>(result), "255");
}

TEST(FunctionTest, CastI32FromStringTest) {
  std::string arg = "-12345";
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantValueNode(arg));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("CastI32", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<int32_t>(result), -12345);
}

TEST(FunctionTest, CastU64FromStringTest) {
  std::string arg = "9876543210";
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantValueNode(arg));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("CastU64", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<uint64_t>(result), 9876543210ULL);
}

TEST(FunctionTest, CastU8FromStringTest) {
  std::string arg = "200";
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantValueNode(arg));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("CastU8", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<uint8_t>(result), 200);
}

TEST(FunctionTest, CastI8FromStringTest) {
  std::string arg = "-100";
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantValueNode(arg));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("CastI8", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<int8_t>(result), -100);
}

TEST(FunctionTest, CastI64FromStringTest) {
  std::string arg = "-9223372036854775807";
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantValueNode(arg));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("CastI64", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<int64_t>(result), -9223372036854775807LL);
}
