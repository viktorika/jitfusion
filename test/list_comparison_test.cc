/*
 * @Author: victorika
 * @Date: 2026-04-16 11:22:31
 * @Last Modified by: victorika
 * @Last Modified time: 2026-04-16 11:22:31
 */
#include <cstdint>
#include <cstring>
#include <memory>
#include "exec_engine.h"
#include "exec_node.h"
#include "function_registry.h"
#include "gtest/gtest.h"
#include "status.h"
#include "type.h"

using namespace jitfusion;

TEST(FunctionTest, GenBitmapRespectsOutputBounds) {
  struct BitmapCase {
    const char* name;
    bool (*compare)(int32_t, int32_t);
  };
  const BitmapCase cases[] = {
      {"GenLargeBitmap", [](int32_t a, int32_t b) { return a > b; }},
      {"GenLargeEqualBitmap", [](int32_t a, int32_t b) { return a >= b; }},
      {"GenEqualBitmap", [](int32_t a, int32_t b) { return a == b; }},
      {"GenLessBitmap", [](int32_t a, int32_t b) { return a < b; }},
      {"GenLessEqualBitmap", [](int32_t a, int32_t b) { return a <= b; }},
      {"GenNotEqualBitmap", [](int32_t a, int32_t b) { return a != b; }},
  };
  using ScalarBitmapFunc = U8ListStruct (*)(I32ListStruct, int32_t, void*);
  using ListBitmapFunc = U8ListStruct (*)(I32ListStruct, I32ListStruct, void*);
  constexpr uint8_t kCanary = 0xA5;
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());

  for (const auto& test_case : cases) {
    SCOPED_TRACE(test_case.name);
    for (bool list_rhs : {false, true}) {
      SCOPED_TRACE(list_rhs);
      FunctionSignature signature(
          test_case.name, {ValueType::kI32List, list_rhs ? ValueType::kI32List : ValueType::kI32}, ValueType::kU8List);
      FunctionStructure function;
      ASSERT_TRUE(registry->GetFuncBySign(signature, &function).ok());
      for (uint32_t length : {0U, 1U, 7U, 8U, 9U, 15U, 16U, 17U, 63U, 64U, 65U}) {
        SCOPED_TRACE(length);
        const uint32_t bitmap_length = (length + 7) / 8;
        ExecContext ctx(4096);
        // Seed retained arena storage with a canary just past the expected output.
        auto* probe = ctx.arena.Allocate(bitmap_length + 1);
        ASSERT_NE(probe, nullptr);
        std::memset(probe, kCanary, bitmap_length + 1);
        ctx.arena.Reset();

        std::vector<int32_t> lhs(length);
        std::vector<int32_t> rhs(length, 0);
        std::vector<uint8_t> expected(bitmap_length, 0);
        for (uint32_t i = 0; i < length; ++i) {
          lhs[i] = static_cast<int32_t>(i % 5) - 2;
          if (test_case.compare(lhs[i], rhs[i])) {
            expected[i / 8] |= static_cast<uint8_t>(1U << (i % 8));
          }
        }
        I32ListStruct a{lhs.data(), length};
        I32ListStruct b{rhs.data(), length};
        const auto result = list_rhs ? reinterpret_cast<ListBitmapFunc>(function.c_func_ptr)(a, b, &ctx)
                                     : reinterpret_cast<ScalarBitmapFunc>(function.c_func_ptr)(a, 0, &ctx);
        ASSERT_EQ(result.len, bitmap_length);
        ASSERT_EQ(result.data, length == 0 ? nullptr : probe);
        for (uint32_t i = 0; i < bitmap_length; ++i) {
          EXPECT_EQ(result.data[i], expected[i]);
        }
        EXPECT_EQ(probe[bitmap_length], kCanary);
        EXPECT_FALSE(ctx.HasErrors()) << ctx.GetErrorMessage();
      }
    }
  }
}

TEST(FunctionTest, GenLargeBitmapTest1) {
  std::vector<uint16_t> data = {1, 2, 3, 4, 5, 6, 7};
  uint16_t value = 3;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  auto value_node = std::unique_ptr<ExecNode>(new ConstantValueNode(value));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  args_list.emplace_back(std::move(value_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("GenLargeBitmap", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<uint8_t> expect = {120};
  EXPECT_EQ(std::get<std::vector<uint8_t>>(result), expect);
}

TEST(FunctionTest, GenLargeBitmapTest2) {
  std::vector<int64_t> data = {-1, 2, 3, -4, 5, -6, 7, -8, -9, 10};
  int64_t value = 0;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  auto value_node = std::unique_ptr<ExecNode>(new ConstantValueNode(value));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  args_list.emplace_back(std::move(value_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("GenLargeBitmap", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<uint8_t> expect = {86, 2};
  EXPECT_EQ(std::get<std::vector<uint8_t>>(result), expect);
}

TEST(FunctionTest, GenLargeBitmapTest3) {
  std::vector<double> data = {-1, 2, 3, -4, 5, -6, 7, 8};
  double value = 0;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  auto value_node = std::unique_ptr<ExecNode>(new ConstantValueNode(value));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  args_list.emplace_back(std::move(value_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("GenLargeBitmap", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<uint8_t> expect = {214};
  EXPECT_EQ(std::get<std::vector<uint8_t>>(result), expect);
}

TEST(FunctionTest, GenLargeBitmapTest4) {
  std::vector<uint16_t> data = {1, 2, 3, 4};
  std::vector<uint16_t> value = {1, 5, 2, 7};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  auto value_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(value));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  args_list.emplace_back(std::move(value_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("GenLargeBitmap", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<uint8_t> expect = {4};
  EXPECT_EQ(std::get<std::vector<uint8_t>>(result), expect);
}

TEST(FunctionTest, GenLargeBitmapTest5) {
  std::vector<int64_t> data = {-1, 2, 3, -4, 5, -6, 7, -8, -9, 10};
  std::vector<int64_t> value = {-1, -2, -3, -4, -5, -6, -7, -8, -9, -10};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  auto value_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(value));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  args_list.emplace_back(std::move(value_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("GenLargeBitmap", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<uint8_t> expect = {86, 2};
  EXPECT_EQ(std::get<std::vector<uint8_t>>(result), expect);
}

TEST(FunctionTest, GenLargeBitmapTest6) {
  std::vector<double> data = {-1, 2, 3, -4, 5, -6, 7, 8};
  std::vector<double> value = {0, 0, 0, 0, 0, 0, 0, 0};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  auto value_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(value));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  args_list.emplace_back(std::move(value_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("GenLargeBitmap", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<uint8_t> expect = {214};
  EXPECT_EQ(std::get<std::vector<uint8_t>>(result), expect);
}

TEST(FunctionTest, GenLargeEqualBitmapTest1) {
  std::vector<uint16_t> data = {1, 2, 3, 4, 5, 6, 7};
  uint16_t value = 3;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  auto value_node = std::unique_ptr<ExecNode>(new ConstantValueNode(value));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  args_list.emplace_back(std::move(value_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("GenLargeEqualBitmap", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<uint8_t> expect = {124};
  EXPECT_EQ(std::get<std::vector<uint8_t>>(result), expect);
}

TEST(FunctionTest, GenLargeEqualBitmapTest2) {
  std::vector<uint16_t> data = {1, 2, 3, 4, 5, 6, 7};
  std::vector<uint16_t> value = {2, 1, 4, 3, 5, 5, 5};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  auto value_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(value));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  args_list.emplace_back(std::move(value_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("GenLargeEqualBitmap", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<uint8_t> expect = {122};
  EXPECT_EQ(std::get<std::vector<uint8_t>>(result), expect);
}

TEST(FunctionTest, GenEqualBitmapTest1) {
  std::vector<int64_t> data = {-1, 2, 3, -4, 5, -6, 7, -8, -9, 10};
  int64_t value = 5;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  auto value_node = std::unique_ptr<ExecNode>(new ConstantValueNode(value));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  args_list.emplace_back(std::move(value_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("GenEqualBitmap", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<uint8_t> expect = {16, 0};
  EXPECT_EQ(std::get<std::vector<uint8_t>>(result), expect);
}

TEST(FunctionTest, GenEqualBitmapTest2) {
  std::vector<int64_t> data = {-1, 2, 3, -4, 5, -6, 7, -8, -9, 10};
  std::vector<int64_t> value = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  auto value_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(value));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  args_list.emplace_back(std::move(value_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("GenEqualBitmap", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<uint8_t> expect = {86, 2};
  EXPECT_EQ(std::get<std::vector<uint8_t>>(result), expect);
}

TEST(FunctionTest, GenLessBitmapTest1) {
  std::vector<double> data = {-1, 2, 3, -4, 5, -6, 7, 8};
  double value = 0;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  auto value_node = std::unique_ptr<ExecNode>(new ConstantValueNode(value));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  args_list.emplace_back(std::move(value_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("GenLessBitmap", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<uint8_t> expect = {41};
  EXPECT_EQ(std::get<std::vector<uint8_t>>(result), expect);
}

TEST(FunctionTest, GenLessBitmapTest2) {
  std::vector<double> data = {-1, 2, 3, -4, 5, -6, 7, 8};
  std::vector<double> value = {0, 0, 0, 0, 0, 0, 0, 0};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  auto value_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(value));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  args_list.emplace_back(std::move(value_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("GenLessBitmap", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<uint8_t> expect = {41};
  EXPECT_EQ(std::get<std::vector<uint8_t>>(result), expect);
}

TEST(FunctionTest, GenLessEqualBitmapTest1) {
  std::vector<uint8_t> data = {1, 2, 3, 4, 5, 6, 7, 8};
  uint8_t value = 1;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  auto value_node = std::unique_ptr<ExecNode>(new ConstantValueNode(value));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  args_list.emplace_back(std::move(value_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("GenLessEqualBitmap", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<uint8_t> expect = {1};
  EXPECT_EQ(std::get<std::vector<uint8_t>>(result), expect);
}

TEST(FunctionTest, GenLessEqualBitmapTest2) {
  std::vector<uint8_t> data = {1, 2, 3, 4, 5, 6, 7, 8};
  std::vector<uint8_t> value = {1, 1, 1, 1, 1, 1, 1, 1};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  auto value_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(value));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  args_list.emplace_back(std::move(value_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("GenLessEqualBitmap", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<uint8_t> expect = {1};
  EXPECT_EQ(std::get<std::vector<uint8_t>>(result), expect);
}

TEST(FunctionTest, GenNotEqualBitmapTest1) {
  std::vector<uint32_t> data = {1, 2, 3, 4, 5, 6, 7, 8};
  uint32_t value = 10;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  auto value_node = std::unique_ptr<ExecNode>(new ConstantValueNode(value));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  args_list.emplace_back(std::move(value_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("GenNotEqualBitmap", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<uint8_t> expect = {255};
  EXPECT_EQ(std::get<std::vector<uint8_t>>(result), expect);
}

TEST(FunctionTest, GenNotEqualBitmapTest2) {
  std::vector<uint32_t> data = {1, 2, 3, 4, 5, 6, 7, 8};
  std::vector<uint32_t> value = {10, 10, 10, 10, 10, 10, 10, 10};
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto args_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(data));
  auto value_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(value));
  std::vector<std::unique_ptr<ExecNode>> args_list;
  args_list.emplace_back(std::move(args_node));
  args_list.emplace_back(std::move(value_node));

  auto op_node = std::unique_ptr<ExecNode>(new FunctionNode("GenNotEqualBitmap", std::move(args_list)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(op_node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
  std::vector<uint8_t> expect = {255};
  EXPECT_EQ(std::get<std::vector<uint8_t>>(result), expect);
}
