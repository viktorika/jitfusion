/*
 * @Author: victorika
 * @Date: 2026-05-09 14:40:12
 * @Last Modified by: victorika
 * @Last Modified time: 2026-12-08 14:06:54
 */
#include <array>
#include <limits>
#include <type_traits>
#include "gtest/gtest.h"
#include "test_helper.h"

using athena::AthenaExpression;
using athena::FunctionRegistry;
using athena::FunctionRegistryFactory;
using athena::FunctionSignature;
using athena::RetType;
using athena::ValueType;
using test::LoadF32;

namespace {

template <typename T>
class FloatingTruthTest : public ::testing::Test {
 public:
  void SetUp() override {
    option_.fp_math_mode = jitfusion::FPMathMode::kStrict;
    ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry_).ok());
    const auto type = std::is_same_v<T, float> ? ValueType::kF32 : ValueType::kF64;
    ASSERT_TRUE(
        registry_
            ->RegisterReadOnlyCFunc(FunctionSignature("load", {ValueType::kPtr}, type), reinterpret_cast<void*>(Load))
            .ok());
  }

  static T Load(void* input) { return *static_cast<T*>(input); }

  static std::array<T, 7> Conditions() {
    const T infinity = std::numeric_limits<T>::infinity();
    return {static_cast<T>(0),
            static_cast<T>(-0.0),
            static_cast<T>(1),
            static_cast<T>(-1),
            infinity,
            static_cast<T>(-infinity),
            std::numeric_limits<T>::quiet_NaN()};
  }

  athena::ExecEngineOption option_;
  std::unique_ptr<FunctionRegistry> registry_;
};

using FloatingTruthTypes = ::testing::Types<float, double>;
TYPED_TEST_SUITE(FloatingTruthTest, FloatingTruthTypes);

TYPED_TEST(FloatingTruthTest, IfAndNotMatchCpp) {
  for (const char* expression : {"if(x, 1, 0)", "if(not x, 0, 1)", "CastI32(x != 0.0)"}) {
    SCOPED_TRACE(expression);
    AthenaExpression athena(this->option_);
    auto status = athena.Compile(std::string("x = load(entry_arg); ") + expression + ";", this->registry_);
    ASSERT_TRUE(status.ok()) << status.ToString();

    for (TypeParam condition : this->Conditions()) {
      SCOPED_TRACE(condition);
      RetType result;
      status = athena.Execute(&condition, &result);
      ASSERT_TRUE(status.ok()) << status.ToString();
      EXPECT_EQ(std::get<int32_t>(result), condition ? 1 : 0);
    }
  }
}

TYPED_TEST(FloatingTruthTest, SwitchMatchesCpp) {
  AthenaExpression athena(this->option_);
  auto status = athena.Compile("switch(load(entry_arg), 1, 0);", this->registry_);
  ASSERT_TRUE(status.ok()) << status.ToString();

  for (TypeParam condition : this->Conditions()) {
    SCOPED_TRACE(condition);
    RetType result;
    status = athena.Execute(&condition, &result);
    ASSERT_TRUE(status.ok()) << status.ToString();
    EXPECT_EQ(std::get<int32_t>(result), condition ? 1 : 0);
  }
}

TYPED_TEST(FloatingTruthTest, LogicalOperatorsMatchCpp) {
  for (const char* expression : {"x and 1", "1 and x", "x or 0", "0 or x"}) {
    SCOPED_TRACE(expression);
    AthenaExpression athena(this->option_);
    auto status = athena.Compile(std::string("x = load(entry_arg); ") + expression + ";", this->registry_);
    ASSERT_TRUE(status.ok()) << status.ToString();

    for (TypeParam condition : this->Conditions()) {
      SCOPED_TRACE(condition);
      RetType result;
      status = athena.Execute(&condition, &result);
      ASSERT_TRUE(status.ok()) << status.ToString();
      EXPECT_EQ(std::get<uint8_t>(result), static_cast<bool>(condition));
    }
  }
}

TYPED_TEST(FloatingTruthTest, WhenAndElifMatchCpp) {
  ASSERT_TRUE(this->registry_
                  ->RegisterStoreCFunc(
                      FunctionSignature("store", {ValueType::kPtr, ValueType::kI32, ValueType::kF32}, ValueType::kVoid),
                      reinterpret_cast<void*>(test::StoreF32), 1)
                  .ok());
  athena::AthenaPipeline athena(this->option_);
  const std::string code = R"(
    x = load(entry_arg);
    r1 = 0f32;
    when x { r1 = 1f32; }
    r2 = 0f32;
    when x { r2 = 1f32; } else { r2 = 2f32; }
    r3 = 0f32;
    when not x { r3 = 2f32; } elif x { r3 = 1f32; } else { r3 = 3f32; }
    store(output, 0, r1);
    store(output, 1, r2);
    store(output, 2, r3);
  )";
  auto status = athena.Compile({code}, this->registry_);
  ASSERT_TRUE(status.ok()) << status.ToString();

  for (TypeParam condition : this->Conditions()) {
    SCOPED_TRACE(condition);
    std::array<float, 3> output{};
    status = athena.Execute(&condition, output.data());
    ASSERT_TRUE(status.ok()) << status.ToString();
    EXPECT_FLOAT_EQ(output[0], condition ? 1.0F : 0.0F);
    EXPECT_FLOAT_EQ(output[1], condition ? 1.0F : 2.0F);
    EXPECT_FLOAT_EQ(output[2], condition ? 1.0F : 2.0F);
  }
}

TYPED_TEST(FloatingTruthTest, LogicalShortCircuitMatchesCpp) {
  struct TestCase {
    const char* expression;
    bool is_or;
  };
  for (const auto& test_case :
       {TestCase{"x or Len(ListAdd([1], [1, 2]))", true}, TestCase{"x and Len(ListAdd([1], [1, 2]))", false}}) {
    SCOPED_TRACE(test_case.expression);
    AthenaExpression athena(this->option_);
    auto status = athena.Compile(std::string("x = load(entry_arg); ") + test_case.expression + ";", this->registry_);
    ASSERT_TRUE(status.ok()) << status.ToString();

    for (TypeParam condition : this->Conditions()) {
      SCOPED_TRACE(condition);
      RetType result;
      status = athena.Execute(&condition, &result);
      const bool short_circuits = static_cast<bool>(condition) == test_case.is_or;
      ASSERT_EQ(status.ok(), short_circuits) << status.ToString();
      if (short_circuits) {
        EXPECT_EQ(std::get<uint8_t>(result), test_case.is_or);
      } else {
        EXPECT_NE(status.ToString().find("ListAddList"), std::string::npos);
      }
    }
  }
}

}  // namespace

TEST(IfTest, FloatingConditionMatchesCpp) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kF32);
  ASSERT_TRUE(registry->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadF32)).ok());
  const auto status = athena.Compile("if(load(entry_arg, 0), 1, 2);", registry);
  ASSERT_TRUE(status.ok()) << status.ToString();

  for (float condition :
       {0.0F, -0.0F, -1.0F, std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN()}) {
    SCOPED_TRACE(condition);
    RetType result;
    ASSERT_TRUE(athena.Execute(&condition, &result).ok());
    EXPECT_EQ(std::get<int32_t>(result), condition ? 1 : 2);
  }
}

TEST(SwitchTest, Test1) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kF32);
  EXPECT_TRUE(func_registry->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadF32)).ok());
  std::string code = R"(
  v1 = load(entry_arg, 0);
  v2 = load(entry_arg, 1);
  r = switch(0, 0.1, 0, v2, 0.5);
  )";
  ASSERT_TRUE(athena.Compile(code, func_registry).ok());
  RetType ret;
  std::vector<float> value = {0.1, 0.2};
  ASSERT_TRUE(athena.Execute(value.data(), &ret).ok());
  EXPECT_NEAR(std::get<double>(ret), 0.5, 1e-5);
}

TEST(SwitchTest, Test2) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kF32);
  EXPECT_TRUE(func_registry->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadF32)).ok());
  std::string code = R"(
  s = load(entry_arg, 0);
  r = switch ((1<=CastI32(floor(s/100))%100 and CastI32(floor(s/100)%100)<=10), 1, 
               CastI32(floor(s/100))%100==11, 2, 6);
  )";
  ASSERT_TRUE(athena.Compile(code, func_registry).ok());
  RetType ret;
  std::vector<float> value = {9.1};
  ASSERT_TRUE(athena.Execute(value.data(), &ret).ok());
  EXPECT_EQ(std::get<int>(ret), 6);
}

TEST(SwitchTest, Test3) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kF32);
  EXPECT_TRUE(func_registry->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadF32)).ok());
  std::string code = R"(
  s = load(entry_arg, 0);
  s9 = load(entry_arg, 1);
  s21 = load(entry_arg, 2);
  s22 = load(entry_arg, 3);
  r = switch(s21==10 and (s22==1004070 or s22==1003073) and s9==2, s*1.8, s21==10 and (s22==1004070 or s22==1003073) and s9==1,
            s*1.4, (s21==10 and s22==1004116 and s9==1), s*1.5, (s21 != 10 and s9==3), s*1.8, s);
  )";
  ASSERT_TRUE(athena.Compile(code, func_registry).ok());
  RetType ret;
  std::vector<float> value = {12, 321, 31, 0.9};
  ASSERT_TRUE(athena.Execute(value.data(), &ret).ok());
  EXPECT_NEAR(std::get<double>(ret), 12, 1e-5);
}

TEST(SwitchTest, Test4) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  std::string code = R"(
  r = switch(0,'a',1, 'b','c');
  )";
  ASSERT_TRUE(athena.Compile(code, func_registry).ok());
  RetType ret;
  ASSERT_TRUE(athena.Execute(nullptr, &ret).ok());
  EXPECT_EQ(std::get<std::string>(ret), "b");
}

TEST(NestedIfTest, Test1) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kF32);
  EXPECT_TRUE(func_registry->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadF32)).ok());
  std::string code = R"(
  a = load(entry_arg, 0);
  b = load(entry_arg, 1);
  r = if(a > 10, if(b > 5, a + b, a - b), a * b);
  )";
  ASSERT_TRUE(athena.Compile(code, func_registry).ok());
  RetType ret;
  std::vector<float> value = {20, 8};
  ASSERT_TRUE(athena.Execute(value.data(), &ret).ok());
  EXPECT_NEAR(std::get<float>(ret), 28, 1e-5);
}

TEST(NestedIfTest, Test2) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kF32);
  EXPECT_TRUE(func_registry->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadF32)).ok());
  std::string code = R"(
  a = load(entry_arg, 0);
  b = load(entry_arg, 1);
  r = if(a > 10, a + b, if(b > 5, a * b, a / b));
  )";
  ASSERT_TRUE(athena.Compile(code, func_registry).ok());
  RetType ret;
  std::vector<float> value = {3, 8};
  ASSERT_TRUE(athena.Execute(value.data(), &ret).ok());
  EXPECT_NEAR(std::get<float>(ret), 24, 1e-5);
}

TEST(NestedIfTest, Test3) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kF32);
  EXPECT_TRUE(func_registry->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadF32)).ok());
  std::string code = R"(
  a = load(entry_arg, 0);
  b = load(entry_arg, 1);
  c = load(entry_arg, 2);
  r = if(a > 10, if(b > 5, if(c > 1, a + b + c, a + b - c), a - b), a * b);
  )";
  ASSERT_TRUE(athena.Compile(code, func_registry).ok());
  RetType ret;
  std::vector<float> value = {20, 8, 3};
  ASSERT_TRUE(athena.Execute(value.data(), &ret).ok());
  EXPECT_NEAR(std::get<float>(ret), 31, 1e-5);
}

TEST(NestedIfTest, Test4) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kF32);
  EXPECT_TRUE(func_registry->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadF32)).ok());
  std::string code = R"(
  a = load(entry_arg, 0);
  b = load(entry_arg, 1);
  r = if(a > 10, switch(b > 20, a + b, b > 10, a * b, a - b), a / b);
  )";
  ASSERT_TRUE(athena.Compile(code, func_registry).ok());
  RetType ret;
  std::vector<float> value = {20, 15};
  ASSERT_TRUE(athena.Execute(value.data(), &ret).ok());
  EXPECT_NEAR(std::get<float>(ret), 300, 1e-5);
}

TEST(NestedSwitchTest, Test1) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kF32);
  EXPECT_TRUE(func_registry->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadF32)).ok());
  std::string code = R"(
  a = load(entry_arg, 0);
  b = load(entry_arg, 1);
  r = switch(a > 100, a + b, a > 10, if(b > 5, a * b, a / b), a - b);
  )";
  ASSERT_TRUE(athena.Compile(code, func_registry).ok());
  RetType ret;
  std::vector<float> value = {20, 8};
  ASSERT_TRUE(athena.Execute(value.data(), &ret).ok());
  EXPECT_NEAR(std::get<float>(ret), 160, 1e-5);
}

TEST(NestedSwitchTest, Test2) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kF32);
  EXPECT_TRUE(func_registry->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadF32)).ok());
  std::string code = R"(
  a = load(entry_arg, 0);
  b = load(entry_arg, 1);
  r = switch(a > 100, a + b, a > 50, a * b, if(b > 5, a - b, a / b));
  )";
  ASSERT_TRUE(athena.Compile(code, func_registry).ok());
  RetType ret;
  std::vector<float> value = {3, 2};
  ASSERT_TRUE(athena.Execute(value.data(), &ret).ok());
  EXPECT_NEAR(std::get<float>(ret), 1.5, 1e-5);
}

TEST(NestedSwitchTest, Test3) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kF32);
  EXPECT_TRUE(func_registry->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadF32)).ok());
  std::string code = R"(
  a = load(entry_arg, 0);
  b = load(entry_arg, 1);
  r = switch(a > 100, a + b, a > 10, switch(b > 20, a * b, b > 5, a - b, a / b), 0);
  )";
  ASSERT_TRUE(athena.Compile(code, func_registry).ok());
  RetType ret;
  std::vector<float> value = {20, 8};
  ASSERT_TRUE(athena.Execute(value.data(), &ret).ok());
  EXPECT_NEAR(std::get<float>(ret), 12, 1e-5);
}
