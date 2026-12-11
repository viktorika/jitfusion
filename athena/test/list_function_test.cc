/*
 * @Author: victorika
 * @Date: 2026-05-09 14:40:12
 * @Last Modified by: victorika
 * @Last Modified time: 2026-12-11 14:24:36
 */
#include <limits>

#include "gtest/gtest.h"
#include "test_helper.h"

using athena::AthenaExpression;
using athena::FunctionRegistry;
using athena::FunctionRegistryFactory;
using athena::FunctionSignature;
using athena::RetType;
using athena::ValueType;
using test::LoadF64List;
using test::LoadI32List;
using test::LoadStringList;

namespace {

void CheckDocumentedListExample(const std::string& code, const RetType& expected) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  AthenaExpression expression;
  const auto status = expression.Compile(code, registry);
  ASSERT_TRUE(status.ok()) << status.ToString();
  RetType result;
  ASSERT_TRUE(expression.Execute(nullptr, &result).ok());
  EXPECT_EQ(result, expected);
}

}  // namespace

TEST(ListFunctionTest, DocumentedGroupingExample) {
  const std::string setup = R"(
    keys = ["a", "b", "a"];
    values = [10, 20, 30];
    ids = GroupIndex(keys);
    unique_keys = GroupKeys(keys, ids);
    totals = GroupSum(values, ids);
  )";
  ASSERT_NO_FATAL_FAILURE(CheckDocumentedListExample(setup + "ids;", std::vector<uint64_t>{0, 1, 0}));
  ASSERT_NO_FATAL_FAILURE(CheckDocumentedListExample(setup + "unique_keys;", std::vector<std::string>{"a", "b"}));
  ASSERT_NO_FATAL_FAILURE(CheckDocumentedListExample(setup + "totals;", std::vector<int64_t>{40, 20}));
}

TEST(ListFunctionTest, DocumentedBitmapExample) {
  const std::string setup = R"(
    values = [10, 20, 30];
    bitmap = GenLargeBitmap(values, 15);
    selected = FilterByBitmap(values, bitmap);
  )";
  ASSERT_NO_FATAL_FAILURE(CheckDocumentedListExample(setup + "bitmap;", std::vector<uint8_t>{6}));
  ASSERT_NO_FATAL_FAILURE(CheckDocumentedListExample(setup + "selected;", std::vector<int32_t>{20, 30}));
  ASSERT_NO_FATAL_FAILURE(
      CheckDocumentedListExample(setup + "IfByBitmap(bitmap, values, 0);", std::vector<int32_t>{0, 20, 30}));
  ASSERT_NO_FATAL_FAILURE(
      CheckDocumentedListExample("FilterByBitmap([10, 20, 30], [5u8]);", std::vector<int32_t>{10, 30}));
}

TEST(ListFunctionTest, Test1) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kI32List);
  EXPECT_TRUE(func_registry->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadI32List)).ok());
  std::string code = R"(
  a = load(entry_arg, 0);
  b = load(entry_arg, 1);
  r = a + b;
  )";
  ASSERT_TRUE(athena.Compile(code, func_registry).ok());
  RetType ret;
  std::array<std::vector<int32_t>, 2> value = {std::vector<int32_t>{0, 1, 2, 3, 4}, {0, 1, 4, 9, 16}};
  ASSERT_TRUE(athena.Execute(value.data(), &ret).ok());
  std::vector<int32_t> expect{0, 1, 2, 3, 4, 0, 1, 4, 9, 16};
  EXPECT_EQ(std::get<std::vector<std::int32_t>>(ret), expect);
}

TEST(ListFunctionTest, Test2) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kI32List);
  EXPECT_TRUE(func_registry->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadI32List)).ok());
  std::string code = R"(
  a = load(entry_arg, 0);
  b = load(entry_arg, 1);
  r = a + b + a + b;
  )";
  ASSERT_TRUE(athena.Compile(code, func_registry).ok());
  RetType ret;
  std::array<std::vector<int32_t>, 2> value = {std::vector<int32_t>{0, 1, 2, 3, 4}, {0, 1, 4, 9, 16}};
  ASSERT_TRUE(athena.Execute(value.data(), &ret).ok());
  std::vector<int32_t> expect{0, 1, 2, 3, 4, 0, 1, 4, 9, 16, 0, 1, 2, 3, 4, 0, 1, 4, 9, 16};
  EXPECT_EQ(std::get<std::vector<std::int32_t>>(ret), expect);
}

TEST(ListFunctionTest, Test3) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kI32List);
  EXPECT_TRUE(func_registry->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadI32List)).ok());
  std::string code = R"(
  a = load(entry_arg, 0);
  b = load(entry_arg, 1);
  r = (a + b + [0, 1, 2, 3, 4, 0, 1, 4, 9, 16]);
  )";
  ASSERT_TRUE(athena.Compile(code, func_registry).ok());
  RetType ret;
  std::array<std::vector<int32_t>, 2> value = {std::vector<int32_t>{0, 1, 2, 3, 4}, {0, 1, 4, 9, 16}};
  ASSERT_TRUE(athena.Execute(value.data(), &ret).ok());
  std::vector<int32_t> expect{0, 1, 2, 3, 4, 0, 1, 4, 9, 16, 0, 1, 2, 3, 4, 0, 1, 4, 9, 16};
  EXPECT_EQ(std::get<std::vector<std::int32_t>>(ret), expect);
}

TEST(ListFunctionTest, Test4) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kI32List);
  EXPECT_TRUE(func_registry->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadI32List)).ok());
  std::string code = R"(
  a = load(entry_arg, 0);
  b = load(entry_arg, 1);
  r = (1 in a and 1 in b);
  )";
  ASSERT_TRUE(athena.Compile(code, func_registry).ok());
  RetType ret;
  std::array<std::vector<int32_t>, 2> value = {std::vector<int32_t>{0, 1, 2, 3, 4}, {0, 1, 4, 9, 16}};
  ASSERT_TRUE(athena.Execute(value.data(), &ret).ok());
  EXPECT_EQ(std::get<uint8_t>(ret), true);
}

TEST(ListFunctionTest, Test5) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kStringList);
  EXPECT_TRUE(func_registry->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadStringList)).ok());
  std::string code = R"(
  a = load(entry_arg, 0);
  b = load(entry_arg, 1);
  r = a + b;
  )";
  ASSERT_TRUE(athena.Compile(code, func_registry).ok());
  std::vector<std::vector<std::string>> value = {{"abcde", "fghij"}, {"abcde", "fghij"}};
  RetType ret;
  ASSERT_TRUE(athena.Execute(value.data(), &ret).ok());
  std::vector<std::string> expect = {"abcde", "fghij", "abcde", "fghij"};
  EXPECT_EQ(std::get<std::vector<std::string>>(ret), expect);
}

TEST(ListFunctionTest, Test6) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kStringList);
  EXPECT_TRUE(func_registry->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadStringList)).ok());
  std::string code = R"(
  a = load(entry_arg, 0);
  b = load(entry_arg, 1);
  r = "abcde" in (a + b);
  )";
  ASSERT_TRUE(athena.Compile(code, func_registry).ok());
  std::vector<std::vector<std::string>> value = {{"abcde", "fghij"}, {"abcde", "fghij"}};
  RetType ret;
  ASSERT_TRUE(athena.Execute(value.data(), &ret).ok());
  EXPECT_EQ(std::get<uint8_t>(ret), true);
}

TEST(ListFunctionTest, Test7) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kF64List);
  EXPECT_TRUE(func_registry->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadF64List)).ok());
  std::string code = R"(
  a = load(entry_arg, 0);
  b = load(entry_arg, 1);
  r = 22.22 in (a + b);
  )";
  ASSERT_TRUE(athena.Compile(code, func_registry).ok());
  std::vector<std::vector<double>> value = {{11.11, 22.22}, {33333.33333, 44444.44444}};
  RetType ret;
  ASSERT_TRUE(athena.Execute(value.data(), &ret).ok());
  EXPECT_EQ(std::get<uint8_t>(ret), true);
}

TEST(ListFunctionTest, Test8) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kF64List);
  EXPECT_TRUE(func_registry->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadF64List)).ok());
  std::string code = R"(
  a = load(entry_arg, 0);
  b = load(entry_arg, 1);
  r = Len((a + b) + (a + b) + (b + a) + (b + a));
  )";
  ASSERT_TRUE(athena.Compile(code, func_registry).ok());
  std::vector<std::vector<double>> value = {{11.11, 22.22}, {33333.33333, 44444.44444}};
  RetType ret;
  ASSERT_TRUE(athena.Execute(value.data(), &ret).ok());
  EXPECT_EQ(std::get<uint64_t>(ret), 16U);
}

TEST(ListFunctionTest, GroupIndexReturns64BitIDs) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  for (const std::string& keys : {std::string("[3, 1, 3]"), std::string(R"(["a", "b", "a"])")}) {
    SCOPED_TRACE(keys);
    AthenaExpression expression;
    auto status = expression.Compile("r = GroupIndex(" + keys + ");", registry);
    ASSERT_TRUE(status.ok()) << status.ToString();
    RetType result;
    status = expression.Execute(nullptr, &result);
    ASSERT_TRUE(status.ok()) << status.ToString();
    EXPECT_EQ(std::get<std::vector<uint64_t>>(result), (std::vector<uint64_t>{0, 1, 0}));
  }
}

TEST(ListFunctionTest, GroupAggregationsUse64BitIDs) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  for (const std::string& name : {std::string("GroupKeys"), std::string("GroupSum"), std::string("GroupMax"),
                                  std::string("GroupMin"), std::string("GroupAvg")}) {
    SCOPED_TRACE(name);
    AthenaExpression expression;
    const std::string code = "ids = GroupIndex([3, 1, 3]); r = " + name + "([10, 20, 30], ids);";
    auto status = expression.Compile(code, registry);
    ASSERT_TRUE(status.ok()) << status.ToString();
    RetType result;
    status = expression.Execute(nullptr, &result);
    ASSERT_TRUE(status.ok()) << status.ToString();
    if (name == "GroupSum") {
      EXPECT_EQ(std::get<std::vector<int64_t>>(result), (std::vector<int64_t>{40, 20}));
    } else if (name == "GroupAvg") {
      EXPECT_EQ(std::get<std::vector<double>>(result), (std::vector<double>{20, 20}));
    } else {
      const int32_t first = name == "GroupMax" ? 30 : 10;
      EXPECT_EQ(std::get<std::vector<int32_t>>(result), (std::vector<int32_t>{first, 20}));
    }
  }
}

TEST(ListFunctionTest, GroupCountPreserves64BitGroupIDs) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  AthenaExpression expression;
  auto status = expression.Compile("r = GroupCount([0u64, 4294967313u64, 1u64]);", registry);
  ASSERT_TRUE(status.ok()) << status.ToString();
  RetType result;
  status = expression.Execute(nullptr, &result);
  ASSERT_TRUE(status.ok()) << status.ToString();
  EXPECT_EQ(std::get<uint64_t>(result), (uint64_t{1} << 32) + 18);
}

TEST(ListFunctionTest, LookupIndexReturns64BitPositions) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  for (const std::string& code : {std::string("r = ListLookupIndex([10u32, 20u32, 30u32], [30u32, 10u32]);"),
                                  std::string(R"(r = ListLookupIndex(["a", "b", "c"], ["c", "a"]);)")}) {
    SCOPED_TRACE(code);
    AthenaExpression expression;
    auto status = expression.Compile(code, registry);
    ASSERT_TRUE(status.ok()) << status.ToString();
    RetType result;
    status = expression.Execute(nullptr, &result);
    ASSERT_TRUE(status.ok()) << status.ToString();
    EXPECT_EQ(std::get<std::vector<uint64_t>>(result),
              (std::vector<uint64_t>{1, std::numeric_limits<uint64_t>::max(), 0}));
  }
}

TEST(ListFunctionTest, LookupIndexSharesFindMissSentinel) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  AthenaExpression expression;
  auto status = expression.Compile("raw = ListLookupIndex([10], [20]); r = GetAt(raw, 0u64) == FindMiss();", registry);
  ASSERT_TRUE(status.ok()) << status.ToString();
  RetType result;
  status = expression.Execute(nullptr, &result);
  ASSERT_TRUE(status.ok()) << status.ToString();
  EXPECT_EQ(std::get<uint8_t>(result), 1);
}

TEST(ListFunctionTest, CompactPreserves64BitPositions) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  for (const std::string name : {"ListCompactPositions", "ListCompactIndex"}) {
    SCOPED_TRACE(name);
    AthenaExpression expression;
    const std::string code =
        "r = " + name + "([4294967296u64, 18446744073709551615u64, 4294967295u64, 9223372036854775808u64]);";
    auto status = expression.Compile(code, registry);
    ASSERT_TRUE(status.ok()) << status.ToString();
    RetType result;
    status = expression.Execute(nullptr, &result);
    ASSERT_TRUE(status.ok()) << status.ToString();
    const std::vector<uint64_t> expected =
        name == "ListCompactPositions" ? std::vector<uint64_t>{0, 2, 3}
                                       : std::vector<uint64_t>{uint64_t{1} << 32, 4294967295, uint64_t{1} << 63};
    EXPECT_EQ(std::get<std::vector<uint64_t>>(result), expected);
  }
}

TEST(ListFunctionTest, GatherUses64BitPositions) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  AthenaExpression expression;
  const std::string code = R"(
    r = ListGather([10u32, 20u32],
                   [1u64, 4294967296u64, 9223372036854775809u64, 18446744073709551615u64], 42u32);
  )";
  auto status = expression.Compile(code, registry);
  ASSERT_TRUE(status.ok()) << status.ToString();
  RetType result;
  status = expression.Execute(nullptr, &result);
  ASSERT_TRUE(status.ok()) << status.ToString();
  EXPECT_EQ(std::get<std::vector<uint32_t>>(result), (std::vector<uint32_t>{20, 42, 42, 42}));
}

TEST(ListFunctionTest, LookupCompactGather64BitJoin) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  AthenaExpression expression;
  const std::string code = R"(
    raw = ListLookupIndex([10, 20, 30, 40], [30, 10]);
    idx = ListCompactIndex(raw);
    r = ListGather([300, 100], idx, -1);
  )";
  auto status = expression.Compile(code, registry);
  ASSERT_TRUE(status.ok()) << status.ToString();
  RetType result;
  status = expression.Execute(nullptr, &result);
  ASSERT_TRUE(status.ok()) << status.ToString();
  EXPECT_EQ(std::get<std::vector<int32_t>>(result), (std::vector<int32_t>{100, 300}));
}

TEST(ListFunctionTest, BucketizeReturns64BitPositions) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  AthenaExpression expression;
  auto status = expression.Compile("r = Bucketize([0u32, 10u32, 20u32, 30u32], [10u32, 20u32]);", registry);
  ASSERT_TRUE(status.ok()) << status.ToString();
  RetType result;
  status = expression.Execute(nullptr, &result);
  ASSERT_TRUE(status.ok()) << status.ToString();
  EXPECT_EQ(std::get<std::vector<uint64_t>>(result), (std::vector<uint64_t>{0, 1, 2, 2}));
}
