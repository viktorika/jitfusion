/*
 * @Author: victorika
 * @Date: 2026-05-09 14:40:12
 * @Last Modified by: victorika
 * @Last Modified time: 2026-05-09 14:40:12
 */
#include <cmath>
#include <limits>
#include "gtest/gtest.h"
#include "test_helper.h"

using athena::AthenaExpression;
using athena::FunctionRegistry;
using athena::FunctionRegistryFactory;
using athena::FunctionSignature;
using athena::RetType;
using athena::ValueType;
using test::LoadF32;
using test::LoadU32;

namespace {

template <typename T>
void CheckCppResult(const std::unique_ptr<FunctionRegistry>& registry, const std::string& code, T expected) {
  SCOPED_TRACE(code);
  AthenaExpression expression;
  auto st = expression.Compile(code + ";", registry);
  ASSERT_TRUE(st.ok()) << st.ToString();
  RetType result;
  st = expression.Execute(nullptr, &result);
  ASSERT_TRUE(st.ok()) << st.ToString();
  ASSERT_TRUE(std::holds_alternative<T>(result));
  EXPECT_EQ(std::get<T>(result), expected);
}

}  // namespace

TEST(UnaryOperatorTest, SmallIntegerPromotionsMatchCpp) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  ASSERT_NO_FATAL_FAILURE(CheckCppResult(registry, "+12i8", +int8_t{12}));
  ASSERT_NO_FATAL_FAILURE(CheckCppResult(registry, "-12i8", -int8_t{12}));
  ASSERT_NO_FATAL_FAILURE(CheckCppResult(registry, "~12i8", ~int8_t{12}));
  ASSERT_NO_FATAL_FAILURE(CheckCppResult(registry, "+255u8", +uint8_t{255}));
  ASSERT_NO_FATAL_FAILURE(CheckCppResult(registry, "-255u8", -uint8_t{255}));
  ASSERT_NO_FATAL_FAILURE(CheckCppResult(registry, "~255u8", ~uint8_t{255}));
  ASSERT_NO_FATAL_FAILURE(CheckCppResult(registry, "+32767i16", +int16_t{32767}));
  ASSERT_NO_FATAL_FAILURE(CheckCppResult(registry, "-32767i16", -int16_t{32767}));
  ASSERT_NO_FATAL_FAILURE(CheckCppResult(registry, "~32767i16", ~int16_t{32767}));
  ASSERT_NO_FATAL_FAILURE(CheckCppResult(registry, "+65535u16", +uint16_t{65535}));
  ASSERT_NO_FATAL_FAILURE(CheckCppResult(registry, "-65535u16", -uint16_t{65535}));
  ASSERT_NO_FATAL_FAILURE(CheckCppResult(registry, "~65535u16", ~uint16_t{65535}));
}

TEST(UnaryOperatorTest, VariableAndFunctionResultPromotionsMatchCpp) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  ASSERT_NO_FATAL_FAILURE(CheckCppResult(registry, "x = 255u8; +x", +uint8_t{255}));
  ASSERT_NO_FATAL_FAILURE(CheckCppResult(registry, "x = 255u8; ~x", ~uint8_t{255}));
  ASSERT_NO_FATAL_FAILURE(CheckCppResult(registry, "x = 12i8; -x", -int8_t{12}));
  ASSERT_NO_FATAL_FAILURE(CheckCppResult(registry, "+GetAt([255u8], 0u32)", +uint8_t{255}));
  ASSERT_NO_FATAL_FAILURE(CheckCppResult(registry, "~GetAt([255u8], 0u32)", ~uint8_t{255}));
}

TEST(BinaryOperatorTest, SmallIntegerArithmeticAndBitwisePromotionsMatchCpp) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  ASSERT_NO_FATAL_FAILURE(CheckCppResult(registry, "127i8 + 1i8", int8_t{127} + int8_t{1}));
  ASSERT_NO_FATAL_FAILURE(CheckCppResult(registry, "0u8 - 1u8", uint8_t{0} - uint8_t{1}));
  ASSERT_NO_FATAL_FAILURE(CheckCppResult(registry, "255u8 * 255u8", uint8_t{255} * uint8_t{255}));
  ASSERT_NO_FATAL_FAILURE(CheckCppResult(registry, "255u8 / 2u8", uint8_t{255} / uint8_t{2}));
  ASSERT_NO_FATAL_FAILURE(CheckCppResult(registry, "255u8 % 2u8", uint8_t{255} % uint8_t{2}));
  ASSERT_NO_FATAL_FAILURE(CheckCppResult(registry, "12i8 & 255u8", int8_t{12} & uint8_t{255}));
  ASSERT_NO_FATAL_FAILURE(CheckCppResult(registry, "12i8 | 255u8", int8_t{12} | uint8_t{255}));
  ASSERT_NO_FATAL_FAILURE(CheckCppResult(registry, "12i8 ^ 255u8", int8_t{12} ^ uint8_t{255}));
}

TEST(BinaryOperatorTest, MixedSignednessUsesCppCommonType) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  ASSERT_NO_FATAL_FAILURE(CheckCppResult(registry, "-1i8 + 255u8", int8_t{-1} + uint8_t{255}));
  ASSERT_NO_FATAL_FAILURE(CheckCppResult(registry, "-1i32 + 1u32", int32_t{-1} + uint32_t{1}));
  ASSERT_NO_FATAL_FAILURE(CheckCppResult(registry, "-1i64 + 4294967295u32", int64_t{-1} + uint32_t{4294967295U}));
  ASSERT_NO_FATAL_FAILURE(CheckCppResult(registry, "-1i64 + 1u64", int64_t{-1} + uint64_t{1}));
  ASSERT_NO_FATAL_FAILURE(CheckCppResult(registry, "-1i8 < 255u8", uint8_t{1}));
  ASSERT_NO_FATAL_FAILURE(CheckCppResult(registry, "-1i32 < 1u32", uint8_t{0}));
  ASSERT_NO_FATAL_FAILURE(CheckCppResult(registry, "-1i64 < 4294967295u32", uint8_t{1}));
}

TEST(BinaryOperatorTest, FloatingDivisionByZeroUsesPromotedType) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  const double inf = std::numeric_limits<double>::infinity();
  ASSERT_NO_FATAL_FAILURE(CheckCppResult(registry, "1.0 / 0", inf));
  ASSERT_NO_FATAL_FAILURE(CheckCppResult(registry, "1.0 / 0.0", inf));
  ASSERT_NO_FATAL_FAILURE(CheckCppResult(registry, "1.0f32 / 0u8", std::numeric_limits<float>::infinity()));
}

TEST(BinaryOperatorTest, FloatingRemainderByIntegerZeroIsNaN) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  AthenaExpression expression;
  auto st = expression.Compile("1.0 % 0;", registry);
  ASSERT_TRUE(st.ok()) << st.ToString();
  RetType result;
  st = expression.Execute(nullptr, &result);
  ASSERT_TRUE(st.ok()) << st.ToString();
  ASSERT_TRUE(std::holds_alternative<double>(result));
  EXPECT_TRUE(std::isnan(std::get<double>(result)));
}

TEST(BinaryOperatorTest, ShiftResultUsesPromotedLeftOperand) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  ASSERT_NO_FATAL_FAILURE(CheckCppResult(registry, "255u8 << 1i64", uint8_t{255} << int64_t{1}));
  ASSERT_NO_FATAL_FAILURE(CheckCppResult(registry, "255u8 >> 1u64", uint8_t{255} >> uint64_t{1}));
  ASSERT_NO_FATAL_FAILURE(CheckCppResult(registry, "-16i8 >> 2u64", int8_t{-16} >> uint64_t{2}));
  ASSERT_NO_FATAL_FAILURE(CheckCppResult(registry, "2147483648u32 >> 1i64", uint32_t{2147483648U} >> int64_t{1}));
}

TEST(BinaryOperatorTest, ConditionalBranchesPreserveIdenticalTypes) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  ASSERT_NO_FATAL_FAILURE(CheckCppResult(registry, "if(1, 1i8, 2i8)", int8_t{1}));
  ASSERT_NO_FATAL_FAILURE(CheckCppResult(registry, "if(0, 1i8, 2i8)", int8_t{2}));
  ASSERT_NO_FATAL_FAILURE(CheckCppResult(registry, "if(1, 1u8, 2i8)", true ? uint8_t{1} : int8_t{2}));
  ASSERT_NO_FATAL_FAILURE(CheckCppResult(registry, "if(0, 1u8, 2i8)", false ? uint8_t{1} : int8_t{2}));
  ASSERT_NO_FATAL_FAILURE(CheckCppResult(registry, "switch(0, 1i8, 1, 2i8, 3i8)", int8_t{2}));
  ASSERT_NO_FATAL_FAILURE(CheckCppResult(registry, "switch(0, 1i8, 0, 2i8, 3i8)", int8_t{3}));
  ASSERT_NO_FATAL_FAILURE(CheckCppResult(registry, "switch(1, 1u8, 2i8)", int32_t{1}));
}

TEST(UnaryOperatorTest, Test1) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  ASSERT_TRUE(athena.Compile(R"(r = -42;)", func_registry).ok());
  RetType ret;
  ASSERT_TRUE(athena.Execute(nullptr, &ret).ok());
  EXPECT_EQ(std::get<int32_t>(ret), -42);
}

TEST(UnaryOperatorTest, Test2) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  ASSERT_TRUE(athena.Compile(R"(r = ~42;)", func_registry).ok());
  RetType ret;
  ASSERT_TRUE(athena.Execute(nullptr, &ret).ok());
  EXPECT_EQ(std::get<int32_t>(ret), ~42);
}

TEST(UnaryOperatorTest, Test3) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  ASSERT_TRUE(athena.Compile(R"(r = not 99;)", func_registry).ok());
  RetType ret;
  ASSERT_TRUE(athena.Execute(nullptr, &ret).ok());
  EXPECT_EQ(std::get<uint8_t>(ret), uint8_t(0));
}

TEST(UnaryOperatorTest, Test4) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  ASSERT_TRUE(athena.Compile(R"(r = !0;)", func_registry).ok());
  RetType ret;
  ASSERT_TRUE(athena.Execute(nullptr, &ret).ok());
  EXPECT_EQ(std::get<uint8_t>(ret), 1);
}

TEST(BinaryOperatorTest, Test1) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  ASSERT_TRUE(athena.Compile(R"(r = 0 and 1;)", func_registry).ok());
  RetType ret;
  ASSERT_TRUE(athena.Execute(nullptr, &ret).ok());
  EXPECT_EQ(std::get<uint8_t>(ret), false);
}

TEST(BinaryOperatorTest, Test2) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  ASSERT_TRUE(athena.Compile(R"(r = 0 || 1;)", func_registry).ok());
  RetType ret;
  ASSERT_TRUE(athena.Execute(nullptr, &ret).ok());
  EXPECT_EQ(std::get<uint8_t>(ret), true);
}

TEST(BinaryOperatorTest, Test3) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kU32);
  EXPECT_TRUE(func_registry->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadU32)).ok());
  std::string code = R"(
  a = load(entry_arg, 0);
  b = load(entry_arg, 1);
  r = a + b;
  )";
  ASSERT_TRUE(athena.Compile(code, func_registry).ok());
  RetType ret;
  std::vector<uint32_t> value = {42, 48};
  ASSERT_TRUE(athena.Execute(value.data(), &ret).ok());
  EXPECT_EQ(std::get<uint32_t>(ret), uint32_t(42 + 48));
}

TEST(BinaryOperatorTest, Test4) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kF32);
  EXPECT_TRUE(func_registry->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadF32)).ok());
  std::string code = R"(
  a = load(entry_arg, 0);
  b = load(entry_arg, 1);
  r = a - b;
  )";
  ASSERT_TRUE(athena.Compile(code, func_registry).ok());
  RetType ret;
  std::vector<float> value = {409., 123};
  ASSERT_TRUE(athena.Execute(value.data(), &ret).ok());
  EXPECT_EQ(std::get<float>(ret), value[0] - value[1]);
}

TEST(BinaryOperatorTest, Test5) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kF32);
  EXPECT_TRUE(func_registry->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadF32)).ok());
  std::string code = R"(
  a = load(entry_arg, 0);
  b = load(entry_arg, 1);
  r = a * b;
  )";
  ASSERT_TRUE(athena.Compile(code, func_registry).ok());
  RetType ret;
  std::vector<float> value = {409., 123};
  ASSERT_TRUE(athena.Execute(value.data(), &ret).ok());
  EXPECT_EQ(std::get<float>(ret), value[0] * value[1]);
}

TEST(BinaryOperatorTest, Test6) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kF32);
  EXPECT_TRUE(func_registry->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadF32)).ok());
  std::string code = R"(
  a = load(entry_arg, 0);
  b = load(entry_arg, 1);
  r = a / b;
  )";
  ASSERT_TRUE(athena.Compile(code, func_registry).ok());
  RetType ret;
  std::vector<float> value = {409., 123};
  ASSERT_TRUE(athena.Execute(value.data(), &ret).ok());
  EXPECT_EQ(std::get<float>(ret), value[0] / value[1]);
}

TEST(BinaryOperatorTest, Test7) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kU32);
  EXPECT_TRUE(func_registry->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadU32)).ok());
  std::string code = R"(
  a = load(entry_arg, 0);
  b = load(entry_arg, 1);
  r = a % b;
  )";
  ASSERT_TRUE(athena.Compile(code, func_registry).ok());
  RetType ret;
  std::vector<uint32_t> value = {420, 48};
  ASSERT_TRUE(athena.Execute(value.data(), &ret).ok());
  EXPECT_EQ(std::get<uint32_t>(ret), value[0] % value[1]);
}

TEST(BinaryOperatorTest, Test8) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kU32);
  EXPECT_TRUE(func_registry->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadU32)).ok());
  std::string code = R"(
  a = load(entry_arg, 0);
  b = load(entry_arg, 1);
  r = a << b;
  )";
  ASSERT_TRUE(athena.Compile(code, func_registry).ok());
  RetType ret;
  std::vector<uint32_t> value = {420, 2};
  ASSERT_TRUE(athena.Execute(value.data(), &ret).ok());
  EXPECT_EQ(std::get<uint32_t>(ret), value[0] << value[1]);
}

TEST(BinaryOperatorTest, Test9) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kU32);
  EXPECT_TRUE(func_registry->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadU32)).ok());
  std::string code = R"(
  a = load(entry_arg, 0);
  b = load(entry_arg, 1);
  r = a >> b;
  )";
  ASSERT_TRUE(athena.Compile(code, func_registry).ok());
  RetType ret;
  std::vector<uint32_t> value = {40942982, 2};
  ASSERT_TRUE(athena.Execute(value.data(), &ret).ok());
  EXPECT_EQ(std::get<uint32_t>(ret), value[0] >> value[1]);
}

TEST(BinaryOperatorTest, Test10) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kU32);
  EXPECT_TRUE(func_registry->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadU32)).ok());
  std::string code = R"(
  a = load(entry_arg, 0);
  b = load(entry_arg, 1);
  c = load(entry_arg, 2);
  r = a ^ b ^ c;
  )";
  ASSERT_TRUE(athena.Compile(code, func_registry).ok());
  RetType ret;
  std::vector<uint32_t> value = {40942982, 2, 12321897};
  ASSERT_TRUE(athena.Execute(value.data(), &ret).ok());
  EXPECT_EQ(std::get<uint32_t>(ret), value[0] ^ value[1] ^ value[2]);
}

TEST(BinaryOperatorTest, Test11) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  std::string code = R"(
  r = 99999 < 10;
  )";
  ASSERT_TRUE(athena.Compile(code, func_registry).ok());
  RetType ret;
  ASSERT_TRUE(athena.Execute(nullptr, &ret).ok());
  EXPECT_EQ(std::get<uint8_t>(ret), false);
}

TEST(BinaryOperatorTest, Test12) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  std::string code = R"(
  r = 99912739f64 <= 10i64;
  )";
  ASSERT_TRUE(athena.Compile(code, func_registry).ok());
  RetType ret;
  ASSERT_TRUE(athena.Execute(nullptr, &ret).ok());
  EXPECT_EQ(std::get<uint8_t>(ret), false);
}

TEST(BinaryOperatorTest, Test13) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  std::string code = R"(
  r = 99999f32 == 10u8;
  )";
  ASSERT_TRUE(athena.Compile(code, func_registry).ok());
  RetType ret;
  ASSERT_TRUE(athena.Execute(nullptr, &ret).ok());
  EXPECT_EQ(std::get<uint8_t>(ret), false);
}

TEST(BinaryOperatorTest, Test14) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  std::string code = R"(
  r = 99999f32 == 99999f64;
  )";
  ASSERT_TRUE(athena.Compile(code, func_registry).ok());
  RetType ret;
  ASSERT_TRUE(athena.Execute(nullptr, &ret).ok());
  EXPECT_EQ(std::get<uint8_t>(ret), true);
}

TEST(BinaryOperatorTest, Test15) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  std::string code = R"(
  r = 99999f32 >= 10000000i64;
  )";
  ASSERT_TRUE(athena.Compile(code, func_registry).ok());
  RetType ret;
  ASSERT_TRUE(athena.Execute(nullptr, &ret).ok());
  EXPECT_EQ(std::get<uint8_t>(ret), false);
}

TEST(BinaryOperatorTest, Test16) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  std::string code = R"(
  r = 99999u64 > 109f32;
  )";
  ASSERT_TRUE(athena.Compile(code, func_registry).ok());
  RetType ret;
  ASSERT_TRUE(athena.Execute(nullptr, &ret).ok());
  EXPECT_EQ(std::get<uint8_t>(ret), true);
}

TEST(BinaryOperatorTest, Test17) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  std::string code = R"(
  r = 99999u64 & 109i32;
  )";
  ASSERT_TRUE(athena.Compile(code, func_registry).ok());
  RetType ret;
  ASSERT_TRUE(athena.Execute(nullptr, &ret).ok());
  EXPECT_EQ(std::get<uint64_t>(ret), uint64_t(99999) & int32_t(109));
}

TEST(BinaryOperatorTest, Test18) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  std::string code = R"(
  r = 99999i64 | 109u32;
  )";
  ASSERT_TRUE(athena.Compile(code, func_registry).ok());
  RetType ret;
  ASSERT_TRUE(athena.Execute(nullptr, &ret).ok());
  EXPECT_EQ(std::get<int64_t>(ret), int64_t(99999) | uint32_t(109));
}
