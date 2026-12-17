/*
 * @Author: victorika
 * @Date: 2026-12-17 16:06:00
 * @Last Modified by: victorika
 * @Last Modified time: 2026-12-17 16:06:49
 */
#include <cstdint>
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

namespace jitfusion {
namespace {

std::unique_ptr<ExecNode> Slice(std::unique_ptr<ExecNode> list, std::unique_ptr<ExecNode> offset,
                                std::unique_ptr<ExecNode> length) {
  std::vector<std::unique_ptr<ExecNode>> args;
  args.emplace_back(std::move(list));
  args.emplace_back(std::move(offset));
  args.emplace_back(std::move(length));
  return std::make_unique<FunctionNode>("ListSlice", std::move(args));
}

template <typename T, typename Offset, typename Length>
std::unique_ptr<ExecNode> Slice(const std::vector<T>& list, Offset offset, Length length) {
  return Slice(std::make_unique<ConstantListValueNode>(list), std::make_unique<ConstantValueNode>(offset),
               std::make_unique<ConstantValueNode>(length));
}

void CheckSlice(std::unique_ptr<ExecNode> node, const RetType& expected) {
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
class ListSliceTest : public ::testing::Test {
 public:
  static std::vector<T> Values() {
    if constexpr (std::is_same_v<T, std::string>) {
      return {"a", "", std::string("b\0c", 3), "d", "e"};
    } else {
      return {T(10), T(20), T(30), T(40), T(50)};
    }
  }
};

using SliceTypes = ::testing::Types<uint8_t, uint16_t, uint32_t, uint64_t, int8_t, int16_t, int32_t, int64_t, float,
                                    double, std::string>;
TYPED_TEST_SUITE(ListSliceTest, SliceTypes);

TYPED_TEST(ListSliceTest, SlicesAndClampsAllTypesWithUnsignedArgumentWidths) {
  const auto values = this->Values();
  const std::vector<TypeParam> middle(values.begin() + 1, values.begin() + 4);
  const std::vector<TypeParam> suffix(values.begin() + 3, values.end());
  const std::vector<TypeParam> empty;
  const auto max = std::numeric_limits<uint64_t>::max();
  ASSERT_NO_FATAL_FAILURE(CheckSlice(Slice(values, uint32_t{1}, uint32_t{3}), middle));
  ASSERT_NO_FATAL_FAILURE(CheckSlice(Slice(values, uint32_t{1}, uint64_t{3}), middle));
  ASSERT_NO_FATAL_FAILURE(CheckSlice(Slice(values, uint64_t{1}, uint32_t{3}), middle));
  ASSERT_NO_FATAL_FAILURE(CheckSlice(Slice(values, uint64_t{1}, uint64_t{3}), middle));
  ASSERT_NO_FATAL_FAILURE(CheckSlice(Slice(values, uint64_t{0}, max), values));
  ASSERT_NO_FATAL_FAILURE(CheckSlice(Slice(values, uint64_t{3}, max), suffix));
  ASSERT_NO_FATAL_FAILURE(CheckSlice(Slice(values, uint64_t{1}, uint64_t{0}), empty));
  ASSERT_NO_FATAL_FAILURE(CheckSlice(Slice(values, uint64_t{5}, uint64_t{1}), empty));
  ASSERT_NO_FATAL_FAILURE(CheckSlice(Slice(values, (uint64_t{1} << 32) + 1, uint64_t{1}), empty));
  ASSERT_NO_FATAL_FAILURE(CheckSlice(Slice(values, max, max), empty));
  ASSERT_NO_FATAL_FAILURE(CheckSlice(Slice(empty, uint64_t{0}, max), empty));
}

struct SliceInput {
  I32ListStruct list;
  uint64_t offset;
  uint64_t length;
  int32_t* expected_data;
  uint64_t expected_len;
};

I32ListStruct LoadSliceList(void* input) { return static_cast<SliceInput*>(input)->list; }
uint64_t LoadSliceOffset(void* input) { return static_cast<SliceInput*>(input)->offset; }
uint64_t LoadSliceLength(void* input) { return static_cast<SliceInput*>(input)->length; }
uint8_t CheckSliceView(I32ListStruct slice, void* input) {
  const auto& expected = *static_cast<SliceInput*>(input);
  return static_cast<uint8_t>(slice.data == expected.expected_data && slice.len == expected.expected_len);
}

std::unique_ptr<ExecNode> LoadSliceArgument(const char* name) {
  std::vector<std::unique_ptr<ExecNode>> args;
  args.emplace_back(std::make_unique<EntryArgumentNode>());
  return std::make_unique<FunctionNode>(name, std::move(args));
}

std::unique_ptr<ExecNode> RuntimeSlice() {
  return Slice(LoadSliceArgument("slice_list"), LoadSliceArgument("slice_offset"), LoadSliceArgument("slice_length"));
}

void RegisterSliceInputs(std::unique_ptr<FunctionRegistry>* registry) {
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(registry).ok());
  ASSERT_TRUE((*registry)
                  ->RegisterReadOnlyCFunc({"slice_list", {ValueType::kPtr}, ValueType::kI32List},
                                          reinterpret_cast<void*>(LoadSliceList))
                  .ok());
  ASSERT_TRUE((*registry)
                  ->RegisterReadOnlyCFunc({"slice_offset", {ValueType::kPtr}, ValueType::kU64},
                                          reinterpret_cast<void*>(LoadSliceOffset))
                  .ok());
  ASSERT_TRUE((*registry)
                  ->RegisterReadOnlyCFunc({"slice_length", {ValueType::kPtr}, ValueType::kU64},
                                          reinterpret_cast<void*>(LoadSliceLength))
                  .ok());
}

TEST(ListSliceTest, RuntimeSlicesBorrowTheOriginalBufferAndNormalizeEmptyResults) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_NO_FATAL_FAILURE(RegisterSliceInputs(&registry));
  ASSERT_TRUE(registry
                  ->RegisterReadOnlyCFunc({"check_slice_view", {ValueType::kI32List, ValueType::kPtr}, ValueType::kU8},
                                          reinterpret_cast<void*>(CheckSliceView))
                  .ok());
  std::vector<std::unique_ptr<ExecNode>> args;
  args.emplace_back(RuntimeSlice());
  args.emplace_back(std::make_unique<EntryArgumentNode>());
  std::unique_ptr<ExecNode> node = std::make_unique<FunctionNode>("check_slice_view", std::move(args));
  ExecEngine engine;
  auto status = engine.Compile(node, registry);
  ASSERT_TRUE(status.ok()) << status.ToString();
  std::vector<int32_t> values{10, 20, 30, 40, 50};
  const auto max = std::numeric_limits<uint64_t>::max();
  std::vector<SliceInput> inputs{
      {{values.data(), values.size()}, 1, 3, values.data() + 1, 3},
      {{values.data(), values.size()}, 3, max, values.data() + 3, 2},
      {{values.data(), values.size()}, 1, 0, nullptr, 0},
      {{values.data(), values.size()}, values.size(), max, nullptr, 0},
      {{values.data(), values.size()}, max, max, nullptr, 0},
      {{nullptr, 0}, 0, max, nullptr, 0},
      {{nullptr, 0}, max, max, nullptr, 0},
  };
  ExecContext context(4096);
  for (auto& input : inputs) {
    RetType result;
    status = engine.Execute(context, &input, &result);
    ASSERT_TRUE(status.ok()) << status.ToString();
    EXPECT_EQ(result, RetType(uint8_t{1}));
  }
  EXPECT_EQ(values, (std::vector<int32_t>{10, 20, 30, 40, 50}));
}

TEST(ListSliceTest, BoxedRuntimeSlicesOwnTheirResultsAcrossContextReuse) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_NO_FATAL_FAILURE(RegisterSliceInputs(&registry));
  auto node = RuntimeSlice();
  ExecEngine engine;
  ASSERT_TRUE(engine.Compile(node, registry).ok());
  std::vector<int32_t> values{10, 20, 30, 40, 50};
  SliceInput input{{values.data(), values.size()}, 1, 3, nullptr, 0};
  ExecContext context(4096);
  RetType first;
  ASSERT_TRUE(engine.Execute(context, &input, &first).ok());
  EXPECT_EQ(first, RetType(std::vector<int32_t>{20, 30, 40}));
  values[1] = 99;
  input.offset = 1;
  input.length = std::numeric_limits<uint64_t>::max();
  RetType second;
  ASSERT_TRUE(engine.Execute(context, &input, &second).ok());
  EXPECT_EQ(second, RetType(std::vector<int32_t>{99, 30, 40, 50}));
  EXPECT_EQ(first, RetType(std::vector<int32_t>{20, 30, 40}));
  input.list = {nullptr, 0};
  ASSERT_TRUE(engine.Execute(context, &input, &second).ok());
  EXPECT_EQ(second, RetType(std::vector<int32_t>{}));
}

TEST(ListSliceTest, StringSlicesSurviveSaveLoadAndSourceDestruction) {
  std::string artifact;
  {
    std::unique_ptr<FunctionRegistry> registry;
    ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
    auto node = Slice(std::vector<std::string>{"a", "", std::string("b\0c", 3), "d"}, uint64_t{1}, uint64_t{2});
    ExecEngineOption options;
    options.enable_save_compiled = true;
    ExecEngine engine(options);
    ASSERT_TRUE(engine.Compile(node, registry).ok());
    ASSERT_TRUE(engine.SaveCompiled(&artifact).ok());
  }
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  RetType result;
  {
    ExecEngine loaded;
    auto status = loaded.LoadCompiled(artifact, registry);
    ASSERT_TRUE(status.ok()) << status.ToString();
    ASSERT_TRUE(loaded.Execute(nullptr, &result).ok());
  }
  EXPECT_EQ(result, RetType(std::vector<std::string>{"", std::string("b\0c", 3)}));
}

}  // namespace
}  // namespace jitfusion
