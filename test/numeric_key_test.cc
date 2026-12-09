/*
 * @Author: victorika
 * @Date: 2026-12-09 17:09:09
 * @Last Modified by:   victorika
 * @Last Modified time: 2026-12-09 17:09:09
 */
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <string>
#include <type_traits>
#include <vector>

#include "exec_engine.h"
#include "exec_node.h"
#include "function_registry.h"
#include "gtest/gtest.h"
#include "type.h"

namespace jitfusion {
namespace {

template <typename T>
class NumericKeyTest : public ::testing::Test {
 public:
  using Bits = std::conditional_t<std::is_same_v<T, float>, uint32_t, uint64_t>;

  void SetUp() override { ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry_).ok()); }

  static Bits ToBits(T value) {
    Bits bits;
    static_assert(sizeof(bits) == sizeof(value));
    std::memcpy(&bits, &value, sizeof(bits));
    return bits;
  }

  static T PayloadNaN() {
    const Bits bits = ToBits(std::numeric_limits<T>::quiet_NaN()) | Bits{1};
    T value;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
  }

  static std::vector<T> MixedKeys() {
    const T nan = std::numeric_limits<T>::quiet_NaN();
    const T inf = std::numeric_limits<T>::infinity();
    return {T(1), PayloadNaN(), T(-0.0), T(1), nan, T(0), -nan, -inf, inf, -inf, -PayloadNaN()};
  }

  static std::unique_ptr<ExecNode> MakeCall(const std::string &name, const std::vector<std::vector<T>> &lists) {
    std::vector<std::unique_ptr<ExecNode>> args;
    for (const auto &list : lists) {
      args.emplace_back(std::make_unique<ConstantListValueNode>(list));
    }
    return std::make_unique<FunctionNode>(name, std::move(args));
  }

  void Run(std::unique_ptr<ExecNode> expr, RetType *result) {
    ExecEngine engine;
    auto status = engine.Compile(expr, registry_);
    ASSERT_TRUE(status.ok()) << status.ToString();
    status = engine.Execute(nullptr, result);
    ASSERT_TRUE(status.ok()) << status.ToString();
  }

  void CheckPreservedKeys(const char *name, const std::vector<T> &keys, const std::vector<T> &expected) {
    SCOPED_TRACE(name);
    auto expr = MakeCall(name, {keys});
    if (std::string(name) == "GroupKeys") {
      static_cast<FunctionNode *>(expr.get())->AppendArgs(MakeCall("GroupIndex", {keys}));
    }
    RetType result;
    ASSERT_NO_FATAL_FAILURE(Run(std::move(expr), &result));
    const auto &actual = std::get<std::vector<T>>(result);
    ASSERT_EQ(actual.size(), expected.size());
    for (size_t i = 0; i < expected.size(); ++i) {
      EXPECT_EQ(ToBits(actual[i]), ToBits(expected[i])) << "index=" << i;
    }
  }

  std::unique_ptr<FunctionRegistry> registry_;
};

using NumericKeyTypes = ::testing::Types<float, double>;
TYPED_TEST_SUITE(NumericKeyTest, NumericKeyTypes);

TYPED_TEST(NumericKeyTest, GroupIndexSharesNaNsAndSignedZeros) {
  ASSERT_NE(this->ToBits(this->PayloadNaN()), this->ToBits(std::numeric_limits<TypeParam>::quiet_NaN()));
  RetType result;
  ASSERT_NO_FATAL_FAILURE(this->Run(this->MakeCall("GroupIndex", {this->MixedKeys()}), &result));
  const std::vector<uint32_t> expected = {0, 1, 2, 0, 1, 2, 1, 3, 4, 3, 1};
  EXPECT_EQ(std::get<std::vector<uint32_t>>(result), expected);
}

TYPED_TEST(NumericKeyTest, GroupKeysPreservesFirstNaNAndZero) {
  const TypeParam inf = std::numeric_limits<TypeParam>::infinity();
  const std::vector<TypeParam> expected = {TypeParam(1), this->PayloadNaN(), TypeParam(-0.0), -inf, inf};
  ASSERT_NO_FATAL_FAILURE(this->CheckPreservedKeys("GroupKeys", this->MixedKeys(), expected));
  ASSERT_NO_FATAL_FAILURE(this->CheckPreservedKeys("GroupKeys", {TypeParam(0), TypeParam(-0.0)}, {TypeParam(0)}));
}

TYPED_TEST(NumericKeyTest, UniquePreservesFirstNaNAndZero) {
  const TypeParam inf = std::numeric_limits<TypeParam>::infinity();
  const std::vector<TypeParam> expected = {TypeParam(1), this->PayloadNaN(), TypeParam(-0.0), -inf, inf};
  ASSERT_NO_FATAL_FAILURE(this->CheckPreservedKeys("Unique", this->MixedKeys(), expected));
  ASSERT_NO_FATAL_FAILURE(this->CheckPreservedKeys("Unique", {TypeParam(0), TypeParam(-0.0)}, {TypeParam(0)}));
}

TYPED_TEST(NumericKeyTest, CountDistinctSharesNaNsAndSignedZeros) {
  RetType result;
  ASSERT_NO_FATAL_FAILURE(this->Run(this->MakeCall("CountDistinct", {this->MixedKeys()}), &result));
  EXPECT_EQ(std::get<uint32_t>(result), 5u);
}

TYPED_TEST(NumericKeyTest, LookupMatchesFirstNaNAndZero) {
  const TypeParam nan = std::numeric_limits<TypeParam>::quiet_NaN();
  const TypeParam inf = std::numeric_limits<TypeParam>::infinity();
  const std::vector<TypeParam> a = {nan,  -nan, this->PayloadNaN(), TypeParam(0), TypeParam(-0.0),
                                    -inf, inf,  TypeParam(7)};
  const std::vector<TypeParam> b = {TypeParam(1), -this->PayloadNaN(), TypeParam(-0.0), nan, TypeParam(0), inf, -inf};
  RetType result;
  ASSERT_NO_FATAL_FAILURE(this->Run(this->MakeCall("ListLookupIndex", {a, b}), &result));
  const std::vector<uint32_t> expected = {1, 1, 1, 2, 2, 6, 5, std::numeric_limits<uint32_t>::max()};
  EXPECT_EQ(std::get<std::vector<uint32_t>>(result), expected);
}

TYPED_TEST(NumericKeyTest, LookupNaNMissesWhenAbsent) {
  const TypeParam nan = std::numeric_limits<TypeParam>::quiet_NaN();
  RetType result;
  ASSERT_NO_FATAL_FAILURE(this->Run(this->MakeCall("ListLookupIndex", {{nan, TypeParam(0)}, {TypeParam(0)}}), &result));
  const std::vector<uint32_t> expected = {std::numeric_limits<uint32_t>::max(), 0};
  EXPECT_EQ(std::get<std::vector<uint32_t>>(result), expected);
}

TYPED_TEST(NumericKeyTest, EmptyInputs) {
  RetType result;
  ASSERT_NO_FATAL_FAILURE(this->Run(this->MakeCall("GroupIndex", {{}}), &result));
  EXPECT_TRUE(std::get<std::vector<uint32_t>>(result).empty());
  ASSERT_NO_FATAL_FAILURE(this->Run(this->MakeCall("Unique", {{}}), &result));
  EXPECT_TRUE(std::get<std::vector<TypeParam>>(result).empty());
  ASSERT_NO_FATAL_FAILURE(this->Run(this->MakeCall("CountDistinct", {{}}), &result));
  EXPECT_EQ(std::get<uint32_t>(result), 0u);
  ASSERT_NO_FATAL_FAILURE(this->Run(this->MakeCall("ListLookupIndex", {{}, {}}), &result));
  EXPECT_TRUE(std::get<std::vector<uint32_t>>(result).empty());
}

TYPED_TEST(NumericKeyTest, RepeatedNaNKeys) {
  const std::vector<TypeParam> keys(8192, this->PayloadNaN());
  RetType result;
  ASSERT_NO_FATAL_FAILURE(this->Run(this->MakeCall("GroupIndex", {keys}), &result));
  ASSERT_EQ(std::get<std::vector<uint32_t>>(result), std::vector<uint32_t>(keys.size(), 0));
  ASSERT_NO_FATAL_FAILURE(this->CheckPreservedKeys("Unique", keys, {this->PayloadNaN()}));
  ASSERT_NO_FATAL_FAILURE(this->Run(this->MakeCall("CountDistinct", {keys}), &result));
  EXPECT_EQ(std::get<uint32_t>(result), 1u);
  ASSERT_NO_FATAL_FAILURE(this->Run(this->MakeCall("ListLookupIndex", {keys, keys}), &result));
  EXPECT_EQ(std::get<std::vector<uint32_t>>(result), std::vector<uint32_t>(keys.size(), 0));
}

TYPED_TEST(NumericKeyTest, ScalarNaNEqualityIsUnchanged) {
  const TypeParam nan = std::numeric_limits<TypeParam>::quiet_NaN();
  RetType result;
  auto equal = std::make_unique<BinaryOPNode>(BinaryOPType::kEqual, std::make_unique<ConstantValueNode>(nan),
                                              std::make_unique<ConstantValueNode>(nan));
  ASSERT_NO_FATAL_FAILURE(this->Run(std::move(equal), &result));
  EXPECT_EQ(std::get<uint8_t>(result), 0u);
  auto not_equal = std::make_unique<BinaryOPNode>(BinaryOPType::kNotEqual, std::make_unique<ConstantValueNode>(nan),
                                                  std::make_unique<ConstantValueNode>(nan));
  ASSERT_NO_FATAL_FAILURE(this->Run(std::move(not_equal), &result));
  EXPECT_EQ(std::get<uint8_t>(result), 1u);
}

TYPED_TEST(NumericKeyTest, FindStillDoesNotMatchNaN) {
  const TypeParam nan = std::numeric_limits<TypeParam>::quiet_NaN();
  std::vector<std::unique_ptr<ExecNode>> args;
  args.emplace_back(std::make_unique<ConstantListValueNode>(std::vector<TypeParam>{nan}));
  args.emplace_back(std::make_unique<ConstantValueNode>(nan));
  RetType result;
  ASSERT_NO_FATAL_FAILURE(this->Run(std::make_unique<FunctionNode>("Find", std::move(args)), &result));
  EXPECT_EQ(std::get<uint32_t>(result), std::numeric_limits<uint32_t>::max());
}

}  // namespace
}  // namespace jitfusion
