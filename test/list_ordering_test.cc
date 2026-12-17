/*
 * @Author: victorika
 * @Date: 2026-12-17 15:47:37
 * @Last Modified by:   victorika
 * @Last Modified time: 2026-12-17 15:47:37
 */
#include <algorithm>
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

namespace jitfusion {
namespace {

template <typename T>
std::unique_ptr<ExecNode> MakeOrderingCall(const char *name, const std::vector<T> &keys,
                                           const std::vector<uint64_t> *order = nullptr) {
  std::vector<std::unique_ptr<ExecNode>> args;
  args.emplace_back(std::make_unique<ConstantListValueNode>(keys));
  if (order != nullptr) {
    args.emplace_back(std::make_unique<ConstantListValueNode>(*order));
  }
  return std::make_unique<FunctionNode>(name, std::move(args));
}

void CheckOrderingCall(std::unique_ptr<ExecNode> node, const RetType &expected) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  ExecEngine engine;
  auto status = engine.Compile(node, registry);
  ASSERT_TRUE(status.ok()) << status.ToString();
  RetType result;
  status = engine.Execute(nullptr, &result);
  ASSERT_TRUE(status.ok()) << status.ToString();
  EXPECT_EQ(result, expected);
}

template <typename T>
class ListOrderingTest : public ::testing::Test {
 public:
  static std::vector<T> Keys() {
    if constexpr (std::is_same_v<T, std::string>) {
      return {"c", "b", "c", "a"};
    } else {
      return {T(2), T(1), T(2), T(0)};
    }
  }
};

using OrderingTypes = ::testing::Types<uint8_t, uint16_t, uint32_t, uint64_t, int8_t, int16_t, int32_t, int64_t, float,
                                       double, std::string>;
TYPED_TEST_SUITE(ListOrderingTest, OrderingTypes);

TYPED_TEST(ListOrderingTest, UnaryArgSortPreservesOriginalOrderWithinTies) {
  ASSERT_NO_FATAL_FAILURE(
      CheckOrderingCall(MakeOrderingCall("ArgSortAsc", this->Keys()), std::vector<uint64_t>{3, 1, 0, 2}));
  ASSERT_NO_FATAL_FAILURE(
      CheckOrderingCall(MakeOrderingCall("ArgSortDesc", this->Keys()), std::vector<uint64_t>{0, 2, 1, 3}));
}

TYPED_TEST(ListOrderingTest, ArgSortPreservesSuppliedOrderAndDuplicateIndices) {
  const std::vector<uint64_t> order{2, 0, 1, 3, 0};
  ASSERT_NO_FATAL_FAILURE(
      CheckOrderingCall(MakeOrderingCall("ArgSortAsc", this->Keys(), &order), std::vector<uint64_t>{3, 1, 2, 0, 0}));
  ASSERT_NO_FATAL_FAILURE(
      CheckOrderingCall(MakeOrderingCall("ArgSortDesc", this->Keys(), &order), std::vector<uint64_t>{2, 0, 0, 1, 3}));
  const std::vector<uint64_t> subset{2, 1};
  ASSERT_NO_FATAL_FAILURE(
      CheckOrderingCall(MakeOrderingCall("ArgSortAsc", this->Keys(), &subset), std::vector<uint64_t>{1, 2}));
}

TYPED_TEST(ListOrderingTest, EmptyAndSingleElementArgSort) {
  const std::vector<TypeParam> empty;
  const std::vector<uint64_t> empty_order;
  const std::vector<uint64_t> one_order{0};
  const std::vector<TypeParam> one{this->Keys().front()};
  for (const char *name : {"ArgSortAsc", "ArgSortDesc"}) {
    SCOPED_TRACE(name);
    ASSERT_NO_FATAL_FAILURE(CheckOrderingCall(MakeOrderingCall(name, empty), empty_order));
    ASSERT_NO_FATAL_FAILURE(CheckOrderingCall(MakeOrderingCall(name, empty, &empty_order), empty_order));
    ASSERT_NO_FATAL_FAILURE(CheckOrderingCall(MakeOrderingCall(name, this->Keys(), &empty_order), empty_order));
    ASSERT_NO_FATAL_FAILURE(CheckOrderingCall(MakeOrderingCall(name, one), one_order));
    ASSERT_NO_FATAL_FAILURE(CheckOrderingCall(MakeOrderingCall(name, one, &one_order), one_order));
  }
}

TEST(ListOrderingTest, ArgSortKeepsFull64BitIntegerPrecision) {
  const auto umax = std::numeric_limits<uint64_t>::max();
  const std::vector<uint64_t> unsigned_keys{umax, umax - 1, 0, umax - 1};
  const auto imax = std::numeric_limits<int64_t>::max();
  const auto imin = std::numeric_limits<int64_t>::min();
  const std::vector<int64_t> signed_keys{imax, imax - 1, imin + 1, imin};
  ASSERT_NO_FATAL_FAILURE(
      CheckOrderingCall(MakeOrderingCall("ArgSortAsc", unsigned_keys), std::vector<uint64_t>{2, 1, 3, 0}));
  ASSERT_NO_FATAL_FAILURE(
      CheckOrderingCall(MakeOrderingCall("ArgSortDesc", unsigned_keys), std::vector<uint64_t>{0, 1, 3, 2}));
  ASSERT_NO_FATAL_FAILURE(
      CheckOrderingCall(MakeOrderingCall("ArgSortAsc", signed_keys), std::vector<uint64_t>{3, 2, 1, 0}));
  ASSERT_NO_FATAL_FAILURE(
      CheckOrderingCall(MakeOrderingCall("ArgSortDesc", signed_keys), std::vector<uint64_t>{0, 1, 2, 3}));
}

template <typename T>
class FloatArgSortTest : public ::testing::Test {};
using FloatOrderingTypes = ::testing::Types<float, double>;
TYPED_TEST_SUITE(FloatArgSortTest, FloatOrderingTypes);

TYPED_TEST(FloatArgSortTest, NaNsLastAndSignedZerosTieInBothDirections) {
  const TypeParam nan = std::numeric_limits<TypeParam>::quiet_NaN();
  const TypeParam inf = std::numeric_limits<TypeParam>::infinity();
  const std::vector<TypeParam> keys{nan, TypeParam(-0.0), inf, -nan, TypeParam(0.0), -inf, TypeParam(1)};
  ASSERT_NO_FATAL_FAILURE(
      CheckOrderingCall(MakeOrderingCall("ArgSortAsc", keys), std::vector<uint64_t>{5, 1, 4, 6, 2, 0, 3}));
  ASSERT_NO_FATAL_FAILURE(
      CheckOrderingCall(MakeOrderingCall("ArgSortDesc", keys), std::vector<uint64_t>{2, 6, 1, 4, 5, 0, 3}));
  const std::vector<uint64_t> order{6, 5, 4, 3, 2, 1, 0};
  ASSERT_NO_FATAL_FAILURE(
      CheckOrderingCall(MakeOrderingCall("ArgSortAsc", keys, &order), std::vector<uint64_t>{5, 4, 1, 6, 2, 3, 0}));
  ASSERT_NO_FATAL_FAILURE(
      CheckOrderingCall(MakeOrderingCall("ArgSortDesc", keys, &order), std::vector<uint64_t>{2, 6, 4, 1, 5, 3, 0}));
}

TEST(ListOrderingTest, StringSortUsesLengthAwareByteOrder) {
  const std::vector<std::string> keys{"b", "", "aa", "a", "A", std::string("a\0b", 3), std::string("\xff", 1), "a"};
  const std::vector<std::string> ascending{
      "", "A", "a", "a", std::string("a\0b", 3), "aa", "b", std::string("\xff", 1)};
  const std::vector<std::string> descending(ascending.rbegin(), ascending.rend());
  ASSERT_NO_FATAL_FAILURE(CheckOrderingCall(MakeOrderingCall("SortAsc", keys), ascending));
  ASSERT_NO_FATAL_FAILURE(CheckOrderingCall(MakeOrderingCall("SortDesc", keys), descending));
  ASSERT_NO_FATAL_FAILURE(
      CheckOrderingCall(MakeOrderingCall("ArgSortAsc", keys), std::vector<uint64_t>{1, 4, 3, 7, 5, 2, 0, 6}));
  ASSERT_NO_FATAL_FAILURE(
      CheckOrderingCall(MakeOrderingCall("ArgSortDesc", keys), std::vector<uint64_t>{6, 0, 2, 5, 3, 7, 4, 1}));
  for (const char *name : {"SortAsc", "SortDesc"}) {
    ASSERT_NO_FATAL_FAILURE(
        CheckOrderingCall(MakeOrderingCall(name, std::vector<std::string>{}), std::vector<std::string>{}));
    ASSERT_NO_FATAL_FAILURE(
        CheckOrderingCall(MakeOrderingCall(name, std::vector<std::string>{""}), std::vector<std::string>{""}));
  }
}

TEST(ListOrderingTest, SuppliedIndicesAreCheckedBeforeAccessingKeys) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  const std::vector<int32_t> keys{10, 20};
  for (const char *name : {"ArgSortAsc", "ArgSortDesc"}) {
    for (const auto &order :
         std::vector<std::vector<uint64_t>>{{2}, {1, 0, uint64_t{1} << 32}, {std::numeric_limits<uint64_t>::max()}}) {
      SCOPED_TRACE(name);
      auto node = MakeOrderingCall(name, keys, &order);
      ExecEngine engine;
      auto status = engine.Compile(node, registry);
      ASSERT_TRUE(status.ok()) << status.ToString();
      RetType result;
      status = engine.Execute(nullptr, &result);
      EXPECT_FALSE(status.ok());
      EXPECT_NE(status.ToString().find("order index out of range"), std::string::npos) << status.ToString();
      EXPECT_TRUE(std::get<std::vector<uint64_t>>(result).empty());
    }
    const std::vector<uint64_t> order{0};
    auto node = MakeOrderingCall(name, std::vector<int32_t>{}, &order);
    ExecEngine engine;
    ASSERT_TRUE(engine.Compile(node, registry).ok());
    RetType result;
    EXPECT_FALSE(engine.Execute(nullptr, &result).ok());
    EXPECT_TRUE(std::get<std::vector<uint64_t>>(result).empty());
  }
}

TEST(ListOrderingTest, RuntimeInputsRemainUnmodifiedAcrossContextReuse) {
  struct Input {
    I32ListStruct keys;
    U64ListStruct order;
  };
  auto load_keys = +[](void *input) { return static_cast<Input *>(input)->keys; };
  auto load_order = +[](void *input) { return static_cast<Input *>(input)->order; };
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  ASSERT_TRUE(
      registry
          ->RegisterReadOnlyCFunc({"keys", {ValueType::kPtr}, ValueType::kI32List}, reinterpret_cast<void *>(load_keys))
          .ok());
  ASSERT_TRUE(registry
                  ->RegisterReadOnlyCFunc({"order", {ValueType::kPtr}, ValueType::kU64List},
                                          reinterpret_cast<void *>(load_order))
                  .ok());
  auto load = [](const char *name) -> std::unique_ptr<ExecNode> {
    std::vector<std::unique_ptr<ExecNode>> args;
    args.emplace_back(std::make_unique<EntryArgumentNode>());
    return std::make_unique<FunctionNode>(name, std::move(args));
  };
  std::vector<std::unique_ptr<ExecNode>> args;
  args.emplace_back(load("keys"));
  args.emplace_back(load("order"));
  std::unique_ptr<ExecNode> node = std::make_unique<FunctionNode>("ArgSortAsc", std::move(args));
  ExecEngine engine;
  ASSERT_TRUE(engine.Compile(node, registry).ok());
  std::vector<int32_t> keys{2, 1, 2, 0};
  std::vector<uint64_t> order{2, 0, 1, 3};
  const auto original_keys = keys;
  const auto original_order = order;
  Input input{{keys.data(), keys.size()}, {order.data(), order.size()}};
  ExecContext context(4096);
  RetType first;
  ASSERT_TRUE(engine.Execute(context, &input, &first).ok());
  EXPECT_EQ(std::get<std::vector<uint64_t>>(first), (std::vector<uint64_t>{3, 1, 2, 0}));
  EXPECT_EQ(keys, original_keys);
  EXPECT_EQ(order, original_order);
  std::reverse(order.begin(), order.end());
  RetType second;
  ASSERT_TRUE(engine.Execute(context, &input, &second).ok());
  EXPECT_EQ(std::get<std::vector<uint64_t>>(second), (std::vector<uint64_t>{3, 1, 0, 2}));
  EXPECT_EQ(std::get<std::vector<uint64_t>>(first), (std::vector<uint64_t>{3, 1, 2, 0}));
  EXPECT_EQ(keys, original_keys);
  EXPECT_EQ(order, (std::vector<uint64_t>{3, 1, 0, 2}));
}

TEST(ListOrderingTest, ArgSortAndStringSortSurviveSaveLoadWithFreshRegistry) {
  const std::vector<uint64_t> order{2, 1, 0};
  for (const char *name : {"ArgSortAsc", "ArgSortDesc", "SortAsc", "SortDesc"}) {
    SCOPED_TRACE(name);
    std::unique_ptr<FunctionRegistry> registry;
    ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
    const bool is_arg_sort = std::string(name).find("ArgSort") == 0;
    auto node = MakeOrderingCall(name, std::vector<std::string>{"b", "a", "b"}, is_arg_sort ? &order : nullptr);
    ExecEngineOption option;
    option.enable_save_compiled = true;
    std::string artifact;
    RetType expected;
    {
      ExecEngine engine(option);
      ASSERT_TRUE(engine.Compile(node, registry).ok());
      ASSERT_TRUE(engine.Execute(nullptr, &expected).ok());
      ASSERT_TRUE(engine.SaveCompiled(&artifact).ok());
    }
    registry.reset();
    ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
    ExecEngine loaded;
    auto status = loaded.LoadCompiled(artifact, registry);
    ASSERT_TRUE(status.ok()) << status.ToString();
    RetType result;
    ASSERT_TRUE(loaded.Execute(nullptr, &result).ok());
    EXPECT_EQ(result, expected);
  }
}

}  // namespace
}  // namespace jitfusion
