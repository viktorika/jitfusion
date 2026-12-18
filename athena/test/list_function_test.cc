/*
 * @Author: victorika
 * @Date: 2026-05-09 14:40:12
 * @Last Modified by: victorika
 * @Last Modified time: 2026-12-15 12:52:16
 */
#include <limits>
#include <sstream>

#include "gtest/gtest.h"
#include "ir_codegen_context.h"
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

TEST(ListFunctionTest, ListSliceSupportsMiddleSuffixAndEmptyResults) {
  ASSERT_NO_FATAL_FAILURE(
      CheckDocumentedListExample("ListSlice([10, 20, 30, 40, 50], 1u64, 3u64);", std::vector<int32_t>{20, 30, 40}));
  ASSERT_NO_FATAL_FAILURE(
      CheckDocumentedListExample("ListSlice([10, 20, 30, 40, 50], 3u32, 9u64);", std::vector<int32_t>{40, 50}));
  ASSERT_NO_FATAL_FAILURE(
      CheckDocumentedListExample("ListSlice([\"a\", \"b\", \"c\"], 1u64, 2u32);", std::vector<std::string>{"b", "c"}));
  for (const char* code : {"ListSlice([10, 20], 2u32, 1u32);", "ListSlice([10, 20], 1u64, 0u64);",
                           "ListSlice(Truncate([10], 0u64), 0u64, 1u64);"}) {
    SCOPED_TRACE(code);
    ASSERT_NO_FATAL_FAILURE(CheckDocumentedListExample(code, std::vector<int32_t>{}));
  }
}

TEST(ListFunctionTest, ListSliceComposesWithOtherListFunctionsAndConditionalArguments) {
  ASSERT_NO_FATAL_FAILURE(CheckDocumentedListExample(
      "ListSlice(ListSlice([10, 20, 30, 40, 50], 1u64, 4u64), 1u64, 2u64);", std::vector<int32_t>{30, 40}));
  ASSERT_NO_FATAL_FAILURE(
      CheckDocumentedListExample("SortDesc(ListSlice([10, 30, 20, 40], 1u64, 2u64));", std::vector<int32_t>{30, 20}));
  ASSERT_NO_FATAL_FAILURE(CheckDocumentedListExample(
      "ListGather([10, 20, 30], ListSlice(ArgSortDesc([10, 30, 20]), 1u64, 2u64), 0);", std::vector<int32_t>{30, 10}));
  ASSERT_NO_FATAL_FAILURE(CheckDocumentedListExample(
      "ListSlice(if(true, [10, 20, 30], [40]), if(true, 1u64, 0u64), if(false, 0u32, 2u32));",
      std::vector<int32_t>{20, 30}));
  ASSERT_NO_FATAL_FAILURE(
      CheckDocumentedListExample("if(true, ListSlice([10, 20], 1u64, 1u64), [30]);", std::vector<int32_t>{20}));
}

TEST(ListFunctionTest, ListSliceRejectsSignedIndicesAndInvalidSignatures) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  for (const char* code :
       {"ListSlice([1, 2], 0, 1u64);", "ListSlice([1, 2], 0u64, -1);", "ListSlice([1, 2], 0.0, 1u64);",
        "ListSlice(\"abc\", 0u64, 1u64);", "ListSlice([1, 2], 0u64);"}) {
    SCOPED_TRACE(code);
    AthenaExpression expression;
    EXPECT_FALSE(expression.Compile(code, registry).ok());
  }
}

TEST(ListFunctionTest, DocumentedMultiKeySortingExample) {
  const std::string setup = R"(
    category = ["b", "a", "a", "a", "b", "a"];
    score = [9.0, 8.0, 9.0, 9.0, 9.0, 9.0];
    name = ["z", "m", "z", "a", "a", "a"];
    ids = [100, 101, 102, 103, 104, 105];
    order = ArgSortAsc(name);
    order = ArgSortDesc(score, order);
    order = ArgSortAsc(category, order);
  )";
  ASSERT_NO_FATAL_FAILURE(CheckDocumentedListExample(setup + "order;", std::vector<uint64_t>{3, 5, 2, 1, 4, 0}));
  ASSERT_NO_FATAL_FAILURE(CheckDocumentedListExample(setup + "ListGather(ids, order, -1);",
                                                     std::vector<int32_t>{103, 105, 102, 101, 104, 100}));
  ASSERT_NO_FATAL_FAILURE(CheckDocumentedListExample(setup + "ListGather(name, order, \"\");",
                                                     std::vector<std::string>{"a", "a", "z", "m", "a", "z"}));
}

TEST(ListFunctionTest, ArgSortSupportsNestedCallsSubsetsAndConditionalExpressions) {
  ASSERT_NO_FATAL_FAILURE(CheckDocumentedListExample(
      "ArgSortAsc([2, 1, 2, 1], ArgSortDesc([10u64, 20u64, 30u64, 20u64]));", std::vector<uint64_t>{1, 3, 2, 0}));
  ASSERT_NO_FATAL_FAILURE(
      CheckDocumentedListExample("ArgSortDesc([10, 30, 20], [0u64, 2u64]);", std::vector<uint64_t>{2, 0}));
  ASSERT_NO_FATAL_FAILURE(CheckDocumentedListExample(
      "ArgSortAsc([\"b\", \"a\", \"b\"], if(true, [2u64, 0u64, 1u64], [0u64]));", std::vector<uint64_t>{1, 2, 0}));
}

TEST(ListFunctionTest, StringSortingWorksThroughDSL) {
  ASSERT_NO_FATAL_FAILURE(CheckDocumentedListExample("SortAsc([\"b\", \"\", \"aa\", \"a\"]);",
                                                     std::vector<std::string>{"", "a", "aa", "b"}));
  ASSERT_NO_FATAL_FAILURE(CheckDocumentedListExample("SortDesc([\"b\", \"\", \"aa\", \"a\"]);",
                                                     std::vector<std::string>{"b", "aa", "a", ""}));
}

TEST(ListFunctionTest, ArgSortInvalidIndicesReturnRuntimeErrorsAndContextCanBeReused) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  for (const char* name : {"ArgSortAsc", "ArgSortDesc"}) {
    SCOPED_TRACE(name);
    AthenaExpression expression;
    auto status = expression.Compile(std::string(name) + "([10, 20], [1u64, 4294967296u64]);", registry);
    ASSERT_TRUE(status.ok()) << status.ToString();
    athena::ExecContext context(4096);
    RetType result;
    status = expression.Execute(context, nullptr, &result);
    EXPECT_FALSE(status.ok());
    EXPECT_NE(status.ToString().find("order index out of range"), std::string::npos) << status.ToString();
    EXPECT_TRUE(std::get<std::vector<uint64_t>>(result).empty());
    ASSERT_TRUE(expression.Compile(std::string(name) + "([10, 20]);", registry).ok());
    ASSERT_TRUE(expression.Execute(context, nullptr, &result).ok());
  }
}

TEST(ListFunctionTest, ArgSortRejectsNonPositionIndexTypes) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  AthenaExpression expression;
  EXPECT_FALSE(expression.Compile("ArgSortAsc([10, 20], [0u32, 1u32]);", registry).ok());
  EXPECT_FALSE(expression.Compile("ArgSortDesc([10, 20], 0u64);", registry).ok());
}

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

TEST(ListFunctionTest, GroupAggregationsShareOneCountScan) {
  for (const std::string setup : {"a = GroupSum(values, ids); b = GroupMax(values, ids);",
                                  "n = GroupCount(ids); a = GroupSum(values, ids, n); b = GroupMax(values, ids, n);",
                                  "n = GroupCount(ids); a = GroupSum(values, ids, n); b = GroupMax(values, ids);"}) {
    SCOPED_TRACE(setup);
    std::unique_ptr<FunctionRegistry> registry;
    ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
    athena::ExecEngineOption option;
    option.dump_ir = true;
    AthenaExpression expression(option);
    auto status = expression.Compile(
        "values = [10i64, 20i64, 30i64]; ids = GroupIndex([3, 1, 3]); " + setup + " a + b;", registry);
    ASSERT_TRUE(status.ok()) << status.ToString();
    RetType result;
    status = expression.Execute(nullptr, &result);
    ASSERT_TRUE(status.ok()) << status.ToString();
    EXPECT_EQ(std::get<std::vector<int64_t>>(result), (std::vector<int64_t>{40, 20, 30, 20}));
    std::istringstream ir{std::string(expression.GetIRCode())};
    std::string line;
    size_t count_calls = 0;
    while (std::getline(ir, line)) {
      if (line.find("call ") != std::string::npos && line.find("__GroupCount(") != std::string::npos) {
        ++count_calls;
      }
    }
    EXPECT_EQ(count_calls, 1) << expression.GetIRCode();
  }
}

TEST(ListFunctionTest, InvalidGroupDoesNotStopUnrelatedComputation) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  auto store = +[](void* output, uint64_t value) { *static_cast<uint64_t*>(output) = value; };
  ASSERT_TRUE(registry
                  ->RegisterStoreCFunc({"store_len", {ValueType::kPtr, ValueType::kU64}, ValueType::kVoid},
                                       reinterpret_cast<void*>(store), 1)
                  .ok());
  AthenaExpression expression;
  auto status = expression.Compile(
      "bad = GroupSum([10, 20], [0u64, 1u64], 1u64); store_len(entry_arg, Len(bad) + 7u64); 3;", registry);
  ASSERT_TRUE(status.ok()) << status.ToString();
  uint64_t stored = 0;
  RetType result;
  status = expression.Execute(&stored, &result);
  ASSERT_TRUE(status.ok()) << status.ToString();
  EXPECT_EQ(stored, 7);
  EXPECT_EQ(std::get<int32_t>(result), 3);
}

TEST(ListFunctionTest, InvalidGroupCountsAndIDsReturnEmptyLists) {
  for (const std::string name : {"GroupKeys", "GroupSum", "GroupMax", "GroupMin", "GroupAvg"}) {
    SCOPED_TRACE(name);
    for (const std::string args :
         {"([10, 20, 30], [0u64, 1u64, 0u64], 3u32)", "([10, 20, 30], [0u64, 1u64, 0u64], 3u64)",
          "([10, 20], [0u64, 2u64])", "([10, 20], [0u64, 2u64], 3u64)", "([10], [18446744073709551615u64], 0u64)"}) {
      SCOPED_TRACE(args);
      auto code = "Len(" + name;
      code += args + ");";
      ASSERT_NO_FATAL_FAILURE(CheckDocumentedListExample(code, uint64_t{0}));
    }
  }
}

TEST(ListFunctionTest, SkippedGroupDoesNotPreventValidAggregation) {
  ASSERT_NO_FATAL_FAILURE(
      CheckDocumentedListExample("values = [10i64, 20i64, 30i64]; ids = GroupIndex([3, 1, 3]); "
                                 "bad = GroupSum(values, ids, 1u64); good = GroupMax(values, ids); bad + good;",
                                 std::vector<int64_t>{30, 20}));
}

TEST(ListFunctionTest, CheckedGroupWorksInsideConditionalExpressions) {
  for (const std::string code :
       {"Len(if(1, GroupSum([10], [0u64]), GroupSum([20], [0u64])));",
        "Len(if(0, GroupSum([10], [0u64], 0u64), GroupSum([20], [0u64])));",
        "Len(if(1, GroupSum([10], [0u64], 0u64), GroupSum([20], [0u64]))) + 1u64;",
        "Len(switch(1, GroupSum([10], [0u64]), 0, GroupSum([20], [0u64]), GroupSum([30], [0u64])));",
        "Len(switch(1, GroupSum([10], [0u64], 0u64), 0, GroupSum([20], [0u64]), GroupSum([30], [0u64]))) + 1u64;",
        "1 and (Len(GroupSum([10], [0u64])) == 1u64);", "1 and (Len(GroupSum([10], [0u64], 0u64)) == 0u64);"}) {
    SCOPED_TRACE(code);
    std::unique_ptr<FunctionRegistry> registry;
    ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
    AthenaExpression expression;
    auto status = expression.Compile(code, registry);
    ASSERT_TRUE(status.ok()) << status.ToString();
    RetType result;
    status = expression.Execute(nullptr, &result);
    ASSERT_TRUE(status.ok()) << status.ToString();
    if (code.find(" and ") != std::string::npos) {
      EXPECT_EQ(std::get<uint8_t>(result), 1);
    } else {
      EXPECT_EQ(std::get<uint64_t>(result), 1);
    }
  }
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

TEST(ListFunctionTest, BitmapCountOverrideCannotBypassValidation) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  ASSERT_TRUE(registry
                  ->RegisterLLVMIntrinicFunc(
                      {"CountBits", {ValueType::kU8List}, ValueType::kU64},
                      [](const auto&, const auto&, const auto&, jitfusion::IRCodeGenContext& ctx) -> llvm::Value* {
                        return ctx.builder.getInt64(0);
                      },
                      true)
                  .ok());
  AthenaExpression expression;
  auto status = expression.Compile("FilterByBitmap([10, 20, 30], [5u8]);", registry);
  ASSERT_TRUE(status.ok()) << status.ToString();
  RetType result;
  ASSERT_TRUE(expression.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<std::vector<int32_t>>(result), (std::vector<int32_t>{10, 30}));
  status = expression.Compile("FilterByBitmap([10, 20, 30], [5u8], CountBits([5u8]));", registry);
  ASSERT_TRUE(status.ok()) << status.ToString();
  ASSERT_TRUE(expression.Execute(nullptr, &result).ok());
  EXPECT_TRUE(std::get<std::vector<int32_t>>(result).empty());
}

TEST(ListFunctionTest, BitmapOverridesOnlyAffectTheirExactSignatures) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  ASSERT_TRUE(registry
                  ->RegisterLLVMIntrinicFunc(
                      {"FilterByBitmap",
                       {ValueType::kI32List, ValueType::kU8List, ValueType::kU64, ValueType::kPtr},
                       ValueType::kI32List},
                      [](const auto&, const auto&, const auto& args, auto&) { return args[0]; }, true)
                  .ok());
  AthenaExpression expression;
  auto status = expression.Compile("FilterByBitmap([10, 20, 30], [5u8], 2u64, exec_ctx);", registry);
  ASSERT_TRUE(status.ok()) << status.ToString();
  RetType result;
  ASSERT_TRUE(expression.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<std::vector<int32_t>>(result), (std::vector<int32_t>{10, 20, 30}));
  for (const std::string code :
       {"FilterByBitmap([10, 20, 30], [5u8]);", "FilterByBitmap([10, 20, 30], [5u8], 2u64);"}) {
    SCOPED_TRACE(code);
    status = expression.Compile(code, registry);
    ASSERT_TRUE(status.ok()) << status.ToString();
    ASSERT_TRUE(expression.Execute(nullptr, &result).ok());
    EXPECT_EQ(std::get<std::vector<int32_t>>(result), (std::vector<int32_t>{10, 30}));
  }
}

TEST(ListFunctionTest, BitmapFiltersShareOneCountScan) {
  for (const std::string setup :
       {"a = FilterByBitmap(values, bitmap); b = FilterByBitmap(other, bitmap);",
        "n = CountBits(bitmap); a = FilterByBitmap(values, bitmap, n); b = FilterByBitmap(other, bitmap, n);",
        "n = CountBits(bitmap); a = FilterByBitmap(values, bitmap, n); b = FilterByBitmap(other, bitmap);"}) {
    SCOPED_TRACE(setup);
    std::unique_ptr<FunctionRegistry> registry;
    ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
    athena::ExecEngineOption option;
    option.dump_ir = true;
    AthenaExpression expression(option);
    auto status = expression.Compile(
        "values = [10, 20, 30]; other = [40, 50, 60]; bitmap = GenLargeBitmap(values, 15); " + setup + " a + b;",
        registry);
    ASSERT_TRUE(status.ok()) << status.ToString();
    RetType result;
    ASSERT_TRUE(expression.Execute(nullptr, &result).ok());
    EXPECT_EQ(std::get<std::vector<int32_t>>(result), (std::vector<int32_t>{20, 30, 50, 60}));
    std::istringstream ir{std::string(expression.GetIRCode())};
    std::string line;
    size_t count_calls = 0;
    while (std::getline(ir, line)) {
      if (line.find("call ") != std::string::npos && line.find("__CountBits(") != std::string::npos) {
        ++count_calls;
      }
    }
    EXPECT_EQ(count_calls, 1) << expression.GetIRCode();
    EXPECT_EQ(expression.GetIRCode().find("filter.valid"), std::string_view::npos) << expression.GetIRCode();
  }
}

TEST(ListFunctionTest, InvalidBitmapCountDoesNotStopUnrelatedComputation) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  auto store = +[](void* output, uint64_t value) { *static_cast<uint64_t*>(output) = value; };
  ASSERT_TRUE(registry
                  ->RegisterStoreCFunc({"store_len", {ValueType::kPtr, ValueType::kU64}, ValueType::kVoid},
                                       reinterpret_cast<void*>(store), 1)
                  .ok());
  AthenaExpression expression;
  auto status = expression.Compile(
      "bad = FilterByBitmap([10, 20, 30], [5u8], 0u32); "
      "store_len(entry_arg, Len(bad) + 7u64); FilterByBitmap([10, 20, 30], [5u8]);",
      registry);
  ASSERT_TRUE(status.ok()) << status.ToString();
  uint64_t stored = 0;
  RetType result;
  ASSERT_TRUE(expression.Execute(&stored, &result).ok());
  EXPECT_EQ(stored, 7);
  EXPECT_EQ(std::get<std::vector<int32_t>>(result), (std::vector<int32_t>{10, 30}));
}

TEST(ListFunctionTest, CheckedBitmapFilterWorksInsideConditionalExpressions) {
  for (const std::string code :
       {"Len(if(1, FilterByBitmap([10, 20], [3u8], 2u32), FilterByBitmap([30], [1u8])));",
        "Len(if(0, FilterByBitmap([10, 20], [3u8], 0u64), FilterByBitmap([30], [1u8]))) + 1u64;",
        "Len(if(1, FilterByBitmap([10, 20], [3u8], 0u64), FilterByBitmap([30], [1u8]))) + 2u64;",
        "switch(Len(FilterByBitmap([10, 20], [3u8], 2u64)), 2u64, 0, 3u64, 4u64);",
        "switch(Len(FilterByBitmap([10, 20], [3u8], 0u64)), 3u64, 1, 2u64, 4u64);",
        "CastU64(1 and (Len(FilterByBitmap([10, 20], [3u8], 0u32)) == 0u64)) + 1u64;"}) {
    SCOPED_TRACE(code);
    ASSERT_NO_FATAL_FAILURE(CheckDocumentedListExample(code, uint64_t{2}));
  }
}

TEST(ListFunctionTest, LookupInternalHelpersCannotBeOverridden) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  for (const auto& signature :
       {FunctionSignature("__BuildLookupTableInt", {ValueType::kI32List, ValueType::kPtr}, ValueType::kPtr),
        FunctionSignature("__LookupTableInt", {ValueType::kI32List, ValueType::kPtr, ValueType::kPtr},
                          ValueType::kU64List)}) {
    auto status = registry->RegisterLLVMIntrinicFunc(
        signature, [](const auto&, const auto&, const auto&, auto&) { return static_cast<llvm::Value*>(nullptr); },
        true);
    ASSERT_FALSE(status.ok());
    EXPECT_NE(status.ToString().find("cannot override internal function"), std::string::npos);
  }
  AthenaExpression expression;
  auto status = expression.Compile("ListLookupIndex([10, 20, 30], [30, 10]);", registry);
  ASSERT_TRUE(status.ok()) << status.ToString();
  RetType result;
  ASSERT_TRUE(expression.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<std::vector<uint64_t>>(result),
            (std::vector<uint64_t>{1, std::numeric_limits<uint64_t>::max(), 0}));
}

TEST(ListFunctionTest, LookupHelpersCannotBeNamedInDSL) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  for (const std::string code :
       {"__BuildLookupTableInt([10]);", "__BuildLookupTableInt([10], exec_ctx);", "__LookupTableInt([10], entry_arg);",
        "__LookupTableInt([10], entry_arg, exec_ctx);", "__BuildLookupTableString([\"one\"]);",
        "__BuildLookupTableString([\"one\"], exec_ctx);", "__LookupTableString([\"one\"], entry_arg);",
        "__LookupTableString([\"one\"], entry_arg, exec_ctx);"}) {
    SCOPED_TRACE(code);
    AthenaExpression expression;
    const auto status = expression.Compile(code, registry);
    ASSERT_FALSE(status.ok());
    EXPECT_NE(status.ToString().find("invalid character '_'"), std::string::npos) << status.ToString();
  }
}

TEST(ListFunctionTest, LookupCallsShareInternalTableBuild) {
  for (const std::string setup : {"keys = [30, 10]; a = [10, 20]; b = [30, 40];",
                                  R"(keys = ["thirty", "ten"]; a = ["ten", "twenty"]; b = ["thirty", "forty"];)"}) {
    SCOPED_TRACE(setup);
    std::unique_ptr<FunctionRegistry> registry;
    ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
    athena::ExecEngineOption option;
    option.dump_ir = true;
    AthenaExpression expression(option);
    const auto status = expression.Compile(setup + " ListLookupIndex(a, keys) + ListLookupIndex(b, keys);", registry);
    ASSERT_TRUE(status.ok()) << status.ToString();
    RetType result;
    ASSERT_TRUE(expression.Execute(nullptr, &result).ok());
    const auto miss = std::numeric_limits<uint64_t>::max();
    EXPECT_EQ(std::get<std::vector<uint64_t>>(result), (std::vector<uint64_t>{1, miss, 0, miss}));
    std::istringstream ir{std::string(expression.GetIRCode())};
    std::string line;
    size_t build_calls = 0;
    size_t lookup_calls = 0;
    while (std::getline(ir, line)) {
      if (line.find("call ") == std::string::npos) {
        continue;
      }
      if (line.find("__BuildLookupTable") != std::string::npos) {
        ++build_calls;
      }
      if (line.find("__LookupTable") != std::string::npos) {
        ++lookup_calls;
      }
    }
    EXPECT_EQ(build_calls, 1) << expression.GetIRCode();
    EXPECT_EQ(lookup_calls, 2) << expression.GetIRCode();
  }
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

TEST(ListFunctionTest, FindSortedBatchSupportsAllNumericListTypes) {
  for (const char* type : {"U8", "U16", "U32", "U64", "I8", "I16", "I32", "I64", "F32", "F64"}) {
    SCOPED_TRACE(type);
    const std::string cast = "Cast" + std::string(type) + "List";
    const std::string keys = std::string(type) == "I32" ? "[10, 20, 20, 40]" : cast + "([10, 20, 20, 40])";
    const std::string queries = std::string(type) == "I32" ? "[40, 20, 30, 20]" : cast + "([40, 20, 30, 20])";
    std::string code = "FindSorted(" + keys;
    code += ", " + queries + ");";
    ASSERT_NO_FATAL_FAILURE(
        CheckDocumentedListExample(code, std::vector<uint64_t>{3, 1, std::numeric_limits<uint64_t>::max(), 1}));
  }
}

TEST(ListFunctionTest, FindSortedBatchDocumentedExampleAndStringLookup) {
  ASSERT_NO_FATAL_FAILURE(
      CheckDocumentedListExample(R"(
    keys = [10, 20, 20, 40];
    queries = [40, 20, 30, 20];
    FindSorted(keys, queries);
  )",
                                 std::vector<uint64_t>{3, 1, std::numeric_limits<uint64_t>::max(), 1}));
  ASSERT_NO_FATAL_FAILURE(
      CheckDocumentedListExample(R"(FindSorted(["", "a", "a", "c"], ["c", "a", "b", ""]);)",
                                 std::vector<uint64_t>{3, 1, std::numeric_limits<uint64_t>::max(), 0}));
}

TEST(ListFunctionTest, FindSortedBatchComposesWithSortingGatheringAndCompaction) {
  ASSERT_NO_FATAL_FAILURE(
      CheckDocumentedListExample("ListGather([100, 200, 400], FindSorted(SortAsc([40, 10, 20]), [40, 30, 10]), -1);",
                                 std::vector<int32_t>{400, -1, 100}));
  ASSERT_NO_FATAL_FAILURE(CheckDocumentedListExample(
      "ListCompactIndex(FindSorted([10, 20, 20, 40], if(true, [40, 20, 30], [10])));", std::vector<uint64_t>{3, 1}));
  ASSERT_NO_FATAL_FAILURE(CheckDocumentedListExample(
      "ListCompactPositions(FindSorted([10, 20, 20, 40], [40, 30, 20]));", std::vector<uint64_t>{0, 2}));
}

TEST(ListFunctionTest, FindSortedScalarAndBatchOverloadsShareMissSentinel) {
  const std::string code = R"(
    keys = [10, 20, 20, 40];
    raw = FindSorted(keys, [40, 30]);
    GetAt(raw, 0u64) == FindSorted(keys, 40) and GetAt(raw, 1u64) == FindMiss();
  )";
  ASSERT_NO_FATAL_FAILURE(CheckDocumentedListExample(code, uint8_t{1}));
  ASSERT_NO_FATAL_FAILURE(CheckDocumentedListExample("FindSorted([10, 20], [20, 30], exec_ctx);",
                                                     std::vector<uint64_t>{1, std::numeric_limits<uint64_t>::max()}));
}

TEST(ListFunctionTest, FindSortedBatchSupportsEmptyListsAndRejectsMismatchedElementTypes) {
  ASSERT_NO_FATAL_FAILURE(CheckDocumentedListExample("FindSorted(Truncate([10], 0u64), [10, 20]);",
                                                     std::vector<uint64_t>(2, std::numeric_limits<uint64_t>::max())));
  ASSERT_NO_FATAL_FAILURE(
      CheckDocumentedListExample("FindSorted([10, 20], Truncate([10], 0u64));", std::vector<uint64_t>{}));
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  for (const char* code :
       {"FindSorted([10u32, 20u32], [10u64]);", "FindSorted([10, 20], [10.0]);", "FindSorted([10, 20], [\"10\"]);"}) {
    SCOPED_TRACE(code);
    AthenaExpression expression;
    EXPECT_FALSE(expression.Compile(code, registry).ok());
  }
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
