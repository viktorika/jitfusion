/*
 * @Author: victorika
 * @Date: 2025-01-24 10:40:25
 * @Last Modified by: victorika
 * @Last Modified time: 2026-12-14 13:50:38
 */
#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <type_traits>
#include <variant>
#include <vector>
#include "exec_engine.h"
#include "exec_node.h"
#include "function_registry.h"
#include "gtest/gtest.h"
#include "ir_codegen_context.h"
#include "status.h"
#include "type.h"

using namespace jitfusion;

TEST(BinaryOPTest, NumericAdditionTypesMatchCpp) {
  const std::array<ConstantValueType, 10> values = {
      int8_t{-7},      int16_t{-7},           int32_t{-7},  int64_t{-7}, uint8_t{255},
      uint16_t{65535}, uint32_t{4294967295U}, uint64_t{17}, 7.25F,       7.25};
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  for (const auto& lhs : values) {
    for (const auto& rhs : values) {
      SCOPED_TRACE("variant types " + std::to_string(lhs.index()) + ", " + std::to_string(rhs.index()));
      const RetType expected = std::visit(
          [](const auto& left, const auto& right) -> RetType {
            using Left = std::remove_reference_t<decltype(left)>;
            using Right = std::remove_reference_t<decltype(right)>;
            if constexpr (std::is_arithmetic_v<Left> && std::is_arithmetic_v<Right>) {
              return left + right;
            } else {
              ADD_FAILURE() << "Expected numeric operands";
              return {};
            }
          },
          lhs, rhs);
      std::unique_ptr<ExecNode> node = std::make_unique<BinaryOPNode>(
          BinaryOPType::kAdd, std::make_unique<ConstantValueNode>(lhs), std::make_unique<ConstantValueNode>(rhs));
      ExecEngine engine;
      auto st = engine.Compile(node, registry);
      ASSERT_TRUE(st.ok()) << st.ToString();
      RetType result;
      st = engine.Execute(nullptr, &result);
      ASSERT_TRUE(st.ok()) << st.ToString();
      EXPECT_EQ(result, expected);
    }
  }
}

TEST(BinaryOPTest, AddTest) {
  uint8_t l = 100;
  uint16_t r = 1231;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto l_node = std::unique_ptr<ExecNode>(new ConstantValueNode(l));
  auto r_node = std::unique_ptr<ExecNode>(new ConstantValueNode(r));
  auto op_node = std::unique_ptr<ExecNode>(new BinaryOPNode(BinaryOPType::kAdd, std::move(l_node), std::move(r_node)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<decltype(l + r)>(result), l + r);
}

TEST(BinaryOPTest, SubTest) {
  uint8_t l = 100;
  uint32_t r = 1231;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto l_node = std::unique_ptr<ExecNode>(new ConstantValueNode(l));
  auto r_node = std::unique_ptr<ExecNode>(new ConstantValueNode(r));
  auto op_node = std::unique_ptr<ExecNode>(new BinaryOPNode(BinaryOPType::kSub, std::move(l_node), std::move(r_node)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<uint32_t>(result), l - r);
}

TEST(BinaryOPTest, MulTest) {
  uint8_t l = 100;
  uint64_t r = 1231;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto l_node = std::unique_ptr<ExecNode>(new ConstantValueNode(l));
  auto r_node = std::unique_ptr<ExecNode>(new ConstantValueNode(r));
  auto op_node = std::unique_ptr<ExecNode>(new BinaryOPNode(BinaryOPType::kMul, std::move(l_node), std::move(r_node)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<uint64_t>(result), l * r);
}

TEST(BinaryOPTest, DivTest) {
  uint16_t l = 2000;
  uint32_t r = 12;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto l_node = std::unique_ptr<ExecNode>(new ConstantValueNode(l));
  auto r_node = std::unique_ptr<ExecNode>(new ConstantValueNode(r));
  auto op_node = std::unique_ptr<ExecNode>(new BinaryOPNode(BinaryOPType::kDiv, std::move(l_node), std::move(r_node)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<uint32_t>(result), l / r);
}

TEST(BinaryOPTest, ModTest) {
  uint16_t l = 2000;
  uint64_t r = 12;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto l_node = std::unique_ptr<ExecNode>(new ConstantValueNode(l));
  auto r_node = std::unique_ptr<ExecNode>(new ConstantValueNode(r));
  auto op_node = std::unique_ptr<ExecNode>(new BinaryOPNode(BinaryOPType::kMod, std::move(l_node), std::move(r_node)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<uint64_t>(result), l % r);
}

TEST(BinaryOPTest, LargeTest) {
  uint32_t l = 2000;
  uint64_t r = 12;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto l_node = std::unique_ptr<ExecNode>(new ConstantValueNode(l));
  auto r_node = std::unique_ptr<ExecNode>(new ConstantValueNode(r));
  auto op_node =
      std::unique_ptr<ExecNode>(new BinaryOPNode(BinaryOPType::kLarge, std::move(l_node), std::move(r_node)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(static_cast<bool>(std::get<uint8_t>(result)), l > r);
}

TEST(BinaryOPTest, LargeEqualTest) {
  uint8_t l = 2;
  uint8_t r = 12;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto l_node = std::unique_ptr<ExecNode>(new ConstantValueNode(l));
  auto r_node = std::unique_ptr<ExecNode>(new ConstantValueNode(r));
  auto op_node =
      std::unique_ptr<ExecNode>(new BinaryOPNode(BinaryOPType::kLargeEqual, std::move(l_node), std::move(r_node)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(static_cast<bool>(std::get<uint8_t>(result)), l >= r);
}

TEST(BinaryOPTest, EqualTest) {
  uint16_t l = 2;
  uint16_t r = 12;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto l_node = std::unique_ptr<ExecNode>(new ConstantValueNode(l));
  auto r_node = std::unique_ptr<ExecNode>(new ConstantValueNode(r));
  auto op_node =
      std::unique_ptr<ExecNode>(new BinaryOPNode(BinaryOPType::kEqual, std::move(l_node), std::move(r_node)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(static_cast<bool>(std::get<uint8_t>(result)), l == r);
}

TEST(BinaryOPTest, LessTest) {
  uint32_t l = 2;
  uint32_t r = 12;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto l_node = std::unique_ptr<ExecNode>(new ConstantValueNode(l));
  auto r_node = std::unique_ptr<ExecNode>(new ConstantValueNode(r));
  auto op_node = std::unique_ptr<ExecNode>(new BinaryOPNode(BinaryOPType::kLess, std::move(l_node), std::move(r_node)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(static_cast<bool>(std::get<uint8_t>(result)), l < r);
}

TEST(BinaryOPTest, LessEqualTest) {
  uint32_t l = 2;
  uint32_t r = 12;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto l_node = std::unique_ptr<ExecNode>(new ConstantValueNode(l));
  auto r_node = std::unique_ptr<ExecNode>(new ConstantValueNode(r));
  auto op_node =
      std::unique_ptr<ExecNode>(new BinaryOPNode(BinaryOPType::kLessEqual, std::move(l_node), std::move(r_node)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(static_cast<bool>(std::get<uint8_t>(result)), l <= r);
}

TEST(BinaryOPTest, NotEqualTest) {
  uint64_t l = 2;
  uint64_t r = 12;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto l_node = std::unique_ptr<ExecNode>(new ConstantValueNode(l));
  auto r_node = std::unique_ptr<ExecNode>(new ConstantValueNode(r));
  auto op_node =
      std::unique_ptr<ExecNode>(new BinaryOPNode(BinaryOPType::kNotEqual, std::move(l_node), std::move(r_node)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(static_cast<bool>(std::get<uint8_t>(result)), l != r);
}

TEST(BinaryOPTest, AndTest) {
  uint16_t l = 20000;
  uint8_t r = 119;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto l_node = std::unique_ptr<ExecNode>(new ConstantValueNode(l));
  auto r_node = std::unique_ptr<ExecNode>(new ConstantValueNode(r));
  auto op_node = std::unique_ptr<ExecNode>(new BinaryOPNode(BinaryOPType::kAnd, std::move(l_node), std::move(r_node)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(static_cast<bool>(std::get<uint8_t>(result)), l && r);
}

TEST(BinaryOPTest, OrTest) {
  uint32_t l = 32414132;
  uint16_t r = 64123;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto l_node = std::unique_ptr<ExecNode>(new ConstantValueNode(l));
  auto r_node = std::unique_ptr<ExecNode>(new ConstantValueNode(r));
  auto op_node = std::unique_ptr<ExecNode>(new BinaryOPNode(BinaryOPType::kOr, std::move(l_node), std::move(r_node)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(static_cast<bool>(std::get<uint8_t>(result)), l || r);
}

TEST(BinaryOPTest, BitwiseAndTest) {
  uint64_t l = 32414132;
  uint32_t r = 64123;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto l_node = std::unique_ptr<ExecNode>(new ConstantValueNode(l));
  auto r_node = std::unique_ptr<ExecNode>(new ConstantValueNode(r));
  auto op_node =
      std::unique_ptr<ExecNode>(new BinaryOPNode(BinaryOPType::kBitwiseAnd, std::move(l_node), std::move(r_node)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<uint64_t>(result), l & r);
}

TEST(BinaryOPTest, BitwiseOrTest) {
  uint64_t l = 32414132;
  uint32_t r = 64123;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto l_node = std::unique_ptr<ExecNode>(new ConstantValueNode(l));
  auto r_node = std::unique_ptr<ExecNode>(new ConstantValueNode(r));
  auto op_node =
      std::unique_ptr<ExecNode>(new BinaryOPNode(BinaryOPType::kBitwiseOr, std::move(l_node), std::move(r_node)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<uint64_t>(result), l | r);
}

TEST(BinaryOPTest, BitwiseXorTest) {
  uint64_t l = 32414132;
  uint32_t r = 64123;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto l_node = std::unique_ptr<ExecNode>(new ConstantValueNode(l));
  auto r_node = std::unique_ptr<ExecNode>(new ConstantValueNode(r));
  auto op_node =
      std::unique_ptr<ExecNode>(new BinaryOPNode(BinaryOPType::kBitwiseXor, std::move(l_node), std::move(r_node)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<uint64_t>(result), l ^ r);
}

TEST(BinaryOPTest, BitwiseShiftLeftTest) {
  uint64_t l = 32414132;
  uint32_t r = 3;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto l_node = std::unique_ptr<ExecNode>(new ConstantValueNode(l));
  auto r_node = std::unique_ptr<ExecNode>(new ConstantValueNode(r));
  auto op_node = std::unique_ptr<ExecNode>(
      new BinaryOPNode(BinaryOPType::kBitwiseShiftLeft, std::move(l_node), std::move(r_node)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<uint64_t>(result), l << r);
}

TEST(BinaryOPTest, BitwiseShiftRightTest) {
  uint64_t l = 32414132;
  uint32_t r = 3;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto l_node = std::unique_ptr<ExecNode>(new ConstantValueNode(l));
  auto r_node = std::unique_ptr<ExecNode>(new ConstantValueNode(r));
  auto op_node = std::unique_ptr<ExecNode>(
      new BinaryOPNode(BinaryOPType::kBitwiseShiftRight, std::move(l_node), std::move(r_node)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<uint64_t>(result), l >> r);
}

TEST(BinaryOPTest, BitwiseShiftRightUnsignedHighBitTest) {
  uint32_t l = 0x80000000U;
  uint32_t r = 1;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto l_node = std::unique_ptr<ExecNode>(new ConstantValueNode(l));
  auto r_node = std::unique_ptr<ExecNode>(new ConstantValueNode(r));
  auto op_node = std::unique_ptr<ExecNode>(
      new BinaryOPNode(BinaryOPType::kBitwiseShiftRight, std::move(l_node), std::move(r_node)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<uint32_t>(result), l >> r);  // expect 0x40000000
}

TEST(BinaryOPTest, BitwiseShiftRightUnsignedU64HighBitTest) {
  uint64_t l = 0x8000000000000000ULL;
  uint32_t r = 4;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto l_node = std::unique_ptr<ExecNode>(new ConstantValueNode(l));
  auto r_node = std::unique_ptr<ExecNode>(new ConstantValueNode(r));
  auto op_node = std::unique_ptr<ExecNode>(
      new BinaryOPNode(BinaryOPType::kBitwiseShiftRight, std::move(l_node), std::move(r_node)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<uint64_t>(result), l >> r);  // expect 0x0800000000000000
}

TEST(BinaryOPTest, BitwiseShiftRightSignedNegativeTest) {
  int32_t l = -16;
  int32_t r = 2;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto l_node = std::unique_ptr<ExecNode>(new ConstantValueNode(l));
  auto r_node = std::unique_ptr<ExecNode>(new ConstantValueNode(r));
  auto op_node = std::unique_ptr<ExecNode>(
      new BinaryOPNode(BinaryOPType::kBitwiseShiftRight, std::move(l_node), std::move(r_node)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<int32_t>(result), l >> r);  // expect -4 (sign-preserving)
}

TEST(BinaryOPTest, BitwiseShiftRightRhsDoesNotPromoteTest) {
  uint32_t l = 0x80000000U;
  int64_t r = 1;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto l_node = std::unique_ptr<ExecNode>(new ConstantValueNode(l));
  auto r_node = std::unique_ptr<ExecNode>(new ConstantValueNode(r));
  auto op_node = std::unique_ptr<ExecNode>(
      new BinaryOPNode(BinaryOPType::kBitwiseShiftRight, std::move(l_node), std::move(r_node)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<uint32_t>(result), 0x40000000U);
}

TEST(BinaryOPTest, BitwiseShiftLeftRhsDoesNotPromoteTest) {
  uint8_t l = 0x01;
  int32_t r = 3;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto l_node = std::unique_ptr<ExecNode>(new ConstantValueNode(l));
  auto r_node = std::unique_ptr<ExecNode>(new ConstantValueNode(r));
  auto op_node = std::unique_ptr<ExecNode>(
      new BinaryOPNode(BinaryOPType::kBitwiseShiftLeft, std::move(l_node), std::move(r_node)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<decltype(l << r)>(result), l << r);
}

TEST(BinaryOPTest, StringConcatTest) {
  std::string l = "123";
  std::string r = "456";
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto l_node = std::unique_ptr<ExecNode>(new ConstantValueNode(l));
  auto r_node = std::unique_ptr<ExecNode>(new ConstantValueNode(r));
  auto op_node = std::unique_ptr<ExecNode>(new BinaryOPNode(BinaryOPType::kAdd, std::move(l_node), std::move(r_node)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<std::string>(result), l + r);
}

TEST(BinaryOPTest, StringComparisonRejectsDifferentComparatorReturnType) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  const auto compare = +[](StringStruct, StringStruct) -> int64_t { return -4294967296LL; };
  const auto status = registry->RegisterReadOnlyCFunc(
      {"StringCmp", {ValueType::kString, ValueType::kString}, ValueType::kI64}, reinterpret_cast<void*>(compare), true);
  ASSERT_FALSE(status.ok());
  EXPECT_NE(status.ToString().find("return type must remain i32"), std::string::npos);

  const std::unique_ptr<ExecNode> op =
      std::make_unique<BinaryOPNode>(BinaryOPType::kLess, std::make_unique<ConstantValueNode>(std::string("a")),
                                     std::make_unique<ConstantValueNode>(std::string("b")));
  ExecEngine engine;
  ASSERT_TRUE(engine.Compile(op, registry).ok());
  RetType result;
  ASSERT_TRUE(engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<uint8_t>(result), 1);
}

TEST(BinaryOPTest, StringComparisonUsesIntrinsicComparatorOverride) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  const auto status = registry->RegisterLLVMIntrinicFunc(
      {"StringCmp", {ValueType::kString, ValueType::kString}, ValueType::kI32},
      [](const auto&, const auto&, const auto&, IRCodeGenContext& ctx) -> llvm::Value* {
        return ctx.builder.getInt32(1);
      },
      true);
  ASSERT_TRUE(status.ok());
  const std::unique_ptr<ExecNode> op =
      std::make_unique<BinaryOPNode>(BinaryOPType::kLess, std::make_unique<ConstantValueNode>(std::string("a")),
                                     std::make_unique<ConstantValueNode>(std::string("b")));
  ExecEngine engine;
  ASSERT_TRUE(engine.Compile(op, registry).ok());
  RetType result;
  ASSERT_TRUE(engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<uint8_t>(result), 0);
}

TEST(BinaryOPTest, StringConcatenationUsesIntrinsicKernelOverride) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  ASSERT_TRUE(registry
                  ->RegisterLLVMIntrinicFunc(
                      {"StringConcat", {ValueType::kString, ValueType::kString, ValueType::kPtr}, ValueType::kString},
                      [](const auto&, const auto&, const auto& args, auto&) { return args[1]; }, true)
                  .ok());
  const std::unique_ptr<ExecNode> op =
      std::make_unique<BinaryOPNode>(BinaryOPType::kAdd, std::make_unique<ConstantValueNode>(std::string("a")),
                                     std::make_unique<ConstantValueNode>(std::string("b")));
  ExecEngine engine;
  ASSERT_TRUE(engine.Compile(op, registry).ok());
  RetType result;
  ASSERT_TRUE(engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<std::string>(result), "b");
}

TEST(BinaryOPTest, StringConcatenationRejectsDifferentKernelReturnType) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  const auto concat = +[](StringStruct, StringStruct, void*) -> uint64_t { return 0; };
  const auto status = registry->RegisterReadOnlyCFuncWithExecCtx(
      {"StringConcat", {ValueType::kString, ValueType::kString}, ValueType::kU64}, reinterpret_cast<void*>(concat),
      true);
  ASSERT_FALSE(status.ok());
  EXPECT_NE(status.ToString().find("return type must remain string"), std::string::npos);
  const std::unique_ptr<ExecNode> op =
      std::make_unique<BinaryOPNode>(BinaryOPType::kAdd, std::make_unique<ConstantValueNode>(std::string("a")),
                                     std::make_unique<ConstantValueNode>(std::string("b")));
  ExecEngine engine;
  ASSERT_TRUE(engine.Compile(op, registry).ok());
  RetType result;
  ASSERT_TRUE(engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<std::string>(result), "ab");
}

TEST(BinaryOPTest, LogicalAndStringRejectTest) {
  std::string l = "hello";
  std::string r = "world";
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto l_node = std::unique_ptr<ExecNode>(new ConstantValueNode(l));
  auto r_node = std::unique_ptr<ExecNode>(new ConstantValueNode(r));
  auto op_node = std::unique_ptr<ExecNode>(new BinaryOPNode(BinaryOPType::kAnd, std::move(l_node), std::move(r_node)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  EXPECT_FALSE(st.ok());
  EXPECT_NE(st.ToString().find("logical operator requires numeric operands"), std::string::npos);
}

TEST(BinaryOPTest, LogicalOrStringRejectTest) {
  std::string l = "hello";
  std::string r = "world";
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto l_node = std::unique_ptr<ExecNode>(new ConstantValueNode(l));
  auto r_node = std::unique_ptr<ExecNode>(new ConstantValueNode(r));
  auto op_node = std::unique_ptr<ExecNode>(new BinaryOPNode(BinaryOPType::kOr, std::move(l_node), std::move(r_node)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  EXPECT_FALSE(st.ok());
  EXPECT_NE(st.ToString().find("logical operator requires numeric operands"), std::string::npos);
}

TEST(BinaryOPTest, LogicalAndMixedTypeRejectTest) {
  std::string l = "hello";
  uint32_t r = 42;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto l_node = std::unique_ptr<ExecNode>(new ConstantValueNode(l));
  auto r_node = std::unique_ptr<ExecNode>(new ConstantValueNode(r));
  auto op_node = std::unique_ptr<ExecNode>(new BinaryOPNode(BinaryOPType::kAnd, std::move(l_node), std::move(r_node)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  EXPECT_FALSE(st.ok());
  EXPECT_NE(st.ToString().find("logical operator requires numeric operands"), std::string::npos);
}

TEST(BinaryOPTest, AndFloatTest) {
  float l = 0.0F;
  float r = 1.5F;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto l_node = std::unique_ptr<ExecNode>(new ConstantValueNode(l));
  auto r_node = std::unique_ptr<ExecNode>(new ConstantValueNode(r));
  auto op_node = std::unique_ptr<ExecNode>(new BinaryOPNode(BinaryOPType::kAnd, std::move(l_node), std::move(r_node)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(static_cast<bool>(std::get<uint8_t>(result)), false);
}

TEST(BinaryOPTest, OrFloatTest) {
  double l = 3.14;
  double r = 0.0;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto l_node = std::unique_ptr<ExecNode>(new ConstantValueNode(l));
  auto r_node = std::unique_ptr<ExecNode>(new ConstantValueNode(r));
  auto op_node = std::unique_ptr<ExecNode>(new BinaryOPNode(BinaryOPType::kOr, std::move(l_node), std::move(r_node)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(static_cast<bool>(std::get<uint8_t>(result)), true);
}
