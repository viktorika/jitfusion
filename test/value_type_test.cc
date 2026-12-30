/*
 * @Author: victorika
 * @Date: 2026-12-28 10:00:00
 * @Last Modified by: victorika
 * @Last Modified time: 2026-12-28 10:00:00
 */
#include <algorithm>
#include <cstddef>
#include <numeric>
#include <random>
#include <string>
#include <thread>
#include <type_traits>
#include <unordered_map>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "type.h"

namespace jitfusion {
namespace {

template <typename T, typename = void>
struct IsOrdered : std::false_type {};
template <typename T>
struct IsOrdered<T, std::void_t<decltype(std::declval<T>() < std::declval<T>())>> : std::true_type {};

static_assert(std::is_trivially_copyable_v<ValueType>);
static_assert(!IsOrdered<ValueType>::value, "types must not be ordered by kind");
static_assert(ValueType::kI32List.GetKind() == TypeKind::kI32List);
static_assert(ValueType(TypeKind::kMap) == ValueType::kUnknown, "composite kinds need the factories");

const char* Classify(ValueType type) {
  switch (type) {
    case ValueType::kI32:
      return "i32";
    case ValueType::kI32List:
      return "i32list";
    case TypeKind::kList:
      return "list";
    case TypeKind::kMap:
      return "map";
    default:
      return "other";
  }
}

ValueType Row() { return ValueType::Struct({ValueType::kI64, ValueType::kStringList}); }

TEST(ValueTypeTest, BuiltinTypesKeepTheirNames) {
  EXPECT_EQ(ValueType::kI32.ToString(), "i32");
  EXPECT_EQ(ValueType::kStringList.ToString(), "stringlist");
  EXPECT_EQ(TypeHelper::TypeToString(ValueType::kPtr), "ptr");
  EXPECT_TRUE(ValueType::kF64List.IsBuiltin());
}

TEST(ValueTypeTest, ListsOfBuiltinValuesAreBuiltinLists) {
  EXPECT_EQ(ValueType::List(ValueType::kI32), ValueType::kI32List);
  EXPECT_EQ(ValueType::List(ValueType::kString), ValueType::kStringList);
  EXPECT_EQ(ValueType::kF32List.GetElementType(), ValueType::kF32);
  EXPECT_EQ(ValueType::kString.GetElementType(), ValueType::kUnknown);
  // The TypeHelper list predicate covers builtin lists only.
  EXPECT_TRUE(TypeHelper::IsBuiltinListType(ValueType::kI32List));
  EXPECT_FALSE(TypeHelper::IsBuiltinListType(ValueType::List(ValueType::kI32List)));
  EXPECT_FALSE(TypeHelper::IsBuiltinListType(ValueType::kString));
}

TEST(ValueTypeTest, NestedTypesAreInternedByStructure) {
  const auto build = [](ValueType key) {
    return ValueType::Map(ValueType::kString, ValueType::List(ValueType::Map(key, ValueType::Set(Row()))));
  };
  const auto type = build(ValueType::kI64);
  EXPECT_EQ(type, build(ValueType::kI64));
  EXPECT_EQ(type.Hash(), build(ValueType::kI64).Hash());
  EXPECT_NE(type, build(ValueType::kI32));
  EXPECT_FALSE(type.IsBuiltin());
  EXPECT_EQ(type.ToString(), "map<string, list<map<i64, set<struct<i64, stringlist>>>>>");
  EXPECT_NE(ValueType::List(ValueType::kI32List), ValueType::Set(ValueType::kI32List));
  EXPECT_NE(Row(), ValueType::Struct({ValueType::kStringList, ValueType::kI64}));

  ValueType deep = ValueType::kF64;
  ValueType deep_again = ValueType::kF64;
  for (int i = 0; i < 100; ++i) {
    deep = ValueType::List(deep);
    deep_again = ValueType::List(deep_again);
  }
  EXPECT_EQ(deep, deep_again);
}

TEST(ValueTypeTest, AccessorsDescribeTheStructure) {
  const auto map = ValueType::Map(ValueType::kString, ValueType::List(ValueType::kI32List));
  EXPECT_EQ(map.GetKind(), TypeKind::kMap);
  EXPECT_EQ(map.GetKeyType(), ValueType::kString);
  EXPECT_EQ(map.GetMappedType().GetElementType(), ValueType::kI32List);
  EXPECT_EQ(map.GetElementType(), ValueType::kUnknown);
  EXPECT_EQ(ValueType::kI32List.GetKeyType(), ValueType::kUnknown);
  EXPECT_EQ(ValueType::Set(ValueType::kU8).GetElementType(), ValueType::kU8);

  const auto row = Row();
  ASSERT_EQ(row.GetFieldCount(), 2U);
  EXPECT_EQ(row.GetFieldType(0), ValueType::kI64);
  EXPECT_EQ(row.GetFieldType(1), ValueType::kStringList);
  EXPECT_EQ(row.GetFieldType(2), ValueType::kUnknown);
  EXPECT_EQ(map.GetFieldCount(), 0U);
}

TEST(ValueTypeTest, InvalidArgumentsYieldUnknown) {
  EXPECT_EQ(ValueType::List(ValueType::kVoid), ValueType::kUnknown);
  EXPECT_EQ(ValueType::Set(ValueType::kUnknown), ValueType::kUnknown);
  EXPECT_EQ(ValueType::Map(ValueType::kI64, ValueType::kVoid), ValueType::kUnknown);
  EXPECT_EQ(ValueType::Struct({}), ValueType::kUnknown);
  EXPECT_EQ(ValueType::Struct({ValueType::kI32, ValueType::kVoid}), ValueType::kUnknown);
  EXPECT_EQ(ValueType::List(ValueType::Struct({})), ValueType::kUnknown);
}

TEST(ValueTypeTest, OpaqueTypesAreIdentifiedByNameAndParameters) {
  const auto bag = ValueType::Opaque("bag", {ValueType::kI64});
  EXPECT_EQ(bag.GetKind(), TypeKind::kOpaque);
  EXPECT_EQ(bag, ValueType::Opaque("bag", {ValueType::kI64}));
  EXPECT_NE(bag, ValueType::Opaque("bag", {ValueType::kI32}));
  EXPECT_NE(bag, ValueType::Opaque("sack", {ValueType::kI64}));
  EXPECT_NE(bag, ValueType::Opaque("bag"));
  EXPECT_EQ(bag.ToString(), "bag<i64>");
  EXPECT_EQ(ValueType::Opaque("bloom_filter").ToString(), "bloom_filter");

  // Names must be identifiers that no other type is spelled as.
  for (const char* name : {"", "1a", "a-b", "i32", "ptr", "unknown", "list", "set", "map", "struct"}) {
    EXPECT_EQ(ValueType::Opaque(name), ValueType::kUnknown) << name;
  }
  EXPECT_EQ(ValueType::Opaque("bag", {ValueType::kVoid}), ValueType::kUnknown);
}

TEST(ValueTypeTest, SwitchesSeeKinds) {
  EXPECT_STREQ(Classify(ValueType::kI32), "i32");
  EXPECT_STREQ(Classify(ValueType::List(ValueType::kI32)), "i32list");
  EXPECT_STREQ(Classify(ValueType::List(ValueType::kI32List)), "list");
  EXPECT_STREQ(Classify(ValueType::Map(ValueType::kI32, ValueType::kI32)), "map");
  EXPECT_STREQ(Classify(ValueType::kF32), "other");
}

TEST(ValueTypeTest, WorksAsHashKey) {
  std::unordered_map<ValueType, int> ids;
  ids[ValueType::kI32] = 1;
  ids[ValueType::List(ValueType::kI32List)] = 2;
  ids[Row()] = 3;
  EXPECT_EQ(ids.at(ValueType::List(ValueType::List(ValueType::kI32))), 2);
  EXPECT_EQ(ids.at(Row()), 3);
  EXPECT_EQ(ids.count(ValueType::kI32List), 0U);
}

TEST(ValueTypeTest, ConcurrentConstructionYieldsTheSameHandles) {
  constexpr int kThreads = 8;
  constexpr int kTypes = 500;
  std::vector<std::vector<ValueType>> results(kThreads, std::vector<ValueType>(kTypes));
  std::vector<std::thread> threads;
  threads.reserve(kThreads);
  for (int t = 0; t < kThreads; ++t) {
    threads.emplace_back([t, &results] {
      std::vector<int> order(kTypes);
      std::iota(order.begin(), order.end(), 0);
      std::shuffle(order.begin(), order.end(), std::mt19937(t));
      for (const int i : order) {
        // Type i is a struct with i + 1 fields, so every type is distinct.
        const auto row =
            ValueType::Struct(std::vector<ValueType>(static_cast<size_t>(i) + 1, ValueType::Set(ValueType::kI32List)));
        results[t][i] = ValueType::Map(ValueType::kI64, row);
      }
    });
  }
  for (auto& thread : threads) {
    thread.join();
  }
  for (int t = 1; t < kThreads; ++t) {
    EXPECT_EQ(results[t], results[0]);
  }
  EXPECT_EQ(results[0][1].ToString(), "map<i64, struct<set<i32list>, set<i32list>>>");
}

}  // namespace
}  // namespace jitfusion
