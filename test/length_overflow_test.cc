/*
 * @Author: victorika
 * @Date: 2026-12-10 17:30:48
 * @Last Modified by: victorika
 * @Last Modified time: 2026-12-10 17:31:09
 */
#include <algorithm>
#include <cstdint>
#include <limits>
#include <memory>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

#include "batch_exec_engine.h"
#include "exec_engine.h"
#include "exec_node.h"
#include "function_registry.h"
#include "gtest/gtest.h"
#include "type.h"

namespace jitfusion {
namespace {

constexpr uint64_t kMaxLength = std::numeric_limits<uint64_t>::max();

std::unique_ptr<ExecNode> LoadInput(const char* name) {
  std::vector<std::unique_ptr<ExecNode>> args;
  args.emplace_back(std::make_unique<EntryArgumentNode>());
  return std::make_unique<FunctionNode>(name, std::move(args));
}

void CheckRuntimeError(const Status& status, const std::string& message) {
  ASSERT_FALSE(status.ok());
  EXPECT_EQ(status.ToString().find("Runtime Error: "), 0U) << status.ToString();
  EXPECT_NE(status.ToString().find(message), std::string::npos) << status.ToString();
}

template <typename T, TypeKind Kind>
struct BufferCase {
  using Buffer = T;
  static constexpr ValueType kType{Kind};
};

template <typename Case>
class ConcatLengthTest : public ::testing::Test {
 public:
  using Buffer = typename Case::Buffer;
  struct Input {
    Buffer lhs;
    Buffer rhs;
  };

  void SetUp() override {
    ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry_).ok());
    ASSERT_TRUE(registry_
                    ->RegisterReadOnlyCFunc(FunctionSignature("load_left", {ValueType::kPtr}, Case::kType),
                                            reinterpret_cast<void*>(LoadLeft))
                    .ok());
    ASSERT_TRUE(registry_
                    ->RegisterReadOnlyCFunc(FunctionSignature("load_right", {ValueType::kPtr}, Case::kType),
                                            reinterpret_cast<void*>(LoadRight))
                    .ok());
    std::vector<std::unique_ptr<ExecNode>> args;
    args.emplace_back(LoadInput("load_left"));
    args.emplace_back(LoadInput("load_right"));
    std::unique_ptr<ExecNode> expr = std::make_unique<FunctionNode>(Name(), std::move(args));
    const auto status = engine_.Compile(expr, registry_);
    ASSERT_TRUE(status.ok()) << status.ToString();
  }

  static Buffer LoadLeft(void* input) { return static_cast<Input*>(input)->lhs; }
  static Buffer LoadRight(void* input) { return static_cast<Input*>(input)->rhs; }
  static uint64_t EchoLength(Buffer input) { return input.len; }
  static const char* Name() { return Case::kType == ValueType::kString ? "StringConcat" : "ListConcat"; }

  std::unique_ptr<FunctionRegistry> registry_;
  ExecEngine engine_;
};

using ConcatBuffers =
    ::testing::Types<BufferCase<U8ListStruct, ValueType::kU8List>, BufferCase<I8ListStruct, ValueType::kI8List>,
                     BufferCase<U16ListStruct, ValueType::kU16List>, BufferCase<I16ListStruct, ValueType::kI16List>,
                     BufferCase<U32ListStruct, ValueType::kU32List>, BufferCase<I32ListStruct, ValueType::kI32List>,
                     BufferCase<U64ListStruct, ValueType::kU64List>, BufferCase<I64ListStruct, ValueType::kI64List>,
                     BufferCase<F32ListStruct, ValueType::kF32List>, BufferCase<F64ListStruct, ValueType::kF64List>,
                     BufferCase<StringListStruct, ValueType::kStringList>,
                     BufferCase<StringStruct, ValueType::kString>>;
TYPED_TEST_SUITE(ConcatLengthTest, ConcatBuffers);

TYPED_TEST(ConcatLengthTest, ConcatenatesWithEmptyRight) {
  using Buffer = typename TestFixture::Buffer;
  using Element = typename Buffer::CElementType;
  Element value{};
  typename TestFixture::Input input{{&value, 1}, {nullptr, 0}};
  ExecContext ctx(4096);
  RetType result;
  const auto status = this->engine_.Execute(ctx, &input, &result);
  ASSERT_TRUE(status.ok()) << status.ToString();
  if constexpr (std::is_same_v<Buffer, StringStruct>) {
    EXPECT_EQ(std::get<std::string>(result), std::string(1, '\0'));
  } else if constexpr (std::is_same_v<Buffer, StringListStruct>) {
    EXPECT_EQ(std::get<std::vector<std::string>>(result), std::vector<std::string>{""});
  } else {
    EXPECT_EQ(std::get<std::vector<Element>>(result), std::vector<Element>{Element{}});
  }
}

TYPED_TEST(ConcatLengthTest, LengthHighBitsRoundTripThroughJITAndCFunction) {
  using Buffer = typename TestFixture::Buffer;
  static_assert(std::is_same_v<decltype(Buffer::len), uint64_t>);
  ASSERT_TRUE(this->registry_
                  ->RegisterReadOnlyCFunc(FunctionSignature("echo_length", {TypeParam::kType}, ValueType::kU64),
                                          reinterpret_cast<void*>(TestFixture::EchoLength))
                  .ok());

  std::vector<std::unique_ptr<ExecNode>> roots;
  for (const char* name : {TypeParam::kType == ValueType::kString ? "StringLen" : "Len", "echo_length"}) {
    std::vector<std::unique_ptr<ExecNode>> args;
    args.emplace_back(LoadInput("load_left"));
    roots.emplace_back(std::make_unique<FunctionNode>(name, std::move(args)));
  }
  ExecEngineOption options;
  options.enable_save_compiled = true;
  BatchExecEngine engine(options);
  auto status = engine.Compile(roots, this->registry_);
  ASSERT_TRUE(status.ok()) << status.ToString();
  std::string artifact;
  ASSERT_TRUE(engine.SaveCompiled(&artifact).ok());
  BatchExecEngine loaded;
  ASSERT_TRUE(loaded.LoadCompiled(artifact, this->registry_).ok());
  for (uint64_t length : {uint64_t{0}, (uint64_t{1} << 32) + 17, kMaxLength}) {
    typename TestFixture::Input input{{nullptr, length}, {nullptr, 0}};
    for (BatchExecEngine* current : {&engine, &loaded}) {
      std::vector<RetType> result;
      status = current->ExecuteAll(&input, &result);
      ASSERT_TRUE(status.ok()) << status.ToString();
      ASSERT_EQ(result.size(), 2U);
      EXPECT_EQ(current->GetReturnType(0), ValueType::kU64);
      EXPECT_EQ(std::get<uint64_t>(result[0]), length);
      EXPECT_EQ(std::get<uint64_t>(result[1]), length);
    }
  }
}

TYPED_TEST(ConcatLengthTest, TruncatePreservesLengthHighBits) {
  if constexpr (TypeParam::kType != ValueType::kString) {
    const uint64_t original = (uint64_t{1} << 33) + 17;
    for (uint64_t truncate : {uint64_t{0}, (uint64_t{1} << 32) + 3, original + 1}) {
      std::vector<std::unique_ptr<ExecNode>> args;
      args.emplace_back(LoadInput("load_left"));
      args.emplace_back(std::make_unique<ConstantValueNode>(truncate));
      std::vector<std::unique_ptr<ExecNode>> length_args;
      length_args.emplace_back(std::make_unique<FunctionNode>("Truncate", std::move(args)));
      std::unique_ptr<ExecNode> expr = std::make_unique<FunctionNode>("Len", std::move(length_args));
      ExecEngine engine;
      auto status = engine.Compile(expr, this->registry_);
      ASSERT_TRUE(status.ok()) << status.ToString();
      typename TestFixture::Input input{{nullptr, original}, {nullptr, 0}};
      RetType result;
      status = engine.Execute(&input, &result);
      ASSERT_TRUE(status.ok()) << status.ToString();
      EXPECT_EQ(std::get<uint64_t>(result), std::min(original, truncate));
    }
  }
}

class StringJoinLengthTest : public ::testing::Test {
 public:
  struct Input {
    StringListStruct lhs;
    StringListStruct rhs;
    StringStruct separator;
  };

  void SetUp() override {
    ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry_).ok());
    ASSERT_TRUE(registry_
                    ->RegisterReadOnlyCFunc(FunctionSignature("load_left", {ValueType::kPtr}, ValueType::kStringList),
                                            reinterpret_cast<void*>(LoadLeft))
                    .ok());
    ASSERT_TRUE(registry_
                    ->RegisterReadOnlyCFunc(FunctionSignature("load_right", {ValueType::kPtr}, ValueType::kStringList),
                                            reinterpret_cast<void*>(LoadRight))
                    .ok());
    ASSERT_TRUE(registry_
                    ->RegisterReadOnlyCFunc(FunctionSignature("load_separator", {ValueType::kPtr}, ValueType::kString),
                                            reinterpret_cast<void*>(LoadSeparator))
                    .ok());
  }

  static StringListStruct LoadLeft(void* input) { return static_cast<Input*>(input)->lhs; }
  static StringListStruct LoadRight(void* input) { return static_cast<Input*>(input)->rhs; }
  static StringStruct LoadSeparator(void* input) { return static_cast<Input*>(input)->separator; }

  void Compile(const char* name, ExecEngine* engine) const {
    std::vector<std::unique_ptr<ExecNode>> args;
    args.emplace_back(LoadInput("load_left"));
    args.emplace_back(LoadInput("load_right"));
    args.emplace_back(LoadInput("load_separator"));
    std::unique_ptr<ExecNode> expr = std::make_unique<FunctionNode>(name, std::move(args));
    const auto status = engine->Compile(expr, registry_);
    ASSERT_TRUE(status.ok()) << status.ToString();
  }

  std::unique_ptr<FunctionRegistry> registry_;
};

TEST_F(StringJoinLengthTest, CrossJoinEmptySideReturnsEmpty) {
  ExecEngine engine;
  Compile("CrossJoin", &engine);
  Input input{{nullptr, 0}, {nullptr, kMaxLength}, {nullptr, kMaxLength}};
  RetType result;
  const auto status = engine.Execute(&input, &result);
  ASSERT_TRUE(status.ok()) << status.ToString();
  EXPECT_TRUE(std::get<std::vector<std::string>>(result).empty());
}

TEST_F(StringJoinLengthTest, ZipConcatJoinsEachPairIndependently) {
  ExecEngine engine;
  Compile("ZipConcat", &engine);
  std::string text = "abc";
  std::vector<StringStruct> lhs = {{text.data(), 3}, {nullptr, 0}};
  std::vector<StringStruct> rhs = {{nullptr, 0}, {text.data(), 3}};
  Input input{{lhs.data(), 2}, {rhs.data(), 2}, {nullptr, 0}};
  RetType result;
  const auto status = engine.Execute(&input, &result);
  ASSERT_TRUE(status.ok()) << status.ToString();
  EXPECT_EQ(std::get<std::vector<std::string>>(result), (std::vector<std::string>{"abc", "abc"}));
}

TEST_F(StringJoinLengthTest, JoinsAllEmptyStrings) {
  for (const char* name : {"CrossJoin", "ZipConcat"}) {
    SCOPED_TRACE(name);
    ExecEngine engine;
    Compile(name, &engine);
    std::vector<StringStruct> values(2, StringStruct{nullptr, 0});
    Input input{{values.data(), 2}, {values.data(), 2}, {nullptr, 0}};
    RetType result;
    const auto status = engine.Execute(&input, &result);
    ASSERT_TRUE(status.ok()) << status.ToString();
    const size_t expected_size = std::string(name) == "CrossJoin" ? 4 : 2;
    EXPECT_EQ(std::get<std::vector<std::string>>(result), std::vector<std::string>(expected_size));
  }
}

class LengthIndexTest : public ::testing::Test {
 public:
  void SetUp() override {
    ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry_).ok());
    ASSERT_TRUE(registry_
                    ->RegisterReadOnlyCFunc(FunctionSignature("load_indices", {ValueType::kPtr}, ValueType::kU32List),
                                            reinterpret_cast<void*>(LoadIndices))
                    .ok());
    ASSERT_TRUE(registry_
                    ->RegisterReadOnlyCFunc(FunctionSignature("load_bitmap", {ValueType::kPtr}, ValueType::kU8List),
                                            reinterpret_cast<void*>(LoadBitmap))
                    .ok());
  }

  static U32ListStruct LoadIndices(void* input) { return *static_cast<U32ListStruct*>(input); }
  static U8ListStruct LoadBitmap(void* input) { return *static_cast<U8ListStruct*>(input); }

  void Run(const char* name, std::vector<std::unique_ptr<ExecNode>> args, void* input, RetType* result,
           Status* status) const {
    std::unique_ptr<ExecNode> expr = std::make_unique<FunctionNode>(name, std::move(args));
    ExecEngine engine;
    *status = engine.Compile(expr, registry_);
    ASSERT_TRUE(status->ok()) << status->ToString();
    *status = engine.Execute(input, result);
  }

  std::unique_ptr<FunctionRegistry> registry_;
};

TEST_F(LengthIndexTest, GroupCountCanReturnTwoToThe32) {
  std::vector<std::unique_ptr<ExecNode>> args;
  args.emplace_back(
      std::make_unique<ConstantListValueNode>(std::vector<uint64_t>{std::numeric_limits<uint32_t>::max()}));
  RetType result;
  Status status;
  Run("GroupCount", std::move(args), nullptr, &result, &status);
  ASSERT_TRUE(status.ok()) << status.ToString();
  EXPECT_EQ(std::get<uint64_t>(result), uint64_t{1} << 32);
}

TEST_F(LengthIndexTest, GroupCountPreserves64BitGroupIDs) {
  for (uint64_t id : {(uint64_t{1} << 32) + 17, (uint64_t{1} << 63) + 3, kMaxLength - 1}) {
    SCOPED_TRACE(id);
    std::vector<std::unique_ptr<ExecNode>> args;
    args.emplace_back(std::make_unique<ConstantListValueNode>(std::vector<uint64_t>{0, id, 1}));
    std::unique_ptr<ExecNode> expr = std::make_unique<FunctionNode>("GroupCount", std::move(args));
    ExecEngineOption options;
    options.enable_save_compiled = true;
    ExecEngine engine(options);
    auto status = engine.Compile(expr, registry_);
    ASSERT_TRUE(status.ok()) << status.ToString();
    std::string artifact;
    ASSERT_TRUE(engine.SaveCompiled(&artifact).ok());
    ExecEngine loaded;
    status = loaded.LoadCompiled(artifact, registry_);
    ASSERT_TRUE(status.ok()) << status.ToString();
    for (ExecEngine* current : {&engine, &loaded}) {
      RetType result;
      status = current->Execute(nullptr, &result);
      ASSERT_TRUE(status.ok()) << status.ToString();
      EXPECT_EQ(std::get<uint64_t>(result), id + 1);
    }
  }
}

TEST_F(LengthIndexTest, GetAtDoesNotTruncate64BitIndex) {
  std::vector<std::unique_ptr<ExecNode>> args;
  args.emplace_back(std::make_unique<ConstantListValueNode>(std::vector<int32_t>{42}));
  args.emplace_back(std::make_unique<ConstantValueNode>(uint64_t{1} << 32));
  RetType result;
  Status status;
  Run("GetAt", std::move(args), nullptr, &result, &status);
  ASSERT_TRUE(status.ok()) << status.ToString();
  EXPECT_EQ(std::get<int32_t>(result), 0);
}

TEST_F(LengthIndexTest, BitmapLengthValidationUsesAll64Bits) {
  U32ListStruct input{nullptr, uint64_t{1} << 32};
  std::vector<std::unique_ptr<ExecNode>> args;
  args.emplace_back(std::make_unique<ConstantListValueNode>(std::vector<uint8_t>{1}));
  args.emplace_back(LoadInput("load_indices"));
  args.emplace_back(std::make_unique<ConstantValueNode>(uint32_t{0}));
  RetType result;
  Status status;
  Run("IfByBitmap", std::move(args), &input, &result, &status);
  CheckRuntimeError(status, "bitmap len is too short");
}

}  // namespace
}  // namespace jitfusion
