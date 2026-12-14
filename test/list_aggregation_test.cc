/*
 * @Author: victorika
 * @Date: 2026-04-16 11:22:31
 * @Last Modified by: victorika
 * @Last Modified time: 2026-12-10 19:17:27
 */
#include <cmath>
#include <cstdint>
#include <limits>
#include <memory>
#include <numeric>
#include "exec_engine.h"
#include "exec_node.h"
#include "function_registry.h"
#include "gtest/gtest.h"
#include "status.h"
#include "type.h"

using namespace jitfusion;

namespace {

template <typename T, typename SumType>
void CheckIntegerSumCase(const std::unique_ptr<FunctionRegistry>& registry, const std::vector<T>& data,
                         SumType expected) {
  std::vector<std::unique_ptr<ExecNode>> args;
  args.emplace_back(std::make_unique<ConstantListValueNode>(data));
  std::unique_ptr<ExecNode> node = std::make_unique<FunctionNode>("Sum", std::move(args));
  ExecEngine engine;
  auto status = engine.Compile(node, registry);
  ASSERT_TRUE(status.ok()) << status.ToString();
  RetType result;
  status = engine.Execute(nullptr, &result);
  ASSERT_TRUE(status.ok()) << status.ToString();
  EXPECT_EQ(std::get<SumType>(result), expected);
}

template <typename T>
void CheckMinMaxCase(const std::unique_ptr<FunctionRegistry>& registry, const char* function,
                     const std::vector<T>& data, T expected) {
  SCOPED_TRACE(function);
  std::vector<std::unique_ptr<ExecNode>> args;
  args.emplace_back(std::make_unique<ConstantListValueNode>(data));
  std::unique_ptr<ExecNode> node = std::make_unique<FunctionNode>(function, std::move(args));
  ExecEngine engine;
  auto status = engine.Compile(node, registry);
  ASSERT_TRUE(status.ok()) << status.ToString();
  RetType result;
  status = engine.Execute(nullptr, &result);
  ASSERT_TRUE(status.ok()) << status.ToString();
  const T actual = std::get<T>(result);
  if (std::isnan(expected)) {
    EXPECT_TRUE(std::isnan(actual));
    return;
  }
  EXPECT_EQ(actual, expected);
  EXPECT_EQ(std::signbit(actual), std::signbit(expected));
}

template <typename T>
void CheckMinMaxSpecialValues() {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  const T nan = std::numeric_limits<T>::quiet_NaN();
  const T inf = std::numeric_limits<T>::infinity();
  for (const auto* function : {"Min", "Max"}) {
    SCOPED_TRACE(function);
    ASSERT_NO_FATAL_FAILURE(CheckMinMaxCase(registry, function, std::vector<T>{}, T{0}));
    ASSERT_NO_FATAL_FAILURE(CheckMinMaxCase(registry, function, std::vector<T>{nan, T{1}}, nan));
    ASSERT_NO_FATAL_FAILURE(CheckMinMaxCase(registry, function, std::vector<T>{T{1}, nan}, T{1}));
    ASSERT_NO_FATAL_FAILURE(CheckMinMaxCase(registry, function, std::vector<T>{nan, nan}, nan));
    ASSERT_NO_FATAL_FAILURE(CheckMinMaxCase(registry, function, std::vector<T>{T{0}, -T{0}}, T{0}));
    ASSERT_NO_FATAL_FAILURE(CheckMinMaxCase(registry, function, std::vector<T>{-T{0}, T{0}}, -T{0}));
  }
  ASSERT_NO_FATAL_FAILURE(CheckMinMaxCase(registry, "Min", std::vector<T>{T{1}, nan, T{2}}, T{1}));
  ASSERT_NO_FATAL_FAILURE(CheckMinMaxCase(registry, "Max", std::vector<T>{T{1}, nan, T{2}}, T{2}));
  ASSERT_NO_FATAL_FAILURE(CheckMinMaxCase(registry, "Min", std::vector<T>{inf, T{1}, -inf}, -inf));
  ASSERT_NO_FATAL_FAILURE(CheckMinMaxCase(registry, "Max", std::vector<T>{-inf, T{1}, inf}, inf));
}

}  // namespace

TEST(FunctionTest, MinMaxF32SpecialValues) { CheckMinMaxSpecialValues<float>(); }

TEST(FunctionTest, MinMaxF64SpecialValues) { CheckMinMaxSpecialValues<double>(); }

TEST(FunctionTest, SumTest1) {
  std::vector<uint8_t> data = {1, 2, 10, 11};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("Sum", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  uint64_t expect = std::accumulate(data.begin(), data.end(), 0);
  EXPECT_EQ(std::get<uint64_t>(result), expect);
}

TEST(FunctionTest, SumTest2) {
  std::vector<float> data = {1.2F, 2.3F, 10.12321F, 11.32423432F};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("Sum", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<double>(result), std::accumulate(data.begin(), data.end(), 0.0));
}

TEST(FunctionTest, SumI64ValidBoundarySums) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  const int64_t min = std::numeric_limits<int64_t>::min();
  const int64_t max = std::numeric_limits<int64_t>::max();
  ASSERT_NO_FATAL_FAILURE(CheckIntegerSumCase(registry, std::vector<int64_t>{max - 1, 1}, max));
  ASSERT_NO_FATAL_FAILURE(CheckIntegerSumCase(registry, std::vector<int64_t>{min + 1, -1}, min));
  ASSERT_NO_FATAL_FAILURE(CheckIntegerSumCase(registry, std::vector<int64_t>{max, -1, 1}, max));
  ASSERT_NO_FATAL_FAILURE(CheckIntegerSumCase(registry, std::vector<int64_t>{min, 1, -1}, min));
  ASSERT_NO_FATAL_FAILURE(CheckIntegerSumCase(registry, std::vector<int64_t>{min, max}, int64_t{-1}));
}

TEST(FunctionTest, SumU64ModuloWraparound) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  const uint64_t max = std::numeric_limits<uint64_t>::max();
  ASSERT_NO_FATAL_FAILURE(CheckIntegerSumCase(registry, std::vector<uint64_t>{max - 1, 1}, max));
  ASSERT_NO_FATAL_FAILURE(CheckIntegerSumCase(registry, std::vector<uint64_t>{max, 1}, uint64_t{0}));
  ASSERT_NO_FATAL_FAILURE(CheckIntegerSumCase(registry, std::vector<uint64_t>{max, 1, 7}, uint64_t{7}));
  ASSERT_NO_FATAL_FAILURE(CheckIntegerSumCase(registry, std::vector<uint64_t>{max, max}, max - 1));
}

TEST(FunctionTest, MaxTest1) {
  std::vector<uint8_t> data = {1, 2, 11, 10};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("Max", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<uint8_t>(result), 11);
}

TEST(FunctionTest, MaxTest2) {
  std::vector<uint32_t> data = {1, 22131321, 11, 10};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("Max", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<uint32_t>(result), 22131321U);
}

TEST(FunctionTest, MaxTest3) {
  std::vector<float> data = {1.2F, 2.3F, 10.12321F, 11.32423432F};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("Max", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<float>(result), 11.32423432F);
}

TEST(FunctionTest, MinTest1) {
  std::vector<uint8_t> data = {1, 2, 11, 10};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("Min", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<uint8_t>(result), 1);
}

TEST(FunctionTest, MinTest2) {
  std::vector<uint32_t> data = {12, 22131321, 11, 10};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("Min", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<uint32_t>(result), 10U);
}

TEST(FunctionTest, MinTest3) {
  std::vector<float> data = {11.2F, 2.3F, 10.12321F, 11.32423432F};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("Min", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<float>(result), 2.3F);
}

TEST(FunctionTest, MaxEmptyListTest) {
  std::vector<int32_t> data = {};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("Max", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<int32_t>(result), 0);
}

TEST(FunctionTest, MinEmptyListTest) {
  std::vector<int32_t> data = {};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("Min", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<int32_t>(result), 0);
}

TEST(FunctionTest, MaxEmptyListFloatTest) {
  std::vector<float> data = {};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("Max", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<float>(result), 0.0F);
}

TEST(FunctionTest, MinEmptyListFloatTest) {
  std::vector<float> data = {};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("Min", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<float>(result), 0.0F);
}

TEST(FunctionTest, CountDistinctTest1) {
  std::vector<float> data = {1.1, 2.2, 1.1, 3.3, 3.3, 4.4};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("CountDistinct", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<uint64_t>(result), 4U);
}

TEST(FunctionTest, CountDistinctTest2) {
  std::vector<int64_t> data = {-1, -1, -2, -2, 100, 100};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("CountDistinct", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<uint64_t>(result), 3U);
}

TEST(FunctionTest, CountDistinctTest3) {
  std::vector<double> data = {1.1, 2.2, 1.1, 3.3, 3.3, 4.4};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("CountDistinct", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<uint64_t>(result), 4U);
}

TEST(FunctionTest, CountBitsTest1) {
  std::vector<uint8_t> data = {0xFF, 0x1, 0x2, 0x5};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("CountBits", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<uint64_t>(result), 12U);
}

TEST(FunctionTest, AvgTest1) {
  std::vector<uint8_t> data = {1, 2, 3, 4};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("Avg", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_DOUBLE_EQ(std::get<double>(result), 2.5);
}

TEST(FunctionTest, AvgTest2) {
  std::vector<float> data = {1.0F, 2.0F, 3.0F, 4.0F, 5.0F};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("Avg", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_DOUBLE_EQ(std::get<double>(result), 3.0);
}

TEST(FunctionTest, AvgTest3) {
  std::vector<int32_t> data = {-10, 10, -20, 20};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("Avg", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_DOUBLE_EQ(std::get<double>(result), 0.0);
}

TEST(FunctionTest, MedianTest1) {
  std::vector<uint32_t> data = {5, 1, 3, 2, 4};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("Median", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_DOUBLE_EQ(std::get<double>(result), 3.0);
}

TEST(FunctionTest, MedianTest2) {
  std::vector<int32_t> data = {4, 1, 3, 2};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("Median", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_DOUBLE_EQ(std::get<double>(result), 2.5);
}

TEST(FunctionTest, MedianTest3) {
  std::vector<float> data = {1.5F, 3.5F, 2.5F};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("Median", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_DOUBLE_EQ(std::get<double>(result), 2.5);
}

TEST(FunctionTest, SortedMedianTest1) {
  std::vector<uint32_t> data = {1, 2, 3, 4, 5};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("SortedMedian", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_DOUBLE_EQ(std::get<double>(result), 3.0);
}

TEST(FunctionTest, SortedMedianTest2) {
  std::vector<int32_t> data = {1, 2, 3, 4};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("SortedMedian", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_DOUBLE_EQ(std::get<double>(result), 2.5);
}

TEST(FunctionTest, SortedMedianTest3) {
  std::vector<double> data = {42.0};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("SortedMedian", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_DOUBLE_EQ(std::get<double>(result), 42.0);
}

namespace {

template <typename T>
void CheckMedianCase(const std::unique_ptr<FunctionRegistry>& registry, const char* func_name,
                     const std::vector<T>& data, double expected) {
  std::vector<std::unique_ptr<ExecNode>> args;
  args.emplace_back(std::make_unique<ConstantListValueNode>(data));
  auto node = std::unique_ptr<ExecNode>(new FunctionNode(func_name, std::move(args)));
  ExecEngine engine;
  auto st = engine.Compile(node, registry);
  ASSERT_TRUE(st.ok()) << st.ToString();
  RetType result;
  st = engine.Execute(nullptr, &result);
  ASSERT_TRUE(st.ok()) << st.ToString();
  const double actual = std::get<double>(result);
  if (std::isnan(expected)) {
    EXPECT_TRUE(std::isnan(actual));
  } else {
    EXPECT_EQ(actual, expected);
  }
}

template <typename T>
void CheckMedianNaNAtEachPosition(const std::unique_ptr<FunctionRegistry>& registry, const std::vector<T>& data) {
  const T nan = std::numeric_limits<T>::quiet_NaN();
  for (size_t i = 0; i < data.size(); ++i) {
    SCOPED_TRACE(::testing::Message() << "len=" << data.size() << ", NaN index=" << i);
    auto with_nan = data;
    with_nan[i] = nan;
    ASSERT_NO_FATAL_FAILURE(CheckMedianCase(registry, "Median", with_nan, nan));
  }
}

template <typename T>
void CheckMedianNaNBoundaryCases(const std::unique_ptr<FunctionRegistry>& registry, const char* func_name) {
  SCOPED_TRACE(func_name);
  const T nan = std::numeric_limits<T>::quiet_NaN();
  ASSERT_NO_FATAL_FAILURE(CheckMedianCase(registry, func_name, std::vector<T>{}, 0.0));
  ASSERT_NO_FATAL_FAILURE(CheckMedianCase(registry, func_name, std::vector<T>{nan}, nan));
  ASSERT_NO_FATAL_FAILURE(CheckMedianCase(registry, func_name, std::vector<T>{nan, nan, nan}, nan));
  ASSERT_NO_FATAL_FAILURE(CheckMedianCase(registry, func_name, std::vector<T>{T(1), T(2), T(3), nan}, nan));
  ASSERT_NO_FATAL_FAILURE(CheckMedianCase(registry, func_name, std::vector<T>{T(1), T(2), T(3), T(4), nan}, nan));
}

template <typename T>
void CheckMedianFiniteResults(const std::unique_ptr<FunctionRegistry>& registry) {
  ASSERT_NO_FATAL_FAILURE(CheckMedianCase(registry, "Median", std::vector<T>{T(3), T(1), T(2)}, 2.0));
  ASSERT_NO_FATAL_FAILURE(CheckMedianCase(registry, "Median", std::vector<T>{T(4), T(1), T(3), T(2)}, 2.5));
  ASSERT_NO_FATAL_FAILURE(CheckMedianCase(registry, "SortedMedian", std::vector<T>{T(1), T(2), T(3)}, 2.0));
  ASSERT_NO_FATAL_FAILURE(CheckMedianCase(registry, "SortedMedian", std::vector<T>{T(1), T(2), T(3), T(4)}, 2.5));
}

template <typename T>
void CheckMedianNaNPropagation() {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  ASSERT_NO_FATAL_FAILURE(CheckMedianNaNAtEachPosition(registry, std::vector<T>{T(5), T(1), T(4), T(2), T(3)}));
  ASSERT_NO_FATAL_FAILURE(CheckMedianNaNAtEachPosition(registry, std::vector<T>{T(4), T(1), T(3), T(2)}));
  ASSERT_NO_FATAL_FAILURE(CheckMedianNaNBoundaryCases<T>(registry, "Median"));
  ASSERT_NO_FATAL_FAILURE(CheckMedianNaNBoundaryCases<T>(registry, "SortedMedian"));
  ASSERT_NO_FATAL_FAILURE(CheckMedianFiniteResults<T>(registry));
}

}  // namespace

TEST(FunctionTest, MedianF32NaNPropagation) { CheckMedianNaNPropagation<float>(); }

TEST(FunctionTest, MedianF64NaNPropagation) { CheckMedianNaNPropagation<double>(); }

TEST(FunctionTest, MedianF64MidpointAvoidsOverflowAndUnderflow) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  const double tiny = std::numeric_limits<double>::denorm_min();
  for (const char* function : {"Median", "SortedMedian"}) {
    SCOPED_TRACE(function);
    ASSERT_NO_FATAL_FAILURE(CheckMedianCase(registry, function, std::vector<double>{1e308, 1e308}, 1e308));
    ASSERT_NO_FATAL_FAILURE(CheckMedianCase(registry, function, std::vector<double>{-1e308, -1e308}, -1e308));
    ASSERT_NO_FATAL_FAILURE(CheckMedianCase(registry, function, std::vector<double>{tiny, tiny}, tiny));
  }
}

TEST(FunctionTest, MedianI64LimitsUseDoubleArithmetic) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  const int64_t min = std::numeric_limits<int64_t>::min();
  const int64_t max = std::numeric_limits<int64_t>::max();
  for (const char* function : {"Median", "SortedMedian"}) {
    SCOPED_TRACE(function);
    ASSERT_NO_FATAL_FAILURE(
        CheckMedianCase(registry, function, std::vector<int64_t>{max, max}, static_cast<double>(max)));
    ASSERT_NO_FATAL_FAILURE(
        CheckMedianCase(registry, function, std::vector<int64_t>{min, min}, static_cast<double>(min)));
    // Conversion rounds INT64_MAX to 2^63, so averaging with INT64_MIN gives zero.
    ASSERT_NO_FATAL_FAILURE(CheckMedianCase(registry, function, std::vector<int64_t>{min, max}, 0.0));
    ASSERT_NO_FATAL_FAILURE(CheckMedianCase(registry, function, std::vector<int64_t>{max}, static_cast<double>(max)));
  }
}

TEST(FunctionTest, MedianU64LimitsUseDoubleArithmetic) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  const uint64_t max = std::numeric_limits<uint64_t>::max();
  for (const char* function : {"Median", "SortedMedian"}) {
    SCOPED_TRACE(function);
    ASSERT_NO_FATAL_FAILURE(
        CheckMedianCase(registry, function, std::vector<uint64_t>{max, max}, static_cast<double>(max)));
    ASSERT_NO_FATAL_FAILURE(CheckMedianCase(registry, function, std::vector<uint64_t>{max}, static_cast<double>(max)));
  }
}
