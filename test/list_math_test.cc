/*
 * @Author: victorika
 * @Date: 2026-04-16 11:22:31
 * @Last Modified by: victorika
 * @Last Modified time: 2026-12-11 17:50:42
 */
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <string>
#include <type_traits>
#include <vector>

#include "exec_engine.h"
#include "exec_node.h"
#include "function_registry.h"
#include "gtest/gtest.h"
#include "status.h"
#include "type.h"

using namespace jitfusion;

namespace {

template <typename T>
void ExpectListMathElement(T actual, T expected) {
  if (std::isnan(expected)) {
    EXPECT_TRUE(std::isnan(actual));
    return;
  }
  if (expected == T{0} || std::isinf(expected)) {
    EXPECT_EQ(actual, expected);
    EXPECT_EQ(std::signbit(actual), std::signbit(expected));
    return;
  }
  EXPECT_NEAR(actual / expected, T{1}, T{16} * std::numeric_limits<T>::epsilon());
}

template <typename T>
struct ListLogFunction {
  const char* name;
  T (*scalar)(T);
};

template <typename T>
std::array<ListLogFunction<T>, 3> ListLogFunctions() {
  return {{{"ListLog", static_cast<T (*)(T)>(std::log)},
           {"ListLog2", static_cast<T (*)(T)>(std::log2)},
           {"ListLog10", static_cast<T (*)(T)>(std::log10)}}};
}

template <typename T>
class ListMathSpecialValuesTest : public ::testing::Test {
 protected:
  void SetUp() override { ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry_).ok()); }

  void CheckFunction(const char* name, const std::vector<T>& data, T (*scalar)(T)) {
    SCOPED_TRACE(name);
    std::vector<std::unique_ptr<ExecNode>> args;
    args.emplace_back(std::make_unique<ConstantListValueNode>(data));
    std::unique_ptr<ExecNode> node = std::make_unique<FunctionNode>(name, std::move(args));
    ExecEngine engine;
    auto status = engine.Compile(node, registry_);
    ASSERT_TRUE(status.ok()) << status.ToString();
    RetType result;
    status = engine.Execute(nullptr, &result);
    ASSERT_TRUE(status.ok()) << status.ToString();
    ASSERT_TRUE(std::holds_alternative<std::vector<T>>(result));
    const auto& values = std::get<std::vector<T>>(result);
    ASSERT_EQ(values.size(), data.size());
    for (size_t i = 0; i < values.size(); ++i) {
      SCOPED_TRACE(i);
      ExpectListMathElement(values[i], scalar(data[i]));
    }
  }

  void CheckRepeatedInput(const char* name, T input, T (*scalar)(T)) {
    SCOPED_TRACE(input);
    // For SIMD kernels, common widths divide 64, so the final element takes the scalar tail.
    CheckFunction(name, std::vector<T>(65, input), scalar);
  }

  std::unique_ptr<FunctionRegistry> registry_;
};

using ListMathFloatTypes = ::testing::Types<float, double>;
TYPED_TEST_SUITE(ListMathSpecialValuesTest, ListMathFloatTypes);

TYPED_TEST(ListMathSpecialValuesTest, NormalInputsMatchScalar) {
  using T = TypeParam;
  const std::array<T, 5> inputs{{T{0.25}, T{0.5}, T{1}, T{2}, T{4}}};
  for (T input : inputs) {
    ASSERT_NO_FATAL_FAILURE(this->CheckRepeatedInput("ListExp", input, static_cast<T (*)(T)>(std::exp)));
    for (const auto& function : ListLogFunctions<T>()) {
      ASSERT_NO_FATAL_FAILURE(this->CheckRepeatedInput(function.name, input, function.scalar));
    }
  }
}

TYPED_TEST(ListMathSpecialValuesTest, ExpHandlesSpecialValues) {
  using T = TypeParam;
  const std::array<T, 7> inputs{{T{0}, -T{0}, T{10000}, T{-10000}, std::numeric_limits<T>::infinity(),
                                 -std::numeric_limits<T>::infinity(), std::numeric_limits<T>::quiet_NaN()}};
  for (T input : inputs) {
    ASSERT_NO_FATAL_FAILURE(this->CheckRepeatedInput("ListExp", input, static_cast<T (*)(T)>(std::exp)));
  }
}

TYPED_TEST(ListMathSpecialValuesTest, ExpHandlesExtremeFiniteInputs) {
  using T = TypeParam;
  const T max = std::numeric_limits<T>::max();
  const std::array<T, 4> inputs{{max, -max, max / T{2}, -max / T{2}}};
  for (T input : inputs) {
    ASSERT_NO_FATAL_FAILURE(this->CheckRepeatedInput("ListExp", input, static_cast<T (*)(T)>(std::exp)));
  }
}

TYPED_TEST(ListMathSpecialValuesTest, ExpNearOverflowMatchesScalarAtEveryLength) {
  using T = TypeParam;
  const T input = std::is_same_v<T, float> ? T{88.5} : T{709.5};
  ASSERT_TRUE(std::isfinite(std::exp(input)));
  for (size_t length : {0U, 1U, 3U, 4U, 5U, 8U, 9U, 65U}) {
    SCOPED_TRACE(length);
    ASSERT_NO_FATAL_FAILURE(
        this->CheckFunction("ListExp", std::vector<T>(length, input), static_cast<T (*)(T)>(std::exp)));
  }
}

TYPED_TEST(ListMathSpecialValuesTest, ExpOverflowBoundaryMatchesScalar) {
  using T = TypeParam;
  const T boundary = std::log(std::numeric_limits<T>::max());
  const std::array<T, 3> inputs{
      {std::nextafter(boundary, T{0}), boundary, std::nextafter(boundary, std::numeric_limits<T>::infinity())}};
  for (T input : inputs) {
    ASSERT_NO_FATAL_FAILURE(this->CheckRepeatedInput("ListExp", input, static_cast<T (*)(T)>(std::exp)));
  }
}

TYPED_TEST(ListMathSpecialValuesTest, ExpUnderflowMatchesScalar) {
  using T = TypeParam;
  const T input = std::log(std::numeric_limits<T>::min()) - T{1};
  ASSERT_EQ(std::fpclassify(std::exp(input)), FP_SUBNORMAL);
  ASSERT_NO_FATAL_FAILURE(this->CheckRepeatedInput("ListExp", input, static_cast<T (*)(T)>(std::exp)));
}

TYPED_TEST(ListMathSpecialValuesTest, ExpPreservesNormalLanesInExceptionalBatches) {
  using T = TypeParam;
  const std::array<T, 11> inputs{{T{0.25}, std::numeric_limits<T>::infinity(), T{-0.5},
                                  -std::numeric_limits<T>::infinity(), T{1}, std::numeric_limits<T>::quiet_NaN(), T{-1},
                                  std::numeric_limits<T>::max(), T{2}, -std::numeric_limits<T>::max(), -T{0}}};
  std::vector<T> data(65);
  for (size_t i = 0; i < data.size(); ++i) {
    data[i] = inputs[i % inputs.size()];
  }
  ASSERT_NO_FATAL_FAILURE(this->CheckFunction("ListExp", data, static_cast<T (*)(T)>(std::exp)));
}

TYPED_TEST(ListMathSpecialValuesTest, LogsHandleSpecialValues) {
  using T = TypeParam;
  const std::array<T, 6> inputs{{T{0}, -T{0}, T{-1}, std::numeric_limits<T>::infinity(),
                                 -std::numeric_limits<T>::infinity(), std::numeric_limits<T>::quiet_NaN()}};
  for (const auto& function : ListLogFunctions<T>()) {
    for (T input : inputs) {
      ASSERT_NO_FATAL_FAILURE(this->CheckRepeatedInput(function.name, input, function.scalar));
    }
  }
}

TYPED_TEST(ListMathSpecialValuesTest, MixedBatchesPreserveSpecialValues) {
  using T = TypeParam;
  const std::array<T, 6> inputs{{T{0}, T{1}, T{-1}, std::numeric_limits<T>::infinity(),
                                 -std::numeric_limits<T>::infinity(), std::numeric_limits<T>::quiet_NaN()}};
  std::vector<T> data(65);
  for (size_t i = 0; i < data.size(); ++i) {
    data[i] = inputs[i % inputs.size()];
  }
  ASSERT_NO_FATAL_FAILURE(this->CheckFunction("ListExp", data, static_cast<T (*)(T)>(std::exp)));
  for (const auto& function : ListLogFunctions<T>()) {
    ASSERT_NO_FATAL_FAILURE(this->CheckFunction(function.name, data, function.scalar));
  }
}

}  // namespace

TEST(FunctionTest, ListExpTest1) {
  std::vector<int8_t> data = {1, 2, 3, 4, 5, 6, 7, 8, 9};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("ListExp", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<double> expect = {std::exp(1), std::exp(2), std::exp(3), std::exp(4), std::exp(5),
                                std::exp(6), std::exp(7), std::exp(8), std::exp(9)};
  auto rs = std::get<std::vector<double>>(result);
  for (size_t i = 0; i < rs.size(); i++) {
    EXPECT_DOUBLE_EQ(rs[i], expect[i]);
  }
}

TEST(FunctionTest, ListExpTest2) {
  std::vector<uint64_t> data = {10, 20, 30, 40};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("ListExp", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<double> expect = {std::exp(10), std::exp(20), std::exp(30), std::exp(40)};
  auto rs = std::get<std::vector<double>>(result);
  for (size_t i = 0; i < rs.size(); i++) {
    EXPECT_DOUBLE_EQ(rs[i], expect[i]);
  }
}

TEST(FunctionTest, ListExpTest3) {
  std::vector<double> data = {100, 200, 300, 400};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("ListExp", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<double> expect = {std::exp(100), std::exp(200), std::exp(300), std::exp(400)};
  EXPECT_EQ(std::get<std::vector<double>>(result), expect);
}

TEST(FunctionTest, ListLogTest1) {
  std::vector<int16_t> data = {100, 200, 300, 400, 500, 600, 700, 800, 900};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("ListLog", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<double> expect = {std::log(100), std::log(200), std::log(300), std::log(400), std::log(500),
                                std::log(600), std::log(700), std::log(800), std::log(900)};
  EXPECT_EQ(std::get<std::vector<double>>(result), expect);
}

TEST(FunctionTest, ListLogTest2) {
  std::vector<uint64_t> data = {100, 200, 300, 400};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("ListLog", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<double> expect = {std::log(100), std::log(200), std::log(300), std::log(400)};
  EXPECT_EQ(std::get<std::vector<double>>(result), expect);
}

TEST(FunctionTest, ListLogTest3) {
  std::vector<float> data = {100.0F, 200.0F, 300.0F, 400.0F};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("ListLog", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<float> expect = {std::log(100.0F), std::log(200.0F), std::log(300.0F), std::log(400.0F)};
  EXPECT_EQ(std::get<std::vector<float>>(result), expect);
}

TEST(FunctionTest, ListLog2Test1) {
  std::vector<int16_t> data = {100, 200, 300, 400, 500, 600, 700, 800, 900};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("ListLog2", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<double> expect = {std::log2(100), std::log2(200), std::log2(300), std::log2(400), std::log2(500),
                                std::log2(600), std::log2(700), std::log2(800), std::log2(900)};
  EXPECT_EQ(std::get<std::vector<double>>(result), expect);
}

TEST(FunctionTest, ListLog2Test2) {
  std::vector<uint64_t> data = {100, 200, 300, 400};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("ListLog2", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<double> expect = {std::log2(100), std::log2(200), std::log2(300), std::log2(400)};
  EXPECT_EQ(std::get<std::vector<double>>(result), expect);
}

TEST(FunctionTest, ListLog2Test3) {
  std::vector<float> data = {100.0F, 200.0F, 300.0F, 400.0F};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("ListLog2", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<float> expect = {std::log2(100.0F), std::log2(200.0F), std::log2(300.0F), std::log2(400.0F)};
  EXPECT_EQ(std::get<std::vector<float>>(result), expect);
}

TEST(FunctionTest, ListLog10Test1) {
  std::vector<int16_t> data = {100, 200, 300, 400, 500, 600, 700, 800, 900};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("ListLog10", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<double> expect = {std::log10(100), std::log10(200), std::log10(300), std::log10(400), std::log10(500),
                                std::log10(600), std::log10(700), std::log10(800), std::log10(900)};
  EXPECT_EQ(std::get<std::vector<double>>(result), expect);
}

TEST(FunctionTest, ListLog10Test2) {
  std::vector<uint64_t> data = {100, 200, 300, 400};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("ListLog10", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<double> expect = {std::log10(100), std::log10(200), std::log10(300), std::log10(400)};
  EXPECT_EQ(std::get<std::vector<double>>(result), expect);
}

TEST(FunctionTest, ListLog10Test3) {
  std::vector<float> data = {100.0F, 200.0F, 300.0F, 400.0F};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("ListLog10", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<float> expect = {std::log10(100.0F), std::log10(200.0F), std::log10(300.0F), std::log10(400.0F)};
  EXPECT_EQ(std::get<std::vector<float>>(result), expect);
}

TEST(FunctionTest, ListCeilTest1) {
  std::vector<float> data = {100.5F, 200.5F, 300.5F, 400.5F, 500.5F, 600.5F, 700.5F, 800.5F, 900.5F};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("ListCeil", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<float> expect = {std::ceil(100.5F), std::ceil(200.5F), std::ceil(300.5F),
                               std::ceil(400.5F), std::ceil(500.5F), std::ceil(600.5F),
                               std::ceil(700.5F), std::ceil(800.5F), std::ceil(900.5F)};
  EXPECT_EQ(std::get<std::vector<float>>(result), expect);
}

TEST(FunctionTest, ListCeilTest2) {
  std::vector<double> data = {100.5F, 200.5F, 300.5F, 400.5F};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("ListCeil", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<double> expect = {std::ceil(100.5F), std::ceil(200.5F), std::ceil(300.5F), std::ceil(400.5F)};
  EXPECT_EQ(std::get<std::vector<double>>(result), expect);
}

TEST(FunctionTest, ListFloorTest1) {
  std::vector<float> data = {100.5F, 200.5F, 300.5F, 400.5F, 500.5F, 600.5F, 700.5F, 800.5F, 900.5F};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("ListFloor", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<float> expect = {std::floor(100.5F), std::floor(200.5F), std::floor(300.5F),
                               std::floor(400.5F), std::floor(500.5F), std::floor(600.5F),
                               std::floor(700.5F), std::floor(800.5F), std::floor(900.5F)};
  EXPECT_EQ(std::get<std::vector<float>>(result), expect);
}

TEST(FunctionTest, ListFloorTest2) {
  std::vector<double> data = {100.5F, 200.5F, 300.5F, 400.5F};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("ListFloor", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<double> expect = {std::floor(100.5F), std::floor(200.5F), std::floor(300.5F), std::floor(400.5F)};
  EXPECT_EQ(std::get<std::vector<double>>(result), expect);
}

TEST(FunctionTest, ListRoundTest1) {
  std::vector<float> data = {100.5F, 200.5F, 300.5F, 400.5F, 500.5F, 600.5F, 700.5F, 800.5F, 900.5F};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("ListRound", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<float> expect = {std::round(100.5F), std::round(200.5F), std::round(300.5F),
                               std::round(400.5F), std::round(500.5F), std::round(600.5F),
                               std::round(700.5F), std::round(800.5F), std::round(900.5F)};
  EXPECT_EQ(std::get<std::vector<float>>(result), expect);
}

TEST(FunctionTest, ListRoundTest2) {
  std::vector<double> data = {100.5F, 200.5F, 300.5F, 400.5F};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("ListRound", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<double> expect = {std::round(100.5F), std::round(200.5F), std::round(300.5F), std::round(400.5F)};
  EXPECT_EQ(std::get<std::vector<double>>(result), expect);
}

TEST(FunctionTest, ListMinTest1) {
  std::vector<uint16_t> data = {1, 2, 3, 4};
  uint16_t value = 2;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  auto value_node = std::unique_ptr<ExecNode>(new ConstantValueNode(value));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  args_list.emplace_back(std::move(value_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("ListMin", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<uint16_t> expect = {1, 2, 2, 2};
  EXPECT_EQ(std::get<std::vector<uint16_t>>(result), expect);
}

TEST(FunctionTest, ListMinTest2) {
  std::vector<int32_t> data = {1, 2, 3, 4};
  int32_t value = 2;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  auto value_node = std::unique_ptr<ExecNode>(new ConstantValueNode(value));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  args_list.emplace_back(std::move(value_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("ListMin", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<int32_t> expect = {1, 2, 2, 2};
  EXPECT_EQ(std::get<std::vector<int32_t>>(result), expect);
}

TEST(FunctionTest, ListMinTest3) {
  std::vector<float> data = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
  float value = 2;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  auto value_node = std::unique_ptr<ExecNode>(new ConstantValueNode(value));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  args_list.emplace_back(std::move(value_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("ListMin", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<float> expect = {1, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2};
  EXPECT_EQ(std::get<std::vector<float>>(result), expect);
}

TEST(FunctionTest, ListMaxTest1) {
  std::vector<uint16_t> data = {1, 2, 3, 4};
  uint16_t value = 2;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  auto value_node = std::unique_ptr<ExecNode>(new ConstantValueNode(value));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  args_list.emplace_back(std::move(value_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("ListMax", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<uint16_t> expect = {2, 2, 3, 4};
  EXPECT_EQ(std::get<std::vector<uint16_t>>(result), expect);
}

TEST(FunctionTest, ListMaxTest2) {
  std::vector<int32_t> data = {1, 2, 3, 4};
  int32_t value = 2;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  auto value_node = std::unique_ptr<ExecNode>(new ConstantValueNode(value));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  args_list.emplace_back(std::move(value_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("ListMax", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<int32_t> expect = {2, 2, 3, 4};
  EXPECT_EQ(std::get<std::vector<int32_t>>(result), expect);
}

TEST(FunctionTest, ListMaxTest3) {
  std::vector<float> data = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
  float value = 2;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  auto value_node = std::unique_ptr<ExecNode>(new ConstantValueNode(value));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  args_list.emplace_back(std::move(value_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("ListMax", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<float> expect = {2, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11};
  EXPECT_EQ(std::get<std::vector<float>>(result), expect);
}

namespace {

template <typename T>
void CheckListMinMaxResult(const std::vector<T>& actual, size_t expected_len, T expected) {
  ASSERT_EQ(actual.size(), expected_len);
  for (size_t i = 0; i < actual.size(); ++i) {
    SCOPED_TRACE(i);
    if (std::isnan(expected)) {
      EXPECT_TRUE(std::isnan(actual[i]));
      continue;
    }
    EXPECT_EQ(actual[i], expected);
    if (expected == T(0)) {
      EXPECT_EQ(std::signbit(actual[i]), std::signbit(expected));
    }
  }
}

template <typename T>
void CheckListMinMaxCase(const std::unique_ptr<FunctionRegistry>& func_registry, const char* func_name, size_t len,
                         T lhs, T rhs) {
  SCOPED_TRACE(::testing::Message() << "lhs=" << lhs << ", signbit=" << std::signbit(lhs));
  SCOPED_TRACE(::testing::Message() << "rhs=" << rhs << ", signbit=" << std::signbit(rhs));
  std::vector<std::unique_ptr<ExecNode>> args;
  args.emplace_back(std::make_unique<ConstantListValueNode>(std::vector<T>(len, lhs)));
  args.emplace_back(std::make_unique<ConstantValueNode>(rhs));
  auto node = std::unique_ptr<ExecNode>(new FunctionNode(func_name, std::move(args)));
  ExecEngine engine;
  auto st = engine.Compile(node, func_registry);
  ASSERT_TRUE(st.ok()) << st.ToString();
  RetType result;
  st = engine.Execute(nullptr, &result);
  ASSERT_TRUE(st.ok()) << st.ToString();

  const bool is_min = std::string(func_name) == "ListMin";
  const T expected = is_min ? std::min(lhs, rhs) : std::max(lhs, rhs);
  CheckListMinMaxResult(std::get<std::vector<T>>(result), len, expected);
}

template <typename T>
void CheckListMinMaxValuePairs(const std::unique_ptr<FunctionRegistry>& func_registry, const char* func_name,
                               size_t len, const std::vector<T>& values) {
  for (T lhs : values) {
    for (T rhs : values) {
      ASSERT_NO_FATAL_FAILURE(CheckListMinMaxCase(func_registry, func_name, len, lhs, rhs));
    }
  }
}

template <typename T>
void CheckListMinMaxSpecialValues() {
  const T nan = std::numeric_limits<T>::quiet_NaN();
  const T inf = std::numeric_limits<T>::infinity();
  const std::vector<T> values = {nan, -inf, T(-2), T(-0.0), T(0), T(2), inf};
  std::unique_ptr<FunctionRegistry> func_registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());

  for (const char* func_name : {"ListMin", "ListMax"}) {
    SCOPED_TRACE(func_name);
    // 65 elements exercise both SIMD batches and a scalar tail on common architectures.
    for (size_t len : {static_cast<size_t>(1), static_cast<size_t>(65)}) {
      SCOPED_TRACE(len);
      ASSERT_NO_FATAL_FAILURE(CheckListMinMaxValuePairs(func_registry, func_name, len, values));
    }
  }
}

}  // namespace

TEST(FunctionTest, ListMinMaxF32SpecialValues) { CheckListMinMaxSpecialValues<float>(); }

TEST(FunctionTest, ListMinMaxF64SpecialValues) { CheckListMinMaxSpecialValues<double>(); }
