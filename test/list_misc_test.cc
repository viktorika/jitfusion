/*
 * @Author: victorika
 * @Date: 2026-04-16 11:22:31
 * @Last Modified by: victorika
 * @Last Modified time: 2026-12-15 16:19:20
 */
#include <algorithm>
#include <array>
#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <type_traits>
#include <utility>
#include <variant>
#include "exec_engine.h"
#include "exec_node.h"
#include "function_registry.h"
#include "gtest/gtest.h"
#include "status.h"
#include "type.h"

using namespace jitfusion;

TEST(FunctionTest, FilterByBitmapTest1) {
  std::vector<int32_t> data = {1,  2,  3,  4,  5,  6,  7,  8,  9,  10, 11, 12, 13, 14, 15, 16,
                               17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32};
  std::vector<uint8_t> bitmap = {0xFF, 0x1, 0x2, 0x5};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  auto bitmap_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(bitmap));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  args_list.emplace_back(std::move(bitmap_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("FilterByBitmap", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<int32_t> expect = {1, 2, 3, 4, 5, 6, 7, 8, 9, 18, 25, 27};
  EXPECT_EQ(std::get<std::vector<int32_t>>(result), expect);
}

TEST(FunctionTest, FilterByBitmapTest2) {
  std::vector<double> data = {1,  2,  3,  4,  5,  6,  7,  8,  9,  10, 11, 12, 13, 14, 15, 16,
                              17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32};
  std::vector<uint8_t> bitmap = {0xFF, 0x1, 0x2, 0x5};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  auto bitmap_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(bitmap));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  args_list.emplace_back(std::move(bitmap_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("FilterByBitmap", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<double> expect = {1, 2, 3, 4, 5, 6, 7, 8, 9, 18, 25, 27};
  EXPECT_EQ(std::get<std::vector<double>>(result), expect);
}

// Keep the explicit count form covered alongside the two-argument form.
TEST(FunctionTest, FilterByBitmapExplicitBitsCntTest) {
  std::vector<int32_t> data = {1,  2,  3,  4,  5,  6,  7,  8,  9,  10, 11, 12, 13, 14, 15, 16,
                               17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32};
  std::vector<uint8_t> bitmap = {0xFF, 0x1, 0x2, 0x5};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  auto bitmap_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(bitmap));
  auto bits_cnt_node = std::unique_ptr<ExecNode>(new ConstantValueNode(12U));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  args_list.emplace_back(std::move(bitmap_node));
  args_list.emplace_back(std::move(bits_cnt_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("FilterByBitmap", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<int32_t> expect = {1, 2, 3, 4, 5, 6, 7, 8, 9, 18, 25, 27};
  EXPECT_EQ(std::get<std::vector<int32_t>>(result), expect);
}

// Sugar form where the bitmap comes from another function call (GenLargeBitmap)
// rather than a constant. Ensures that `CountBits` is emitted correctly over a
// non-constant bitmap SSA value and that CSE doesn't break semantics.
TEST(FunctionTest, FilterByBitmapSugarFromGenBitmapTest) {
  std::vector<int32_t> data = {0, 1, 2, 3, 4, 0, 1, 4, 9, 16};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());

  // bitmap = GenLargeBitmap(data, 3)   -> keep elements > 3
  std::vector<std::unique_ptr<ExecNode>> gen_args;
  gen_args.emplace_back(new ConstantListValueNode(data));
  gen_args.emplace_back(new ConstantValueNode(static_cast<int32_t>(3)));
  auto bitmap_node = std::unique_ptr<ExecNode>(new FunctionNode("GenLargeBitmap", std::move(gen_args)));

  // FilterByBitmap(data, bitmap) -- sugar, no bits_cnt.
  std::vector<std::unique_ptr<ExecNode>> filter_args;
  filter_args.emplace_back(new ConstantListValueNode(data));
  filter_args.emplace_back(std::move(bitmap_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("FilterByBitmap", std::move(filter_args)));

  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<int32_t> expect = {4, 4, 9, 16};
  EXPECT_EQ(std::get<std::vector<int32_t>>(result), expect);
}

namespace {

std::unique_ptr<ExecNode> MakeCheckedBitmapFilter(ConstantListValueType values, std::vector<uint8_t> bitmap,
                                                  std::optional<uint64_t> count, bool narrow = false,
                                                  bool explicit_context = false,
                                                  const std::string& name = "FilterByBitmap") {
  std::vector<std::unique_ptr<ExecNode>> args;
  args.emplace_back(std::make_unique<ConstantListValueNode>(std::move(values)));
  args.emplace_back(std::make_unique<ConstantListValueNode>(std::move(bitmap)));
  if (count) {
    if (narrow) {
      args.emplace_back(std::make_unique<ConstantValueNode>(static_cast<uint32_t>(*count)));
    } else {
      args.emplace_back(std::make_unique<ConstantValueNode>(*count));
    }
  }
  if (explicit_context) {
    args.emplace_back(std::make_unique<ExecContextNode>());
  }
  return std::make_unique<FunctionNode>(name, std::move(args));
}

}  // namespace

TEST(FunctionTest, FilterByBitmapInvalidCountsSkipEveryKernel) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  const std::vector<ConstantListValueType> lists{std::vector<int8_t>(16, 10),  std::vector<uint8_t>(16, 10),
                                                 std::vector<int16_t>(16, 10), std::vector<uint16_t>(16, 10),
                                                 std::vector<int32_t>(16, 10), std::vector<uint32_t>(16, 10),
                                                 std::vector<int64_t>(16, 10), std::vector<uint64_t>(16, 10),
                                                 std::vector<float>(16, 10),   std::vector<double>(16, 10)};
  for (const auto& values : lists) {
    SCOPED_TRACE(values.index());
    for (bool narrow : {false, true}) {
      for (bool explicit_context : {false, true}) {
        for (uint64_t count : {uint64_t{0}, uint64_t{15}, uint64_t{17}, std::numeric_limits<uint64_t>::max()}) {
          SCOPED_TRACE(count);
          auto node = MakeCheckedBitmapFilter(values, {0xFF, 0xFF}, count, narrow, explicit_context);
          ExecEngine engine;
          auto status = engine.Compile(node, registry);
          ASSERT_TRUE(status.ok()) << status.ToString();
          ExecContext context(4096);
          RetType result;
          ASSERT_TRUE(engine.Execute(context, nullptr, &result).ok());
          EXPECT_EQ(context.arena.total_bytes(), 0);
          std::visit(
              [&](const auto& source) {
                using List = std::decay_t<decltype(source)>;
                EXPECT_TRUE(std::get<List>(result).empty());
              },
              values);
        }
      }
    }
  }
}

TEST(FunctionTest, FilterByBitmapCountFormsPreserveFullMixedAndTailMasks) {
  struct Case {
    std::vector<int32_t> values;
    std::vector<uint8_t> bitmap;
    std::vector<int32_t> expected;
  };
  const std::vector<Case> cases{{{}, {}, {}},
                                {{1, 2, 3}, {0}, {}},
                                {{1, 2, 3}, {5}, {1, 3}},
                                {{1, 2, 3, 4, 5, 6, 7, 8, 9}, {0xFF, 1}, {1, 2, 3, 4, 5, 6, 7, 8, 9}},
                                {{1, 2, 3, 4, 5, 6, 7, 8, 9}, {1, 0}, {1}},
                                {{1, 2, 3, 4, 5, 6, 7, 8, 9}, {0, 1}, {9}}};
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  for (const auto& item : cases) {
    for (int form : {0, 1, 2, 3, 4}) {
      SCOPED_TRACE(form);
      const auto count = form == 0 ? std::nullopt : std::optional<uint64_t>{item.expected.size()};
      auto node = MakeCheckedBitmapFilter(item.values, item.bitmap, count, form == 1 || form == 3, form >= 3);
      ExecEngine engine;
      auto status = engine.Compile(node, registry);
      ASSERT_TRUE(status.ok()) << status.ToString();
      RetType result;
      ASSERT_TRUE(engine.Execute(nullptr, &result).ok());
      EXPECT_EQ(std::get<std::vector<int32_t>>(result), item.expected);
    }
  }
}

TEST(FunctionTest, FilterByBitmapMalformedBitmapStillReportsRuntimeError) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  for (const std::vector<uint8_t>& bitmap :
       {std::vector<uint8_t>{}, std::vector<uint8_t>{0, 0}, std::vector<uint8_t>{8}}) {
    for (bool explicit_count : {false, true}) {
      const auto count = explicit_count ? std::optional<uint64_t>{bitmap.size() == 1 ? 1U : 0U} : std::nullopt;
      auto node = MakeCheckedBitmapFilter(std::vector<int32_t>{1, 2, 3}, bitmap, count);
      ExecEngine engine;
      auto status = engine.Compile(node, registry);
      ASSERT_TRUE(status.ok()) << status.ToString();
      RetType result;
      status = engine.Execute(nullptr, &result);
      ASSERT_FALSE(status.ok());
      EXPECT_NE(status.ToString().find("FilterByBitmap"), std::string::npos);
    }
  }
}

TEST(FunctionTest, FilterByBitmapInternalFunctionsCannotBeCalledOrOverridden) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  std::vector<std::unique_ptr<ExecNode>> args;
  args.emplace_back(std::make_unique<ConstantListValueNode>(std::vector<uint8_t>{1}));
  std::unique_ptr<ExecNode> count_node = std::make_unique<FunctionNode>("__CountBits", std::move(args));
  ExecEngine engine;
  auto status = engine.Compile(count_node, registry);
  ASSERT_FALSE(status.ok());
  EXPECT_NE(status.ToString().find("not found"), std::string::npos);
  auto node = MakeCheckedBitmapFilter(std::vector<int32_t>{10}, {1}, 1, false, true, "__FilterByBitmap");
  status = engine.Compile(node, registry);
  ASSERT_FALSE(status.ok());
  EXPECT_NE(status.ToString().find("not found"), std::string::npos);
  const auto count = +[](U8ListStruct) { return uint64_t{0}; };
  status = registry->RegisterReadOnlyCFunc({"__CountBits", {ValueType::kU8List}, ValueType::kU64},
                                           reinterpret_cast<void*>(count), true);
  ASSERT_FALSE(status.ok());
  EXPECT_NE(status.ToString().find("cannot override internal function"), std::string::npos);
  auto filter = +[](I32ListStruct, U8ListStruct, uint64_t, void*) { return I32ListStruct{nullptr, 0}; };
  status = registry->RegisterReadOnlyCFunc({"__FilterByBitmap",
                                            {ValueType::kI32List, ValueType::kU8List, ValueType::kU64, ValueType::kPtr},
                                            ValueType::kI32List},
                                           reinterpret_cast<void*>(filter), true);
  EXPECT_FALSE(status.ok());
}

TEST(FunctionTest, FilterByBitmapPublicCountFormCanBeOverriddenWithContext) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  auto filter = +[](I32ListStruct values, U8ListStruct, uint64_t, void*) { return values; };
  ASSERT_TRUE(
      registry
          ->RegisterReadOnlyCFuncWithExecCtx(
              {"FilterByBitmap", {ValueType::kI32List, ValueType::kU8List, ValueType::kU64}, ValueType::kI32List},
              reinterpret_cast<void*>(filter), true)
          .ok());
  for (bool explicit_context : {false, true}) {
    auto node = MakeCheckedBitmapFilter(std::vector<int32_t>{10, 20, 30}, {5}, 2, false, explicit_context);
    ExecEngine engine;
    auto status = engine.Compile(node, registry);
    ASSERT_TRUE(status.ok()) << status.ToString();
    RetType result;
    ASSERT_TRUE(engine.Execute(nullptr, &result).ok());
    EXPECT_EQ(std::get<std::vector<int32_t>>(result), (std::vector<int32_t>{10, 20, 30}));
  }
  auto node = MakeCheckedBitmapFilter(std::vector<int32_t>{10, 20, 30}, {5}, std::nullopt);
  ExecEngine engine;
  ASSERT_TRUE(engine.Compile(node, registry).ok());
  RetType result;
  ASSERT_TRUE(engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<std::vector<int32_t>>(result), (std::vector<int32_t>{10, 30}));
}

namespace {

struct BitmapFilterInput {
  I32ListStruct values;
  U8ListStruct bitmap;
  uint64_t count;
};

}  // namespace

TEST(FunctionTest, FilterByBitmapDynamicCountIsCheckedOnEveryExecution) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  const auto load_values = +[](void* input) { return static_cast<BitmapFilterInput*>(input)->values; };
  const auto load_bitmap = +[](void* input) { return static_cast<BitmapFilterInput*>(input)->bitmap; };
  const auto load_count = +[](void* input) { return static_cast<BitmapFilterInput*>(input)->count; };
  ASSERT_TRUE(registry
                  ->RegisterReadOnlyCFunc({"filter_values", {ValueType::kPtr}, ValueType::kI32List},
                                          reinterpret_cast<void*>(load_values))
                  .ok());
  ASSERT_TRUE(registry
                  ->RegisterReadOnlyCFunc({"filter_bitmap", {ValueType::kPtr}, ValueType::kU8List},
                                          reinterpret_cast<void*>(load_bitmap))
                  .ok());
  ASSERT_TRUE(registry
                  ->RegisterReadOnlyCFunc({"filter_count", {ValueType::kPtr}, ValueType::kU64},
                                          reinterpret_cast<void*>(load_count))
                  .ok());
  std::vector<std::unique_ptr<ExecNode>> args;
  for (const std::string name : {"filter_values", "filter_bitmap", "filter_count"}) {
    std::vector<std::unique_ptr<ExecNode>> load_args;
    load_args.emplace_back(std::make_unique<EntryArgumentNode>());
    args.emplace_back(std::make_unique<FunctionNode>(name, std::move(load_args)));
  }
  std::unique_ptr<ExecNode> node = std::make_unique<FunctionNode>("FilterByBitmap", std::move(args));
  ExecEngine engine;
  auto status = engine.Compile(node, registry);
  ASSERT_TRUE(status.ok()) << status.ToString();
  std::vector<int32_t> values(1000, 10);
  std::vector<uint8_t> bitmap(125, 0xFF);
  BitmapFilterInput input{{values.data(), values.size()}, {bitmap.data(), bitmap.size()}, 0};
  ExecContext context(4096);
  RetType result;
  ASSERT_TRUE(engine.Execute(context, &input, &result).ok());
  EXPECT_TRUE(std::get<std::vector<int32_t>>(result).empty());
  EXPECT_EQ(context.arena.total_bytes(), 0);
  input.count = 1000;
  ASSERT_TRUE(engine.Execute(context, &input, &result).ok());
  EXPECT_EQ(std::get<std::vector<int32_t>>(result), values);
  bitmap[0] = 1;
  ASSERT_TRUE(engine.Execute(context, &input, &result).ok());
  EXPECT_TRUE(std::get<std::vector<int32_t>>(result).empty());
  input.count = 993;
  ASSERT_TRUE(engine.Execute(context, &input, &result).ok());
  EXPECT_EQ(std::get<std::vector<int32_t>>(result), std::vector<int32_t>(993, 10));
}

TEST(FunctionTest, MurmurHash3X8632Test1) {
  std::vector<int64_t> data = {1000, 2000, 3000, 4000};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("MurmurHash3X8632", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<uint32_t>(result), 1952695723U);
}

TEST(FunctionTest, MurmurHash3X8632UnalignedInputMatchesAlignedInput) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  auto load = +[](void* input) { return *static_cast<U8ListStruct*>(input); };
  ASSERT_TRUE(
      registry
          ->RegisterReadOnlyCFunc({"hash_input", {ValueType::kPtr}, ValueType::kU8List}, reinterpret_cast<void*>(load))
          .ok());
  std::vector<std::unique_ptr<ExecNode>> load_args;
  load_args.emplace_back(std::make_unique<EntryArgumentNode>());
  std::vector<std::unique_ptr<ExecNode>> hash_args;
  hash_args.emplace_back(std::make_unique<FunctionNode>("hash_input", std::move(load_args)));
  std::unique_ptr<ExecNode> node = std::make_unique<FunctionNode>("MurmurHash3X8632", std::move(hash_args));
  ExecEngine engine;
  auto status = engine.Compile(node, registry);
  ASSERT_TRUE(status.ok()) << status.ToString();

  alignas(uint64_t) std::array<uint8_t, 40> aligned{};
  alignas(uint64_t) std::array<uint8_t, 40> shifted{};
  for (size_t i = 0; i < 32; ++i) {
    aligned[i] = static_cast<uint8_t>(i * 37 + 11);
  }
  std::array<uint32_t, 33> expected{};
  for (size_t len = 0; len < expected.size(); ++len) {
    U8ListStruct input{aligned.data(), len};
    RetType result;
    status = engine.Execute(&input, &result);
    ASSERT_TRUE(status.ok()) << status.ToString();
    expected[len] = std::get<uint32_t>(result);
  }
  for (size_t offset = 1; offset < 8; ++offset) {
    SCOPED_TRACE(offset);
    std::copy_n(aligned.data(), 32, shifted.data() + offset);
    for (size_t len = 0; len < expected.size(); ++len) {
      SCOPED_TRACE(len);
      U8ListStruct input{shifted.data() + offset, len};
      RetType result;
      status = engine.Execute(&input, &result);
      ASSERT_TRUE(status.ok()) << status.ToString();
      EXPECT_EQ(std::get<uint32_t>(result), expected[len]);
    }
  }
}

TEST(FunctionTest, GetAtU32Test) {
  std::vector<uint32_t> data = {10, 20, 30, 40, 50};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  auto index_node = std::unique_ptr<ExecNode>(new ConstantValueNode(static_cast<uint32_t>(2)));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  args_list.emplace_back(std::move(index_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("GetAt", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<uint32_t>(result), 30);
}

TEST(FunctionTest, GetAtI32Test) {
  std::vector<int32_t> data = {-10, -20, -30, -40};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  auto index_node = std::unique_ptr<ExecNode>(new ConstantValueNode(static_cast<uint32_t>(3)));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  args_list.emplace_back(std::move(index_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("GetAt", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<int32_t>(result), -40);
}

TEST(FunctionTest, GetAtF64Test) {
  std::vector<double> data = {1.1, 2.2, 3.3};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  auto index_node = std::unique_ptr<ExecNode>(new ConstantValueNode(static_cast<uint32_t>(1)));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  args_list.emplace_back(std::move(index_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("GetAt", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_DOUBLE_EQ(std::get<double>(result), 2.2);
}

TEST(FunctionTest, GetAtOutOfBoundsTest) {
  std::vector<int32_t> data = {100, 200, 300};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  auto index_node = std::unique_ptr<ExecNode>(new ConstantValueNode(static_cast<uint32_t>(10)));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  args_list.emplace_back(std::move(index_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("GetAt", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<int32_t>(result), 0);
}

TEST(FunctionTest, GetAtFirstElementTest) {
  std::vector<uint64_t> data = {999, 888, 777};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  auto index_node = std::unique_ptr<ExecNode>(new ConstantValueNode(static_cast<uint32_t>(0)));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  args_list.emplace_back(std::move(index_node));
  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("GetAt", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<uint64_t>(result), 999);
}

TEST(FunctionTest, UniqueU32Test) {
  std::vector<uint32_t> data = {3, 1, 2, 1, 3, 4, 2};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("Unique", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<uint32_t> expect = {3, 1, 2, 4};
  EXPECT_EQ(std::get<std::vector<uint32_t>>(result), expect);
}

TEST(FunctionTest, UniqueI32Test) {
  std::vector<int32_t> data = {-1, 2, -1, 3, 2, 3};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("Unique", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<int32_t> expect = {-1, 2, 3};
  EXPECT_EQ(std::get<std::vector<int32_t>>(result), expect);
}

TEST(FunctionTest, UniqueF64Test) {
  std::vector<double> data = {1.1, 2.2, 1.1, 3.3, 2.2};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("Unique", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<double> expect = {1.1, 2.2, 3.3};
  EXPECT_EQ(std::get<std::vector<double>>(result), expect);
}

TEST(FunctionTest, UniqueAlreadyUniqueTest) {
  std::vector<uint32_t> data = {1, 2, 3, 4, 5};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("Unique", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<uint32_t> expect = {1, 2, 3, 4, 5};
  EXPECT_EQ(std::get<std::vector<uint32_t>>(result), expect);
}

TEST(FunctionTest, UniqueAllSameTest) {
  std::vector<int64_t> data = {42, 42, 42, 42};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("Unique", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<int64_t> expect = {42};
  EXPECT_EQ(std::get<std::vector<int64_t>>(result), expect);
}

TEST(FunctionTest, UniqueStringTest) {
  std::vector<std::string> data = {"apple", "banana", "apple", "cherry", "banana", "date"};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("Unique", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<std::string> expect = {"apple", "banana", "cherry", "date"};
  EXPECT_EQ(std::get<std::vector<std::string>>(result), expect);
}

TEST(FunctionTest, UniqueStringAllSameTest) {
  std::vector<std::string> data = {"hello", "hello", "hello"};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("Unique", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<std::string> expect = {"hello"};
  EXPECT_EQ(std::get<std::vector<std::string>>(result), expect);
}
