/*
 * @Author: victorika
 * @Date: 2025-01-24 10:40:25
 * @Last Modified by: viktorika
 * @Last Modified time: 2025-01-28 22:21:25
 */
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>
#include "exec_engine.h"
#include "exec_node.h"
#include "function_registry.h"
#include "gtest/gtest.h"
#include "status.h"
#include "type.h"

using namespace jitfusion;

TEST(ConstListValueTest, U8ListTest) {
  const std::vector<uint8_t> value = {100, 200, 1, 2};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(value));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(args_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<std::vector<uint8_t>>(result), value);
}

TEST(ConstListValueTest, I8ListTest) {
  const std::vector<int8_t> value = {100, -10, 1, 2};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(value));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(args_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<std::vector<int8_t>>(result), value);
}

TEST(ConstListValueTest, U16ListTest) {
  const std::vector<uint16_t> value = {100, 200, 1, 2};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(value));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(args_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<std::vector<uint16_t>>(result), value);
}

TEST(ConstListValueTest, I16ListTest) {
  const std::vector<int16_t> value = {100, -10, 1, 2};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(value));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(args_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<std::vector<int16_t>>(result), value);
}

TEST(ConstListValueTest, U32ListTest) {
  const std::vector<uint32_t> value = {100, 200, 1, 2};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(value));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(args_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<std::vector<uint32_t>>(result), value);
}

TEST(ConstListValueTest, I32ListTest) {
  const std::vector<int32_t> value = {100, -10, 1, 2};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(value));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(args_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<std::vector<int32_t>>(result), value);
}

TEST(ConstListValueTest, U64ListTest) {
  const std::vector<uint64_t> value = {100, 200, 1, 2};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(value));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(args_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<std::vector<uint64_t>>(result), value);
}

TEST(ConstListValueTest, I64ListTest) {
  const std::vector<int64_t> value = {100, -10, 1, 2};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(value));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(args_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<std::vector<int64_t>>(result), value);
}

TEST(ConstListValueTest, F32ListTest) {
  const std::vector<float> value = {1.23, 12312.12312, 345345.435345, 235443.5654};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(value));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(args_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<std::vector<float>>(result), value);
}

TEST(ConstListValueTest, F64ListTest) {
  const std::vector<double> value = {1.23, 12312.12312, 345345.435345, 235443.5654};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(value));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(args_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<std::vector<double>>(result), value);
}

TEST(ConstListValueTest, StringListTest) {
  const std::vector<std::string> value = {"aaa", "bbb", "ccc", "ddd"};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(value));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(args_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<std::vector<std::string>>(result), value);
}

TEST(ConstListValueTest, EmptyNumericListTest) {
  const std::vector<int32_t> value;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(value));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(args_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_TRUE(std::get<std::vector<int32_t>>(result).empty());
}

TEST(ConstListValueTest, EmptyStringListTest) {
  const std::vector<std::string> value;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(value));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(args_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_TRUE(std::get<std::vector<std::string>>(result).empty());
}

TEST(ConstListValueTest, StringListWithEmptyElementsTest) {
  const std::vector<std::string> value = {"aaa", "", "ccc", ""};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(value));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(args_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<std::vector<std::string>>(result), value);
}

namespace {

template <typename T>
class FloatingConstListCacheTest : public ::testing::Test {
 public:
  using List = std::conditional_t<std::is_same_v<T, float>, F32ListStruct, F64ListStruct>;
  using Bits = std::conditional_t<std::is_same_v<T, float>, uint32_t, uint64_t>;

  void SetUp() override {
    ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry_).ok());
    const auto type = std::is_same_v<T, float> ? ValueType::kF32List : ValueType::kF64List;
    ASSERT_TRUE(registry_
                    ->RegisterReadOnlyCFunc(FunctionSignature("SecondList", {type, type}, type),
                                            reinterpret_cast<void*>(SecondList))
                    .ok());
    ASSERT_TRUE(registry_
                    ->RegisterReadOnlyCFunc(FunctionSignature("SameListData", {type, type}, ValueType::kU8),
                                            reinterpret_cast<void*>(SameListData))
                    .ok());
  }

  static List SecondList(List, List right) { return right; }
  static uint8_t SameListData(List left, List right) { return left.data == right.data; }

  static Bits ToBits(T value) {
    Bits bits;
    static_assert(sizeof(bits) == sizeof(value));
    std::memcpy(&bits, &value, sizeof(bits));
    return bits;
  }

  static T FromBits(Bits bits) {
    T value;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
  }

  static T PayloadNaN() { return FromBits(ToBits(std::numeric_limits<T>::quiet_NaN()) | Bits{1}); }

  static std::unique_ptr<ExecNode> MakeCall(const std::string& name, const std::vector<T>& left,
                                            const std::vector<T>& right) {
    std::vector<std::unique_ptr<ExecNode>> args;
    args.emplace_back(std::make_unique<ConstantListValueNode>(left));
    args.emplace_back(std::make_unique<ConstantListValueNode>(right));
    return std::make_unique<FunctionNode>(name, std::move(args));
  }

  static void CheckResult(ExecEngine& engine, const std::vector<T>& expected) {
    RetType result;
    const auto status = engine.Execute(nullptr, &result);
    ASSERT_TRUE(status.ok()) << status.ToString();
    const auto& actual = std::get<std::vector<T>>(result);
    ASSERT_EQ(actual.size(), expected.size());
    for (size_t i = 0; i < expected.size(); ++i) {
      EXPECT_EQ(ToBits(actual[i]), ToBits(expected[i])) << "element " << i;
    }
  }

  void CheckSecondList(const std::vector<T>& left, const std::vector<T>& right) {
    ExecEngine engine;
    auto node = MakeCall("SecondList", left, right);
    const auto status = engine.Compile(node, registry_);
    ASSERT_TRUE(status.ok()) << status.ToString();
    ASSERT_NO_FATAL_FAILURE(CheckResult(engine, right));
  }

  std::unique_ptr<FunctionRegistry> registry_;
};

using FloatingListTypes = ::testing::Types<float, double>;
TYPED_TEST_SUITE(FloatingConstListCacheTest, FloatingListTypes);

TYPED_TEST(FloatingConstListCacheTest, NaNDoesNotAliasFiniteValues) {
  const TypeParam nan = std::numeric_limits<TypeParam>::quiet_NaN();
  ASSERT_NO_FATAL_FAILURE(this->CheckSecondList({TypeParam(1), TypeParam(2)}, {nan, TypeParam(2)}));
  ASSERT_NO_FATAL_FAILURE(this->CheckSecondList({nan, TypeParam(2)}, {TypeParam(1), TypeParam(2)}));
}

TYPED_TEST(FloatingConstListCacheTest, SignedZerosRemainDistinct) {
  ASSERT_NO_FATAL_FAILURE(this->CheckSecondList({TypeParam(0), TypeParam(2)}, {TypeParam(-0.0), TypeParam(2)}));
  ASSERT_NO_FATAL_FAILURE(this->CheckSecondList({TypeParam(-0.0), TypeParam(2)}, {TypeParam(0), TypeParam(2)}));
}

TYPED_TEST(FloatingConstListCacheTest, DistinctNaNPayloadsRemainDistinct) {
  const TypeParam nan = std::numeric_limits<TypeParam>::quiet_NaN();
  const TypeParam payload_nan = this->PayloadNaN();
  ASSERT_NE(this->ToBits(nan), this->ToBits(payload_nan));
  ASSERT_NO_FATAL_FAILURE(this->CheckSecondList({nan, TypeParam(2)}, {payload_nan, TypeParam(2)}));
  ASSERT_NO_FATAL_FAILURE(this->CheckSecondList({payload_nan, TypeParam(2)}, {nan, TypeParam(2)}));
}

TYPED_TEST(FloatingConstListCacheTest, LengthsAndSuffixesRemainDistinct) {
  const TypeParam nan = std::numeric_limits<TypeParam>::quiet_NaN();
  ASSERT_NO_FATAL_FAILURE(this->CheckSecondList({nan, TypeParam(2)}, {nan, TypeParam(3)}));
  ASSERT_NO_FATAL_FAILURE(this->CheckSecondList({nan}, {nan, TypeParam(2)}));
  ASSERT_NO_FATAL_FAILURE(this->CheckSecondList({nan, TypeParam(2)}, {nan}));
  ASSERT_NO_FATAL_FAILURE(this->CheckSecondList({}, {nan}));
  ASSERT_NO_FATAL_FAILURE(this->CheckSecondList({nan}, {}));
}

TYPED_TEST(FloatingConstListCacheTest, IdenticalBitPatternsReuseData) {
  const std::vector<TypeParam> values = {this->PayloadNaN(), TypeParam(-0.0), TypeParam(2)};
  auto node = this->MakeCall("SameListData", values, values);
  ExecEngine engine;
  auto status = engine.Compile(node, this->registry_);
  ASSERT_TRUE(status.ok()) << status.ToString();
  RetType result;
  status = engine.Execute(nullptr, &result);
  ASSERT_TRUE(status.ok()) << status.ToString();
  EXPECT_EQ(std::get<uint8_t>(result), 1);
}

TYPED_TEST(FloatingConstListCacheTest, SavedListsPreserveBitPatterns) {
  const std::vector<TypeParam> left = {TypeParam(1), TypeParam(0), TypeParam(2)};
  const std::vector<TypeParam> right = {this->PayloadNaN(), TypeParam(-0.0), TypeParam(2)};
  auto node = this->MakeCall("SecondList", left, right);
  ExecEngineOption option;
  option.enable_save_compiled = true;
  ExecEngine source(option);
  auto status = source.Compile(node, this->registry_);
  ASSERT_TRUE(status.ok()) << status.ToString();
  ASSERT_NO_FATAL_FAILURE(this->CheckResult(source, right));
  std::string blob;
  status = source.SaveCompiled(&blob);
  ASSERT_TRUE(status.ok()) << status.ToString();
  ExecEngine loaded;
  status = loaded.LoadCompiled(blob, this->registry_);
  ASSERT_TRUE(status.ok()) << status.ToString();
  ASSERT_NO_FATAL_FAILURE(this->CheckResult(loaded, right));
}

}  // namespace
