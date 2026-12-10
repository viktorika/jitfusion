/*
 * @Author: victorika 
 * @Date: 2026-12-10 10:47:16 
 * @Last Modified by:   victorika 
 * @Last Modified time: 2026-12-10 10:47:16 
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
#include "exec_options.h"
#include "function_registry.h"
#include "gtest/gtest.h"
#include "type.h"

namespace jitfusion {
namespace {

template <typename ListType>
class StringIntegerCastTest : public ::testing::Test {
 public:
  using T = typename ListType::CElementType;

  void SetUp() override {
    ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry_).ok());
    ASSERT_TRUE(registry_
                    ->RegisterReadOnlyCFunc(FunctionSignature("load_string", {ValueType::kPtr}, ValueType::kString),
                                            reinterpret_cast<void*>(LoadString))
                    .ok());
    ASSERT_TRUE(
        registry_
            ->RegisterReadOnlyCFunc(FunctionSignature("load_strings", {ValueType::kPtr}, ValueType::kStringList),
                                    reinterpret_cast<void*>(LoadStrings))
            .ok());
  }

  static StringStruct LoadString(void* input) { return *static_cast<StringStruct*>(input); }
  static StringListStruct LoadStrings(void* input) { return *static_cast<StringListStruct*>(input); }

  static std::string CastName() {
    return std::string("Cast") + (std::is_signed_v<T> ? "I" : "U") + std::to_string(sizeof(T) * 8);
  }

  static std::unique_ptr<ExecNode> MakeCall(const std::string& name, std::unique_ptr<ExecNode> arg) {
    std::vector<std::unique_ptr<ExecNode>> args;
    args.emplace_back(std::move(arg));
    return std::make_unique<FunctionNode>(name, std::move(args));
  }

  static std::unique_ptr<ExecNode> ScalarCast() {
    return MakeCall(CastName(), MakeCall("load_string", std::make_unique<EntryArgumentNode>()));
  }

  static std::unique_ptr<ExecNode> ListCast() {
    return MakeCall(CastName() + "List", MakeCall("load_strings", std::make_unique<EntryArgumentNode>()));
  }

  static StringStruct StringValue(std::string& text) { return {text.data(), static_cast<uint32_t>(text.size())}; }

  static std::vector<StringStruct> StringValues(std::vector<std::string>& texts) {
    std::vector<StringStruct> values;
    values.reserve(texts.size());
    for (auto& text : texts) {
      values.emplace_back(StringValue(text));
    }
    return values;
  }

  static std::string OverflowInput() {
    if constexpr (std::is_same_v<T, uint64_t>) {
      return "18446744073709551616";
    }
    return std::to_string(static_cast<uint64_t>(std::numeric_limits<T>::max()) + 1);
  }

  static std::string UnderflowInput() {
    if constexpr (std::is_same_v<T, int64_t>) {
      return "-9223372036854775809";
    } else if constexpr (std::is_signed_v<T>) {
      return std::to_string(static_cast<int64_t>(std::numeric_limits<T>::lowest()) - 1);
    }
    return "-1";
  }

  static std::vector<std::string> InvalidInputs() {
    return {"", "abc", "123abc", "+1", " 1", "1 ", "0x10", "1.0", "1e2", "-", std::string("1\0x", 3)};
  }

  static void CheckError(const Status& status, const char* message) {
    ASSERT_FALSE(status.ok());
    EXPECT_EQ(status.ToString().find("Runtime Error: "), 0U);
    EXPECT_NE(status.ToString().find(message), std::string::npos) << status.ToString();
  }

  void CheckScalarError(ExecEngine& engine, std::string text, const char* message) {
    SCOPED_TRACE(text);
    auto input = StringValue(text);
    RetType result;
    const auto status = engine.Execute(&input, &result);
    CheckError(status, message);
  }

  void CheckListError(ExecEngine& engine, const std::string& text, const char* message) {
    SCOPED_TRACE(text);
    std::vector<std::string> texts = {"0", text, "1"};
    auto values = StringValues(texts);
    StringListStruct input{values.data(), static_cast<uint32_t>(values.size())};
    RetType result;
    const auto status = engine.Execute(&input, &result);
    CheckError(status, message);
    EXPECT_NE(status.ToString().find("at index 1"), std::string::npos);
  }

  std::unique_ptr<FunctionRegistry> registry_;
};

using IntegerLists = ::testing::Types<I8ListStruct, U8ListStruct, I16ListStruct, U16ListStruct, I32ListStruct,
                                      U32ListStruct, I64ListStruct, U64ListStruct>;
TYPED_TEST_SUITE(StringIntegerCastTest, IntegerLists);

TYPED_TEST(StringIntegerCastTest, ScalarAcceptsBounds) {
  using T = typename TestFixture::T;
  ExecEngine engine;
  auto status = engine.Compile(this->ScalarCast(), this->registry_);
  ASSERT_TRUE(status.ok()) << status.ToString();
  for (const T expected : {std::numeric_limits<T>::lowest(), T{0}, std::numeric_limits<T>::max()}) {
    std::string text = std::to_string(expected);
    SCOPED_TRACE(text);
    auto input = this->StringValue(text);
    RetType result;
    status = engine.Execute(&input, &result);
    ASSERT_TRUE(status.ok()) << status.ToString();
    EXPECT_EQ(std::get<T>(result), expected);
  }

  std::string text = "007";
  auto input = this->StringValue(text);
  RetType result;
  status = engine.Execute(&input, &result);
  ASSERT_TRUE(status.ok()) << status.ToString();
  EXPECT_EQ(std::get<T>(result), T{7});
}

TYPED_TEST(StringIntegerCastTest, ScalarRejectsOutOfRange) {
  using T = typename TestFixture::T;
  ExecEngine engine;
  const auto status = engine.Compile(this->ScalarCast(), this->registry_);
  ASSERT_TRUE(status.ok()) << status.ToString();
  this->CheckScalarError(engine, this->OverflowInput(), "out of range");
  this->CheckScalarError(engine, this->UnderflowInput(), std::is_signed_v<T> ? "out of range" : "invalid");
}

TYPED_TEST(StringIntegerCastTest, ScalarRequiresCompleteDecimalString) {
  ExecEngine engine;
  const auto status = engine.Compile(this->ScalarCast(), this->registry_);
  ASSERT_TRUE(status.ok()) << status.ToString();
  for (const auto& input : this->InvalidInputs()) {
    this->CheckScalarError(engine, input, "invalid string-to-integer cast");
  }
}

TYPED_TEST(StringIntegerCastTest, ScalarRejectsNullEmptyStringAndClearsContext) {
  using T = typename TestFixture::T;
  ExecEngine engine;
  auto status = engine.Compile(this->ScalarCast(), this->registry_);
  ASSERT_TRUE(status.ok()) << status.ToString();
  ExecContext context(4096);
  StringStruct input{nullptr, 0};
  RetType result;
  status = engine.Execute(context, &input, &result);
  this->CheckError(status, "invalid");
  EXPECT_FALSE(context.HasErrors());

  std::string text = "7";
  input = this->StringValue(text);
  status = engine.Execute(context, &input, &result);
  ASSERT_TRUE(status.ok()) << status.ToString();
  EXPECT_EQ(std::get<T>(result), T{7});
}

TYPED_TEST(StringIntegerCastTest, ListAcceptsBounds) {
  using T = typename TestFixture::T;
  ExecEngine engine;
  auto status = engine.Compile(this->ListCast(), this->registry_);
  ASSERT_TRUE(status.ok()) << status.ToString();
  std::vector<std::string> texts = {std::to_string(std::numeric_limits<T>::lowest()), "0",
                                    std::to_string(std::numeric_limits<T>::max())};
  auto values = this->StringValues(texts);
  StringListStruct input{values.data(), static_cast<uint32_t>(values.size())};
  RetType result;
  status = engine.Execute(&input, &result);
  ASSERT_TRUE(status.ok()) << status.ToString();
  const std::vector<T> expected = {std::numeric_limits<T>::lowest(), T{0}, std::numeric_limits<T>::max()};
  EXPECT_EQ(std::get<std::vector<T>>(result), expected);
}

TYPED_TEST(StringIntegerCastTest, ListRejectsOutOfRangeWithIndex) {
  using T = typename TestFixture::T;
  ExecEngine engine;
  const auto status = engine.Compile(this->ListCast(), this->registry_);
  ASSERT_TRUE(status.ok()) << status.ToString();
  this->CheckListError(engine, this->OverflowInput(), "out of range");
  this->CheckListError(engine, this->UnderflowInput(), std::is_signed_v<T> ? "out of range" : "invalid");
}

TYPED_TEST(StringIntegerCastTest, ListRequiresCompleteDecimalStrings) {
  ExecEngine engine;
  const auto status = engine.Compile(this->ListCast(), this->registry_);
  ASSERT_TRUE(status.ok()) << status.ToString();
  for (const auto& input : this->InvalidInputs()) {
    this->CheckListError(engine, input, "invalid string-to-integer cast");
  }
}

TYPED_TEST(StringIntegerCastTest, ListAcceptsEmptyListAndRejectsNullEmptyElement) {
  ExecEngine engine;
  auto status = engine.Compile(this->ListCast(), this->registry_);
  ASSERT_TRUE(status.ok()) << status.ToString();
  StringListStruct input{nullptr, 0};
  RetType result;
  status = engine.Execute(&input, &result);
  ASSERT_TRUE(status.ok()) << status.ToString();
  EXPECT_TRUE(std::get<std::vector<typename TestFixture::T>>(result).empty());

  StringStruct empty{nullptr, 0};
  input = {&empty, 1};
  status = engine.Execute(&input, &result);
  this->CheckError(status, "invalid string-to-integer cast at index 0");
}

TYPED_TEST(StringIntegerCastTest, ScalarSaveLoadPreservesValidation) {
  ExecEngineOption option;
  option.enable_save_compiled = true;
  ExecEngine source(option);
  auto status = source.Compile(this->ScalarCast(), this->registry_);
  ASSERT_TRUE(status.ok()) << status.ToString();
  std::string blob;
  status = source.SaveCompiled(&blob);
  ASSERT_TRUE(status.ok()) << status.ToString();

  ExecEngine loaded;
  status = loaded.LoadCompiled(blob, this->registry_);
  ASSERT_TRUE(status.ok()) << status.ToString();
  this->CheckScalarError(loaded, this->OverflowInput(), "out of range");
  std::string text = "7";
  auto input = this->StringValue(text);
  RetType result;
  status = loaded.Execute(&input, &result);
  ASSERT_TRUE(status.ok()) << status.ToString();
  EXPECT_EQ(std::get<typename TestFixture::T>(result), 7);
}

TYPED_TEST(StringIntegerCastTest, ExplicitExecContextPreservesValidation) {
  auto scalar = this->ScalarCast();
  static_cast<FunctionNode*>(scalar.get())->AppendArgs(std::make_unique<ExecContextNode>());
  ExecEngine scalar_engine;
  auto status = scalar_engine.Compile(scalar, this->registry_);
  ASSERT_TRUE(status.ok()) << status.ToString();
  this->CheckScalarError(scalar_engine, this->OverflowInput(), "out of range");

  auto list = this->ListCast();
  static_cast<FunctionNode*>(list.get())->AppendArgs(std::make_unique<ExecContextNode>());
  ExecEngine list_engine;
  status = list_engine.Compile(list, this->registry_);
  ASSERT_TRUE(status.ok()) << status.ToString();
  this->CheckListError(list_engine, this->OverflowInput(), "out of range");
}

}  // namespace
}  // namespace jitfusion
