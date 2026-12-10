/*
 * @Author: victorika
 * @Date: 2026-04-16 11:22:31
 * @Last Modified by: victorika
 * @Last Modified time: 2026-12-10 17:45:53
 */
#include <cstddef>
#include <cstdint>
#include <memory>
#include <numeric>
#include <string>
#include <utility>
#include <variant>
#include <vector>
#include "exec_engine.h"
#include "exec_node.h"
#include "function_registry.h"
#include "gtest/gtest.h"
#include "status.h"
#include "type.h"

using namespace jitfusion;

TEST(FunctionTest, IfLargeTest1) {
  std::vector<int8_t> data = {1, 2, 3, 4, 5};
  int8_t cmp_value = 3;
  int8_t fill_value = 100;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  auto cmp_value_node = std::unique_ptr<ExecNode>(new ConstantValueNode(cmp_value));
  auto fill_value_node = std::unique_ptr<ExecNode>(new ConstantValueNode(fill_value));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  args_list.emplace_back(std::move(cmp_value_node));
  args_list.emplace_back(std::move(fill_value_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("IfLarge", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<int8_t> expect = {1, 2, 3, 100, 100};
  EXPECT_EQ(std::get<std::vector<int8_t>>(result), expect);
}

TEST(FunctionTest, IfLargeTest2) {
  std::vector<uint32_t> data = {1, 2, 3, 4, 5};
  uint32_t cmp_value = 3;
  uint32_t fill_value = 100;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  auto cmp_value_node = std::unique_ptr<ExecNode>(new ConstantValueNode(cmp_value));
  auto fill_value_node = std::unique_ptr<ExecNode>(new ConstantValueNode(fill_value));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  args_list.emplace_back(std::move(cmp_value_node));
  args_list.emplace_back(std::move(fill_value_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("IfLarge", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<uint32_t> expect = {1, 2, 3, 100, 100};
  EXPECT_EQ(std::get<std::vector<uint32_t>>(result), expect);
}

TEST(FunctionTest, IfLargeTest3) {
  std::vector<float> data = {1, 2, 3, 4, 5};
  float cmp_value = 3;
  float fill_value = 100;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  auto cmp_value_node = std::unique_ptr<ExecNode>(new ConstantValueNode(cmp_value));
  auto fill_value_node = std::unique_ptr<ExecNode>(new ConstantValueNode(fill_value));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  args_list.emplace_back(std::move(cmp_value_node));
  args_list.emplace_back(std::move(fill_value_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("IfLarge", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<float> expect = {1, 2, 3, 100, 100};
  EXPECT_EQ(std::get<std::vector<float>>(result), expect);
}

TEST(FunctionTest, IfLargeEqualTest) {
  std::vector<int8_t> data = {1, 2, 3, 4, 5};
  int8_t cmp_value = 3;
  int8_t fill_value = 100;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  auto cmp_value_node = std::unique_ptr<ExecNode>(new ConstantValueNode(cmp_value));
  auto fill_value_node = std::unique_ptr<ExecNode>(new ConstantValueNode(fill_value));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  args_list.emplace_back(std::move(cmp_value_node));
  args_list.emplace_back(std::move(fill_value_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("IfLargeEqual", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<int8_t> expect = {1, 2, 100, 100, 100};
  EXPECT_EQ(std::get<std::vector<int8_t>>(result), expect);
}

TEST(FunctionTest, IfEqualTest) {
  std::vector<int8_t> data = {1, 2, 3, 4, 5};
  int8_t cmp_value = 3;
  int8_t fill_value = 100;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  auto cmp_value_node = std::unique_ptr<ExecNode>(new ConstantValueNode(cmp_value));
  auto fill_value_node = std::unique_ptr<ExecNode>(new ConstantValueNode(fill_value));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  args_list.emplace_back(std::move(cmp_value_node));
  args_list.emplace_back(std::move(fill_value_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("IfEqual", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<int8_t> expect = {1, 2, 100, 4, 5};
  EXPECT_EQ(std::get<std::vector<int8_t>>(result), expect);
}

TEST(FunctionTest, IfELessTest) {
  std::vector<uint64_t> data = {1, 2, 3, 4, 5};
  uint64_t cmp_value = 3;
  uint64_t fill_value = 100;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  auto cmp_value_node = std::unique_ptr<ExecNode>(new ConstantValueNode(cmp_value));
  auto fill_value_node = std::unique_ptr<ExecNode>(new ConstantValueNode(fill_value));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  args_list.emplace_back(std::move(cmp_value_node));
  args_list.emplace_back(std::move(fill_value_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("IfLess", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<uint64_t> expect = {100, 100, 3, 4, 5};
  EXPECT_EQ(std::get<std::vector<uint64_t>>(result), expect);
}

TEST(FunctionTest, IfELessEqualTest) {
  std::vector<double> data = {1, 2, 3, 4, 5};
  double cmp_value = 3;
  double fill_value = 100;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  auto cmp_value_node = std::unique_ptr<ExecNode>(new ConstantValueNode(cmp_value));
  auto fill_value_node = std::unique_ptr<ExecNode>(new ConstantValueNode(fill_value));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  args_list.emplace_back(std::move(cmp_value_node));
  args_list.emplace_back(std::move(fill_value_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("IfLessEqual", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<double> expect = {100, 100, 100, 4, 5};
  EXPECT_EQ(std::get<std::vector<double>>(result), expect);
}

TEST(FunctionTest, IfNotEqualTest) {
  std::vector<double> data = {1, 2, 3, 4, 5};
  double cmp_value = 3;
  double fill_value = 100;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  auto cmp_value_node = std::unique_ptr<ExecNode>(new ConstantValueNode(cmp_value));
  auto fill_value_node = std::unique_ptr<ExecNode>(new ConstantValueNode(fill_value));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  args_list.emplace_back(std::move(cmp_value_node));
  args_list.emplace_back(std::move(fill_value_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("IfNotEqual", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<double> expect = {100, 100, 3, 100, 100};
  EXPECT_EQ(std::get<std::vector<double>>(result), expect);
}

TEST(FunctionTest, IfByBitmapTest1) {
  std::vector<uint8_t> bitmap = {0xFF, 0x1, 0x2, 0x5};
  std::vector<int32_t> lhs = {1,  2,  3,  4,  5,  6,  7,  8,  9,  10, 11, 12, 13, 14, 15, 16,
                              17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32};
  int32_t rhs = 100;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto bitmap_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(bitmap));
  auto lhs_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(lhs));
  auto rhs_node = std::unique_ptr<ExecNode>(new ConstantValueNode(rhs));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(bitmap_node));
  args_list.emplace_back(std::move(lhs_node));
  args_list.emplace_back(std::move(rhs_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("IfByBitmap", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<int32_t> expect = {1,   2,  3,   4,   5,   6,   7,   8,   9,  100, 100, 100, 100, 100, 100, 100,
                                 100, 18, 100, 100, 100, 100, 100, 100, 25, 100, 27,  100, 100, 100, 100, 100};
  EXPECT_EQ(std::get<std::vector<int32_t>>(result), expect);
}

TEST(FunctionTest, IfByBitmapTest2) {
  std::vector<uint8_t> bitmap = {0xFF, 0x1, 0x2, 0x5};
  double lhs = 100;
  std::vector<double> rhs = {1,  2,  3,  4,  5,  6,  7,  8,  9,  10, 11, 12, 13, 14, 15, 16,
                             17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32};

  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto bitmap_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(bitmap));
  auto lhs_node = std::unique_ptr<ExecNode>(new ConstantValueNode(lhs));
  auto rhs_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(rhs));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(bitmap_node));
  args_list.emplace_back(std::move(lhs_node));
  args_list.emplace_back(std::move(rhs_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("IfByBitmap", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<double> expect = {100, 100, 100, 100, 100, 100, 100, 100, 100, 10, 11,  12, 13, 14, 15, 16,
                                17,  100, 19,  20,  21,  22,  23,  24,  100, 26, 100, 28, 29, 30, 31, 32};
  EXPECT_EQ(std::get<std::vector<double>>(result), expect);
}

TEST(FunctionTest, IfByBitmapTest3) {
  std::vector<uint8_t> bitmap = {0xFF, 0x1, 0x2, 0x5};
  std::vector<int8_t> lhs = {-1,  -2,  -3,  -4,  -5,  -6,  -7,  -8,  -9,  -10, -11, -12, -13, -14, -15, -16,
                             -17, -18, -19, -20, -21, -22, -23, -24, -25, -26, -27, -28, -29, -30, -31, -32};
  std::vector<int8_t> rhs = {1,  2,  3,  4,  5,  6,  7,  8,  9,  10, 11, 12, 13, 14, 15, 16,
                             17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32};

  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto bitmap_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(bitmap));
  auto lhs_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(lhs));
  auto rhs_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(rhs));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(bitmap_node));
  args_list.emplace_back(std::move(lhs_node));
  args_list.emplace_back(std::move(rhs_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("IfByBitmap", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<int8_t> expect = {-1, -2,  -3, -4, -5, -6, -7, -8, -9,  10, 11,  12, 13, 14, 15, 16,
                                17, -18, 19, 20, 21, 22, 23, 24, -25, 26, -27, 28, 29, 30, 31, 32};
  EXPECT_EQ(std::get<std::vector<int8_t>>(result), expect);
}

namespace {

template <typename T>
class IfByBitmapTypeTest : public ::testing::Test {
 protected:
  static constexpr size_t kLength = 19;
  const std::vector<uint8_t> bitmap_{0xA5, 0x5A, 0x05};

  std::vector<T> Expected(const std::vector<T>& lhs, const std::vector<T>& rhs) const {
    std::vector<T> expected(kLength);
    for (size_t i = 0; i < kLength; ++i) {
      expected[i] = ((bitmap_[i / 8] >> (i % 8)) & 1U) ? lhs[i] : rhs[i];
    }
    return expected;
  }

  void Check(std::unique_ptr<ExecNode> lhs, std::unique_ptr<ExecNode> rhs, const std::vector<T>& expected) {
    std::unique_ptr<FunctionRegistry> registry;
    ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
    std::vector<std::unique_ptr<ExecNode>> args;
    args.emplace_back(std::make_unique<ConstantListValueNode>(bitmap_));
    args.emplace_back(std::move(lhs));
    args.emplace_back(std::move(rhs));
    std::unique_ptr<ExecNode> node = std::make_unique<FunctionNode>("IfByBitmap", std::move(args));
    ExecEngine engine;
    auto status = engine.Compile(node, registry);
    ASSERT_TRUE(status.ok()) << status.ToString();
    RetType result;
    status = engine.Execute(nullptr, &result);
    ASSERT_TRUE(status.ok()) << status.ToString();
    ASSERT_TRUE(std::holds_alternative<std::vector<T>>(result));
    EXPECT_EQ(std::get<std::vector<T>>(result), expected);
  }
};

using IfByBitmapTypes =
    ::testing::Types<uint8_t, uint16_t, uint32_t, uint64_t, int8_t, int16_t, int32_t, int64_t, float, double>;
TYPED_TEST_SUITE(IfByBitmapTypeTest, IfByBitmapTypes);

TYPED_TEST(IfByBitmapTypeTest, ListScalar) {
  std::vector<TypeParam> lhs(this->kLength);
  std::iota(lhs.begin(), lhs.end(), TypeParam{10});
  const TypeParam rhs = 7;
  this->Check(std::make_unique<ConstantListValueNode>(lhs), std::make_unique<ConstantValueNode>(rhs),
              this->Expected(lhs, std::vector<TypeParam>(this->kLength, rhs)));
}

TYPED_TEST(IfByBitmapTypeTest, ScalarList) {
  const TypeParam lhs = 7;
  std::vector<TypeParam> rhs(this->kLength);
  std::iota(rhs.begin(), rhs.end(), TypeParam{10});
  this->Check(std::make_unique<ConstantValueNode>(lhs), std::make_unique<ConstantListValueNode>(rhs),
              this->Expected(std::vector<TypeParam>(this->kLength, lhs), rhs));
}

TYPED_TEST(IfByBitmapTypeTest, ListList) {
  std::vector<TypeParam> lhs(this->kLength);
  std::vector<TypeParam> rhs(this->kLength);
  std::iota(lhs.begin(), lhs.end(), TypeParam{10});
  std::iota(rhs.begin(), rhs.end(), TypeParam{40});
  this->Check(std::make_unique<ConstantListValueNode>(lhs), std::make_unique<ConstantListValueNode>(rhs),
              this->Expected(lhs, rhs));
}

}  // namespace

TEST(FunctionTest, IfByBitmapRejectsU64ScalarForU32List) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  std::vector<std::unique_ptr<ExecNode>> args;
  args.emplace_back(std::make_unique<ConstantListValueNode>(std::vector<uint8_t>{1}));
  args.emplace_back(std::make_unique<ConstantValueNode>((uint64_t{1} << 32) + 7));
  args.emplace_back(std::make_unique<ConstantListValueNode>(std::vector<uint32_t>{10}));
  std::unique_ptr<ExecNode> node = std::make_unique<FunctionNode>("IfByBitmap", std::move(args));
  ExecEngine engine;
  const auto status = engine.Compile(node, registry);
  ASSERT_FALSE(status.ok());
  EXPECT_NE(status.ToString().find("IfByBitmap(u8list, u64, u32list) not found"), std::string::npos)
      << status.ToString();
}
