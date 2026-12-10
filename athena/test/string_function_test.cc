/*
 * @Author: victorika
 * @Date: 2026-05-09 14:40:12
 * @Last Modified by: victorika
 * @Last Modified time: 2026-05-09 14:40:12
 */
#include <cstdint>
#include <limits>
#include "gtest/gtest.h"
#include "test_helper.h"

using athena::AthenaExpression;
using athena::FunctionRegistry;
using athena::FunctionRegistryFactory;
using athena::FunctionSignature;
using athena::RetType;
using athena::ValueType;
using test::LoadI32;
using test::LoadNullString;
using test::LoadStr;

TEST(StringFunctionTest, Test1) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kString);
  EXPECT_TRUE(func_registry->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadStr)).ok());
  std::string code = R"(
  a = load(entry_arg, 0);
  r = a + "wwwwwwwwwwwwwww";
  )";
  ASSERT_TRUE(athena.Compile(code, func_registry).ok());
  RetType ret;
  std::vector<std::string> value = {"abcde"};
  ASSERT_TRUE(athena.Execute(value.data(), &ret).ok());
  EXPECT_EQ(std::get<std::string>(ret), "abcdewwwwwwwwwwwwwww");
}

TEST(StringFunctionTest, Test2) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kString);
  EXPECT_TRUE(func_registry->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadStr)).ok());
  std::string code = R"(
  a = load(entry_arg, 0);
  r = (StringLen(a + "www") + 101);
  )";
  ASSERT_TRUE(athena.Compile(code, func_registry).ok());
  RetType ret;
  std::vector<std::string> value = {"abcde"};
  ASSERT_TRUE(athena.Execute(value.data(), &ret).ok());
  EXPECT_EQ(std::get<uint32_t>(ret), uint32_t(101 + 5 + 3));
}

TEST(StringFunctionTest, Test3) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kString);
  EXPECT_TRUE(func_registry->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadStr)).ok());
  std::string code = R"(
  a = load(entry_arg, 0);
  b = load(entry_arg, 1);
  r = a > b;
  )";
  ASSERT_TRUE(athena.Compile(code, func_registry).ok());
  RetType ret;
  std::vector<std::string> value = {"abcde", "bcdef"};
  ASSERT_TRUE(athena.Execute(value.data(), &ret).ok());
  EXPECT_EQ(std::get<uint8_t>(ret), value[0] > value[1]);
}

TEST(StringFunctionTest, Test4) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kString);
  EXPECT_TRUE(func_registry->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadStr)).ok());
  std::string code = R"(
  a = load(entry_arg, 0);
  b = load(entry_arg, 1);
  r = (if(a < b, a, b));
  )";
  ASSERT_TRUE(athena.Compile(code, func_registry).ok());
  RetType ret;
  std::vector<std::string> value = {"abcde", "bcdef"};
  ASSERT_TRUE(athena.Execute(value.data(), &ret).ok());
  EXPECT_EQ(std::get<std::string>(ret), value[0]);
}

TEST(StringFunctionTest, Test5) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kString);
  EXPECT_TRUE(func_registry->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadStr)).ok());
  std::string code = R"(
  a = load(entry_arg, 0);
  b = load(entry_arg, 1);
  r = ((a >= b) == (a <= b));
  )";
  ASSERT_TRUE(athena.Compile(code, func_registry).ok());
  RetType ret;
  std::vector<std::string> value = {"abcde", "abcde"};
  ASSERT_TRUE(athena.Execute(value.data(), &ret).ok());
  EXPECT_EQ(std::get<uint8_t>(ret), true);
}

TEST(StringFunctionTest, Test6) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kString);
  EXPECT_TRUE(func_registry->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadStr)).ok());
  std::string code = R"(
  a = load(entry_arg, 0);
  r = (a + a + a + a);
  )";
  ASSERT_TRUE(athena.Compile(code, func_registry).ok());
  RetType ret;
  std::vector<std::string> value = {"abcde", "abcde"};
  ASSERT_TRUE(athena.Execute(value.data(), &ret).ok());
  EXPECT_EQ(std::get<std::string>(ret), "abcdeabcdeabcdeabcde");
}

TEST(StringFunctionTest, Test7) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  FunctionSignature sign("load", {}, ValueType::kString);
  EXPECT_TRUE(func_registry->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadNullString)).ok());
  std::string code = R"(
  a = load();
  b = load();
  a == b;
  )";
  ASSERT_TRUE(athena.Compile(code, func_registry).ok());
  RetType ret;
  std::vector<std::string> value = {};
  ASSERT_TRUE(athena.Execute(value.data(), &ret).ok());
  EXPECT_EQ(std::get<uint8_t>(ret), true);
}

TEST(StringFunctionTest, IntegerStringCastUsesHiddenExecContext) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  AthenaExpression expression;
  auto status = expression.Compile(R"(CastI32("-2147483648");)", registry);
  ASSERT_TRUE(status.ok()) << status.ToString();
  RetType result;
  status = expression.Execute(nullptr, &result);
  ASSERT_TRUE(status.ok()) << status.ToString();
  EXPECT_EQ(std::get<int32_t>(result), std::numeric_limits<int32_t>::lowest());
}

TEST(StringFunctionTest, IntegerStringListCastReportsIndex) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  AthenaExpression expression;
  auto status = expression.Compile(R"(CastU8List(["255", "300", "0"]);)", registry);
  ASSERT_TRUE(status.ok()) << status.ToString();
  RetType result;
  status = expression.Execute(nullptr, &result);
  EXPECT_FALSE(status.ok());
  EXPECT_NE(status.ToString().find("Runtime Error"), std::string::npos);
  EXPECT_NE(status.ToString().find("out of range at index 1"), std::string::npos);
}

TEST(StringFunctionTest, RepeatedIntegerStringCastReportsError) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  AthenaExpression expression;
  auto status = expression.Compile(R"(CastI32("2147483648") + CastI32("2147483648");)", registry);
  ASSERT_TRUE(status.ok()) << status.ToString();
  RetType result;
  status = expression.Execute(nullptr, &result);
  EXPECT_FALSE(status.ok());
  EXPECT_NE(status.ToString().find("out of range"), std::string::npos);
}

TEST(StringFunctionTest, RepeatedIntegerStringListCastReportsError) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  AthenaExpression expression;
  auto status = expression.Compile(R"(ListAdd(CastU8List(["0", "300"]), CastU8List(["0", "300"]));)", registry);
  ASSERT_TRUE(status.ok()) << status.ToString();
  RetType result;
  status = expression.Execute(nullptr, &result);
  EXPECT_FALSE(status.ok());
  EXPECT_NE(status.ToString().find("out of range at index 1"), std::string::npos);
}

TEST(StringFunctionTest, UntakenIntegerStringCastDoesNotReportError) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  AthenaExpression expression;
  auto status = expression.Compile(R"(if(0, CastI32("abc"), 7);)", registry);
  ASSERT_TRUE(status.ok()) << status.ToString();
  RetType result;
  status = expression.Execute(nullptr, &result);
  ASSERT_TRUE(status.ok()) << status.ToString();
  EXPECT_EQ(std::get<int32_t>(result), 7);
}

TEST(StringFunctionTest, DynamicBranchOnlyReportsExecutedIntegerStringCast) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  ASSERT_TRUE(
      registry
          ->RegisterReadOnlyCFunc(FunctionSignature("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kI32),
                                  reinterpret_cast<void*>(LoadI32))
          .ok());
  AthenaExpression expression;
  auto status = expression.Compile(R"(if(load(entry_arg, 0), CastI32("abc"), 7);)", registry);
  ASSERT_TRUE(status.ok()) << status.ToString();
  int32_t condition = 0;
  RetType result;
  status = expression.Execute(&condition, &result);
  ASSERT_TRUE(status.ok()) << status.ToString();
  EXPECT_EQ(std::get<int32_t>(result), 7);

  condition = 1;
  status = expression.Execute(&condition, &result);
  EXPECT_FALSE(status.ok());
  EXPECT_NE(status.ToString().find("invalid string-to-integer cast"), std::string::npos);
}

TEST(StringFunctionTest, DynamicBranchOnlyReportsExecutedIntegerStringListCast) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  ASSERT_TRUE(
      registry
          ->RegisterReadOnlyCFunc(FunctionSignature("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kI32),
                                  reinterpret_cast<void*>(LoadI32))
          .ok());
  AthenaExpression expression;
  auto status = expression.Compile(R"(if(load(entry_arg, 0), CastU8List(["0", "300"]), CastU8List(["7"]));)", registry);
  ASSERT_TRUE(status.ok()) << status.ToString();
  int32_t condition = 0;
  RetType result;
  status = expression.Execute(&condition, &result);
  ASSERT_TRUE(status.ok()) << status.ToString();
  EXPECT_EQ(std::get<std::vector<uint8_t>>(result), std::vector<uint8_t>{7});

  condition = 1;
  status = expression.Execute(&condition, &result);
  EXPECT_FALSE(status.ok());
  EXPECT_NE(status.ToString().find("out of range at index 1"), std::string::npos);
}
