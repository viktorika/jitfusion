/*
 * @Author: victorika
 * @Date: 2026-05-09 14:40:12
 * @Last Modified by: victorika
 * @Last Modified time: 2026-12-09 19:14:21
 */
#include <array>
#include <clocale>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <variant>
#if defined(__APPLE__)
#  include <xlocale.h>
#endif
#include "ast_builder.h"
#include "athena.h"
#include "gtest/gtest.h"

using athena::AthenaExpression;
using athena::FunctionRegistry;
using athena::FunctionRegistryFactory;
using athena::RetType;

namespace {

#if defined(__unix__) || defined(__APPLE__)
class ScopedNumericLocale {
 public:
  explicit ScopedNumericLocale(const char* name) : locale_(newlocale(LC_NUMERIC_MASK, name, nullptr)) {
    if (locale_ != nullptr) {
      previous_ = uselocale(locale_);
      if (previous_ == nullptr) {
        freelocale(locale_);
        locale_ = nullptr;
      }
    }
  }

  ~ScopedNumericLocale() {
    if (locale_ != nullptr) {
      uselocale(previous_);
      freelocale(locale_);
    }
  }

  ScopedNumericLocale(const ScopedNumericLocale&) = delete;
  ScopedNumericLocale& operator=(const ScopedNumericLocale&) = delete;

  [[nodiscard]] bool IsActive() const { return locale_ != nullptr; }

 private:
  locale_t locale_;
  locale_t previous_{nullptr};
};
#endif

template <typename T>
void CheckScalarLiteral(const std::unique_ptr<FunctionRegistry>& registry, const std::string& literal,
                        const T& expected) {
  SCOPED_TRACE(literal);
  AthenaExpression expression;
  auto st = expression.Compile(literal + ";", registry);
  ASSERT_TRUE(st.ok()) << st.ToString();
  RetType result;
  st = expression.Execute(nullptr, &result);
  ASSERT_TRUE(st.ok()) << st.ToString();
  ASSERT_TRUE(std::holds_alternative<T>(result));
  EXPECT_EQ(std::get<T>(result), expected);
}

template <typename T, size_t N>
void CheckCppListLiteral(const std::unique_ptr<FunctionRegistry>& registry, const std::string& literal,
                         const std::array<T, N>& expected) {
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, literal, std::vector<T>(expected.begin(), expected.end())));
}

template <typename T>
void CheckIntegerConstantAst(const std::string& literal, T expected) {
  SCOPED_TRACE(literal);
  athena::ProgramAstBuilder builder;
  std::unique_ptr<jitfusion::ExecNode> node;
  const std::string code = literal + ";";
  auto st = builder.BuildExpression(code, &node);
  ASSERT_TRUE(st.ok()) << st.ToString();
  auto* root = dynamic_cast<jitfusion::NoOPNode*>(node.get());
  ASSERT_NE(root, nullptr);
  ASSERT_EQ(root->GetArgs().size(), 1U);
  auto* constant = dynamic_cast<jitfusion::ConstantValueNode*>(root->GetArgs().front().get());
  ASSERT_NE(constant, nullptr) << node->ToString();
  ASSERT_TRUE(std::holds_alternative<T>(constant->GetVal()));
  EXPECT_EQ(std::get<T>(constant->GetVal()), expected);
  const auto& loc = constant->GetLocation();
  EXPECT_EQ(loc.begin_col, 1);
  EXPECT_EQ(loc.end_col, static_cast<int>(literal.size() + 1));
}

template <typename T>
void CheckIntegerNegationAst(const std::string& literal, T magnitude) {
  SCOPED_TRACE(literal);
  athena::ProgramAstBuilder builder;
  std::unique_ptr<jitfusion::ExecNode> node;
  const std::string code = literal + ";";
  auto st = builder.BuildExpression(code, &node);
  ASSERT_TRUE(st.ok()) << st.ToString();
  auto* root = dynamic_cast<jitfusion::NoOPNode*>(node.get());
  ASSERT_NE(root, nullptr);
  ASSERT_EQ(root->GetArgs().size(), 1U);
  auto* unary = dynamic_cast<jitfusion::UnaryOPNode*>(root->GetArgs().front().get());
  ASSERT_NE(unary, nullptr) << node->ToString();
  EXPECT_EQ(unary->GetOp(), jitfusion::UnaryOPType::kMinus);
  auto* constant = dynamic_cast<jitfusion::ConstantValueNode*>(unary->GetChild());
  ASSERT_NE(constant, nullptr);
  ASSERT_TRUE(std::holds_alternative<T>(constant->GetVal()));
  EXPECT_EQ(std::get<T>(constant->GetVal()), magnitude);
  EXPECT_EQ(unary->GetLocation().begin_col, 1);
  EXPECT_EQ(unary->GetLocation().end_col, static_cast<int>(literal.size() + 1));
}

template <typename T>
void CheckIntegerListAst(const std::string& literal, T max, T first = T{0}) {
  SCOPED_TRACE(literal);
  athena::ProgramAstBuilder builder;
  std::unique_ptr<jitfusion::ExecNode> node;
  const std::string code = literal + ";";
  auto st = builder.BuildExpression(code, &node);
  ASSERT_TRUE(st.ok()) << st.ToString();
  auto* root = dynamic_cast<jitfusion::NoOPNode*>(node.get());
  ASSERT_NE(root, nullptr);
  ASSERT_EQ(root->GetArgs().size(), 1U);
  auto* list = dynamic_cast<jitfusion::ConstantListValueNode*>(root->GetArgs().front().get());
  ASSERT_NE(list, nullptr) << node->ToString();
  ASSERT_TRUE(std::holds_alternative<std::vector<T>>(list->GetValList()));
  EXPECT_EQ(std::get<std::vector<T>>(list->GetValList()), (std::vector<T>{first, max}));
}

void CheckLiteralError(const std::unique_ptr<FunctionRegistry>& registry, const std::string& literal,
                       const std::string& expected_error) {
  SCOPED_TRACE(literal);
  AthenaExpression expression;
  auto st = jitfusion::Status::OK();
  ASSERT_NO_THROW(st = expression.Compile(literal + ";", registry));
  ASSERT_FALSE(st.ok());
  const std::string message = st.ToString();
  EXPECT_EQ(message.find("Parse Error:"), 0U) << message;
  EXPECT_NE(message.find(expected_error), std::string::npos) << message;
  EXPECT_NE(message.find("line 1"), std::string::npos) << message;
}

#if defined(__unix__) || defined(__APPLE__)
void CheckLocaleDecimalLiterals(const std::unique_ptr<FunctionRegistry>& registry) {
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "1.5", 1.5));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "1.5f32", 1.5F));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, ".5", 0.5));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "5.", 5.0));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "1.5e-3f64", 1.5e-3));
  ASSERT_NO_FATAL_FAILURE(CheckCppListLiteral(registry, "[1.5, -2.5]", std::array{1.5, -2.5}));
}

void CheckLocaleSubnormalLiterals(const std::unique_ptr<FunctionRegistry>& registry) {
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "1e-40f32", 1e-40F));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "5e-324", std::numeric_limits<double>::denorm_min()));
}

void CheckLocaleLiteralErrors(const std::unique_ptr<FunctionRegistry>& registry) {
  ASSERT_NO_FATAL_FAILURE(CheckLiteralError(registry, "1e309", "out of range for f64"));
  ASSERT_NO_FATAL_FAILURE(CheckLiteralError(registry, "1e-400f32", "out of range for f32"));
}
#endif

void CheckPositiveMinMagnitudeErrors(const std::unique_ptr<FunctionRegistry>& registry, const std::string& literal) {
  const std::string error = "out of range";
  ASSERT_NO_FATAL_FAILURE(CheckLiteralError(registry, literal, error));
  ASSERT_NO_FATAL_FAILURE(CheckLiteralError(registry, "+" + literal, error));
  ASSERT_NO_FATAL_FAILURE(CheckLiteralError(registry, "(" + literal + ")", error));
  ASSERT_NO_FATAL_FAILURE(CheckLiteralError(registry, "1 - " + literal, error));
  ASSERT_NO_FATAL_FAILURE(CheckLiteralError(registry, "[" + literal + "]", error));
  ASSERT_NO_FATAL_FAILURE(CheckLiteralError(registry, "if(1, " + literal + ", 0)", error));
}

}  // namespace

TEST(ConstValueTest, SignedIntegerMaximums) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "127i8", std::numeric_limits<int8_t>::max()));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "32767i16", std::numeric_limits<int16_t>::max()));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "2147483647", std::numeric_limits<int32_t>::max()));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "2147483647i32", std::numeric_limits<int32_t>::max()));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "9223372036854775807i64", std::numeric_limits<int64_t>::max()));
}

TEST(ConstValueTest, DefaultIntegerLiteralsChooseSignedWidthBeforeNegation) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "2147483648", int64_t{2147483648LL}));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "3000000000", int64_t{3000000000LL}));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "-2147483648", int64_t{-2147483648LL}));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "-2147483649", int64_t{-2147483649LL}));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "9223372036854775807", std::numeric_limits<int64_t>::max()));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "-127i8 - 1i8", int32_t{-128}));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "-2147483647i32 - 1i32", std::numeric_limits<int32_t>::min()));
  ASSERT_NO_FATAL_FAILURE(
      CheckScalarLiteral(registry, "-9223372036854775807i64 - 1i64", std::numeric_limits<int64_t>::min()));
  ASSERT_NO_FATAL_FAILURE(CheckIntegerConstantAst("2147483648", int64_t{2147483648LL}));
}

TEST(ConstValueTest, NegativeIntegersKeepUnaryNodes) {
  ASSERT_NO_FATAL_FAILURE(CheckIntegerNegationAst("-123", int32_t{123}));
  ASSERT_NO_FATAL_FAILURE(CheckIntegerNegationAst("-(123)", int32_t{123}));
  ASSERT_NO_FATAL_FAILURE(CheckIntegerNegationAst("-12i8", int8_t{12}));
  ASSERT_NO_FATAL_FAILURE(CheckIntegerNegationAst("-123i16", int16_t{123}));
  ASSERT_NO_FATAL_FAILURE(CheckIntegerNegationAst("-123i64", int64_t{123}));
  ASSERT_NO_FATAL_FAILURE(CheckIntegerNegationAst("-2147483648", int64_t{2147483648LL}));
}

TEST(ConstValueTest, NonLiteralNegationKeepsUnaryNode) {
  athena::ProgramAstBuilder builder;
  std::unique_ptr<jitfusion::ExecNode> node;
  const std::string code = "x = 123; -x; -(1 + 2);";
  auto st = builder.BuildPipeline(code, &node);
  ASSERT_TRUE(st.ok()) << st.ToString();
  auto* root = dynamic_cast<jitfusion::NoOPNode*>(node.get());
  ASSERT_NE(root, nullptr);
  ASSERT_EQ(root->GetArgs().size(), 3U);
  auto* variable = dynamic_cast<jitfusion::UnaryOPNode*>(root->GetArgs()[1].get());
  ASSERT_NE(variable, nullptr);
  EXPECT_EQ(variable->GetOp(), jitfusion::UnaryOPType::kMinus);
  EXPECT_EQ(variable->GetChild()->GetExecNodeType(), jitfusion::ExecNodeType::kRefNode);
  auto* expression = dynamic_cast<jitfusion::UnaryOPNode*>(root->GetArgs()[2].get());
  ASSERT_NE(expression, nullptr);
  EXPECT_EQ(expression->GetOp(), jitfusion::UnaryOPType::kMinus);
  EXPECT_EQ(expression->GetChild()->GetExecNodeType(), jitfusion::ExecNodeType::kBinaryOPNode);
}

TEST(ConstValueTest, UnsignedNegationPreservesPromotionAndWrapping) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "-255u8", int32_t{-255}));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "-65535u16", int32_t{-65535}));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "-4294967295u32", uint32_t{1}));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "-18446744073709551615u64", uint64_t{1}));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "-0u8", int32_t{0}));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "-0u64", uint64_t{0}));
}

TEST(ConstValueTest, IntegerLiteralNegationPreservesZeroAndPrecedence) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "-0", int32_t{0}));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "-0i8", int32_t{0}));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "-0i64", int64_t{0}));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "-2*3", int32_t{-6}));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "-(1+2)", int32_t{-3}));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "--127i8", int32_t{127}));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "-+123", int32_t{-123}));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "-12i8", int32_t{-12}));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "+12i8", int32_t{12}));
}

TEST(ConstValueTest, IntegerListBoundariesPreserveElementTypes) {
  ASSERT_NO_FATAL_FAILURE(CheckIntegerListAst("[0i8, 127i8]", std::numeric_limits<int8_t>::max()));
  ASSERT_NO_FATAL_FAILURE(CheckIntegerListAst("[0i16, 32767i16]", std::numeric_limits<int16_t>::max()));
  ASSERT_NO_FATAL_FAILURE(CheckIntegerListAst("[0, 2147483647]", std::numeric_limits<int32_t>::max()));
  ASSERT_NO_FATAL_FAILURE(CheckIntegerListAst("[0i64, 9223372036854775807i64]", std::numeric_limits<int64_t>::max()));
  ASSERT_NO_FATAL_FAILURE(CheckIntegerListAst("[0u8, 255u8]", std::numeric_limits<uint8_t>::max()));
  ASSERT_NO_FATAL_FAILURE(CheckIntegerListAst("[0u16, 65535u16]", std::numeric_limits<uint16_t>::max()));
  ASSERT_NO_FATAL_FAILURE(CheckIntegerListAst("[0u32, 4294967295u32]", std::numeric_limits<uint32_t>::max()));
  ASSERT_NO_FATAL_FAILURE(CheckIntegerListAst("[0u64, 18446744073709551615u64]", std::numeric_limits<uint64_t>::max()));
  ASSERT_NO_FATAL_FAILURE(
      CheckIntegerListAst("[2147483648, 3000000000]", int64_t{3000000000LL}, int64_t{2147483648LL}));
}

TEST(ConstValueTest, IntegerListOverflowIsCheckedAtEveryPosition) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  for (const char* literal :
       {"[129i8]", "[0i8, 128i8]", "[0i16, 32768i16]", "[0, 2147483648i32]", "[0i64, 9223372036854775808i64]",
        "[0u8, 256u8]", "[0u16, 65536u16]", "[0u32, 4294967296u32]", "[0u64, 18446744073709551616u64]"}) {
    ASSERT_NO_FATAL_FAILURE(CheckLiteralError(registry, literal, "out of range"));
  }
}

TEST(ConstValueTest, MixedWidthIntegerListsRequireExplicitSuffixes) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  ASSERT_NO_FATAL_FAILURE(CheckLiteralError(registry, "[1, 3000000000]", "list elements must have the same type"));
  ASSERT_NO_FATAL_FAILURE(CheckIntegerListAst("[1i64, 3000000000]", int64_t{3000000000LL}, int64_t{1}));
}

TEST(ConstValueTest, SignedIntegerListsSupportUnarySigns) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  ASSERT_NO_FATAL_FAILURE(CheckCppListLiteral(registry, "[-1, 2]", std::array{-1, 2}));
  ASSERT_NO_FATAL_FAILURE(CheckCppListLiteral(registry, "[1, -2, +3]", std::array{1, -2, +3}));
  ASSERT_NO_FATAL_FAILURE(CheckCppListLiteral(registry, "[-1i64, +2i64]", std::array{-int64_t{1}, +int64_t{2}}));
  ASSERT_NO_FATAL_FAILURE(CheckIntegerListAst("[-1, 2]", int32_t{2}, int32_t{-1}));
  ASSERT_NO_FATAL_FAILURE(CheckCppListLiteral(registry, "[-2147483648, 2147483648]",
                                              std::array{-int64_t{2147483648LL}, int64_t{2147483648LL}}));
}

TEST(ConstValueTest, IntegerListUnarySignsMatchCppPromotion) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  ASSERT_NO_FATAL_FAILURE(CheckCppListLiteral(registry, "[-1i8, +2i8]", std::array{-int8_t{1}, +int8_t{2}}));
  ASSERT_NO_FATAL_FAILURE(CheckCppListLiteral(registry, "[-1i16, +2i16]", std::array{-int16_t{1}, +int16_t{2}}));
  ASSERT_NO_FATAL_FAILURE(CheckCppListLiteral(registry, "[-255u8, +2u8]", std::array{-uint8_t{255}, +uint8_t{2}}));
  ASSERT_NO_FATAL_FAILURE(
      CheckCppListLiteral(registry, "[-65535u16, +2u16]", std::array{-uint16_t{65535}, +uint16_t{2}}));
  ASSERT_NO_FATAL_FAILURE(CheckCppListLiteral(registry, "[-1i8, 2, +3u16]", std::array{-int8_t{1}, 2, +uint16_t{3}}));
  ASSERT_NO_FATAL_FAILURE(CheckIntegerListAst("[-1i8, +2i8]", int32_t{2}, int32_t{-1}));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "CastI8List([-128, 127])", std::vector<int8_t>{-128, 127}));
}

TEST(ConstValueTest, UnsignedListNegationPreservesWrapping) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  ASSERT_NO_FATAL_FAILURE(CheckCppListLiteral(registry, "[-4294967295u32, +2u32]",
                                              std::array{-std::numeric_limits<uint32_t>::max(), +uint32_t{2}}));
  ASSERT_NO_FATAL_FAILURE(CheckCppListLiteral(registry, "[-18446744073709551615u64, +2u64]",
                                              std::array{-std::numeric_limits<uint64_t>::max(), +uint64_t{2}}));
  ASSERT_NO_FATAL_FAILURE(CheckCppListLiteral(registry, "[-0u32, +0u32]", std::array{-uint32_t{0}, +uint32_t{0}}));
}

TEST(ConstValueTest, NumericListSignsSupportParenthesesAndComments) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  ASSERT_NO_FATAL_FAILURE(
      CheckCppListLiteral(registry, "[- /* gap */ (1), +((2)), --3, -+4]", std::array{-1, +2, -(-3), -(+4)}));
  ASSERT_NO_FATAL_FAILURE(CheckCppListLiteral(registry, "[(1i8), (2i8)]", std::array{int8_t{1}, int8_t{2}}));
}

TEST(ConstValueTest, NumericListsRejectDifferentResultTypes) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  for (const char* literal : {"[-1i8, 2i8]", "[1i8, -2i8]", "[1u16, +2u16]", "[-1, 2i64]", "[1, 2.0]", "[1.0f32, 2.0]",
                              "[1, \"2\"]", "[\"1\", 2]"}) {
    ASSERT_NO_FATAL_FAILURE(CheckLiteralError(registry, literal, "list elements must have the same type"));
  }
}

TEST(ConstValueTest, SignedListsCheckLiteralRangeBeforeNegation) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  for (const char* literal : {"[-128i8]", "[0, -128i8]", "[-32768i16]", "[-2147483648i32]", "[-9223372036854775808i64]",
                              "[-256u8]", "[0u64, -18446744073709551616u64]"}) {
    ASSERT_NO_FATAL_FAILURE(CheckLiteralError(registry, literal, "out of range"));
  }
}

TEST(ConstValueTest, ListsStillRequireLiteralElements) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  for (const char* literal : {"[1 + 2]", "x = 1; [x]", "[CastI8(1)]", "[-\"1\"]", "[]"}) {
    ASSERT_NO_FATAL_FAILURE(CheckLiteralError(registry, literal, "syntax error"));
  }
}

TEST(ConstValueTest, OutOfRangeIntegersCannotBeHiddenInsideExpressions) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  for (const char* literal : {"-(2147483648i32+0)", "-(+2147483648i32)", "~2147483648i32", "not 2147483648i32",
                              "2147483648i32 and 0", "0 or 2147483648i32", "2147483648i32 in [0]",
                              "[0] in 2147483648i32", "x = 2147483648i32; -x", "x = 1; x-2147483648i32"}) {
    ASSERT_NO_FATAL_FAILURE(CheckLiteralError(registry, literal, "out of range"));
  }
}

TEST(ConstValueTest, UnsignedIntegerMaximums) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "255u8", std::numeric_limits<uint8_t>::max()));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "65535u16", std::numeric_limits<uint16_t>::max()));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "4294967295u32", std::numeric_limits<uint32_t>::max()));
  ASSERT_NO_FATAL_FAILURE(
      CheckScalarLiteral(registry, "18446744073709551615u64", std::numeric_limits<uint64_t>::max()));
}

TEST(ConstValueTest, IntegerLiteralOverflowReturnsParseError) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  for (const char* literal :
       {"9223372036854775808", "-9223372036854775808", "129i8", "32769i16", "2147483649i32", "9223372036854775809i64",
        "-129i8", "-32769i16", "-2147483649i32", "-9223372036854775809i64", "300u8", "256u8", "65536u16",
        "4294967296u32", "18446744073709551616u64", "999999999999999999999999999999999999999999999999"}) {
    ASSERT_NO_FATAL_FAILURE(CheckLiteralError(registry, literal, "out of range"));
  }
}

TEST(ConstValueTest, FixedWidthIntegerRangeIsCheckedBeforeUnaryMinus) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  for (const char* literal : {"128i8", "32768i16", "2147483648i32", "9223372036854775808i64"}) {
    ASSERT_NO_FATAL_FAILURE(CheckPositiveMinMagnitudeErrors(registry, literal));
    ASSERT_NO_FATAL_FAILURE(CheckLiteralError(registry, "-" + std::string(literal), "out of range"));
    ASSERT_NO_FATAL_FAILURE(CheckLiteralError(registry, "-(" + std::string(literal) + ")", "out of range"));
  }
}

TEST(ConstValueTest, ExplicitIntegerCastsUseCppConversionRules) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "CastI8(-128)", std::numeric_limits<int8_t>::min()));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "CastI16(-32768)", std::numeric_limits<int16_t>::min()));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "CastI32(-2147483648)", std::numeric_limits<int32_t>::min()));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "CastI32(255u8)", static_cast<int32_t>(uint8_t{255})));
  ASSERT_NO_FATAL_FAILURE(
      CheckScalarLiteral(registry, "CastI64(4294967295u32)", static_cast<int64_t>(uint32_t{4294967295U})));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "CastU32(-1i8)", static_cast<uint32_t>(int8_t{-1})));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "CastU64(-1i32)", static_cast<uint64_t>(int32_t{-1})));
}

TEST(ConstValueTest, NegationWithParenthesesAndComments) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "- ( ( 2147483648 ) )", int64_t{-2147483648LL}));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "- /* gap */ 127i8", int32_t{-127}));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "-(32767i16)", int32_t{-32767}));
  ASSERT_NO_FATAL_FAILURE(
      CheckScalarLiteral(registry, "-\n9223372036854775807i64", -std::numeric_limits<int64_t>::max()));
}

TEST(ConstValueTest, IntegerLiteralParsingPreservesOperatorsAndLeadingZeros) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "1-2", int32_t{-1}));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "1--2", int32_t{3}));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "1-(-127i8)", int32_t{128}));
  ASSERT_NO_FATAL_FAILURE(
      CheckScalarLiteral(registry, "00000000000000000000000000000000000000000000000042", int32_t{42}));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "000255u8", uint8_t{255}));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "0i64", int64_t{0}));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "0u64", uint64_t{0}));
}

TEST(ConstValueTest, FloatingPointLiteralLimitsAndFormats) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "3.5f32", 3.5F));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "42f32", 42.0F));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "42f64", 42.0));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, ".5", 0.5));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "5.", 5.0));
  ASSERT_NO_FATAL_FAILURE(
      CheckScalarLiteral(registry, "340282346638528859811704183484516925440f32", std::numeric_limits<float>::max()));
}

TEST(ConstValueTest, F64SubnormalLiterals) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "1e-308", 1e-308));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "5e-324", std::numeric_limits<double>::denorm_min()));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "3e-324f64", std::numeric_limits<double>::denorm_min()));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "-5e-324", -std::numeric_limits<double>::denorm_min()));
  ASSERT_NO_FATAL_FAILURE(
      CheckScalarLiteral(registry, "2.225073858507201e-308", std::nextafter(std::numeric_limits<double>::min(), 0.0)));
  ASSERT_NO_FATAL_FAILURE(CheckCppListLiteral(registry, "[5e-324, -1e-308]",
                                              std::array{std::numeric_limits<double>::denorm_min(), -1e-308}));
}

TEST(ConstValueTest, F32SubnormalLiterals) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "1e-40f32", 1e-40F));
  ASSERT_NO_FATAL_FAILURE(
      CheckScalarLiteral(registry, "1.401298464324817e-45f32", std::numeric_limits<float>::denorm_min()));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "8e-46f32", std::numeric_limits<float>::denorm_min()));
  ASSERT_NO_FATAL_FAILURE(
      CheckScalarLiteral(registry, "-1.401298464324817e-45f32", -std::numeric_limits<float>::denorm_min()));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "1.1754942106924411e-38f32",
                                             std::nextafter(std::numeric_limits<float>::min(), 0.0F)));
  ASSERT_NO_FATAL_FAILURE(CheckCppListLiteral(registry, "[1e-40f32, -8e-46f32]",
                                              std::array{1e-40F, -std::numeric_limits<float>::denorm_min()}));
}

TEST(ConstValueTest, FloatingPointLiteralsRoundDirectlyToTargetType) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "1.0000000596046448f32", std::nextafter(1.0F, 2.0F)));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "1.0000000596046447f32", 1.0F));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "1.000000059604644775390625f32", 1.0F));
}

TEST(ConstValueTest, FloatingPointZeroLiteralsWithLargeExponents) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "0e-400", 0.0));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "0.0e400f64", 0.0));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "0e-100f32", 0.0F));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "0.0e100f32", 0.0F));
}

#if defined(__unix__) || defined(__APPLE__)
TEST(ConstValueTest, FloatingPointLiteralsIgnoreNumericLocale) {
  const ScopedNumericLocale locale("de_DE.UTF-8");
  if (!locale.IsActive()) {
    GTEST_SKIP() << "de_DE.UTF-8 locale is not installed";
  }
  ASSERT_STREQ(std::localeconv()->decimal_point, ",");
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  ASSERT_NO_FATAL_FAILURE(CheckLocaleDecimalLiterals(registry));
  ASSERT_NO_FATAL_FAILURE(CheckLocaleSubnormalLiterals(registry));
  ASSERT_NO_FATAL_FAILURE(CheckLocaleLiteralErrors(registry));
}
#endif

TEST(ConstValueTest, ScientificNotationSupportsSignsAndSuffixes) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "1e20", 1e20));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "1E+20", 1E+20));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "1.5e-3", 1.5e-3));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, ".5e2", .5e2));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "5.e-1", 5.e-1));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "-1e-3", -1e-3));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "1e2-3", 97.0));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "1e-2+3", 3.01));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "1e20f32", 1e20F));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, "1e20f64", 1e20));
}

TEST(ConstValueTest, FloatingPointListsSupportSignsAndScientificNotation) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  ASSERT_NO_FATAL_FAILURE(CheckCppListLiteral(registry, "[-1.5, +2.0]", std::array{-1.5, +2.0}));
  ASSERT_NO_FATAL_FAILURE(CheckCppListLiteral(registry, "[-1e-3, +2E+2, 3.0]", std::array{-1e-3, +2E+2, 3.0}));
  ASSERT_NO_FATAL_FAILURE(CheckCppListLiteral(registry, "[-1.5f32, +2e2f32]", std::array{-1.5F, +2e2F}));
  AthenaExpression expression;
  ASSERT_TRUE(expression.Compile("[-0.0, +0.0];", registry).ok());
  RetType result;
  ASSERT_TRUE(expression.Execute(nullptr, &result).ok());
  ASSERT_TRUE(std::holds_alternative<std::vector<double>>(result));
  const auto& values = std::get<std::vector<double>>(result);
  ASSERT_EQ(values.size(), 2U);
  EXPECT_EQ(values[0], 0.0);
  EXPECT_TRUE(std::signbit(values[0]));
  EXPECT_FALSE(std::signbit(values[1]));
}

TEST(ConstValueTest, ScientificNotationRejectsIncompleteExponentsAndInvalidSuffixes) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  for (const char* literal : {"1e", "1e+", "1e-", "1.0e", ".5e+", "1e 2", "1e2u32", "1e2i64"}) {
    ASSERT_NO_FATAL_FAILURE(CheckLiteralError(registry, literal, "syntax error"));
  }
}

TEST(ConstValueTest, ScientificNotationRangeErrorsReturnParseError) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  for (const char* literal :
       {"1e309", "1e309f64", "-1e309", "1e-400", "1e-324", "2e-324", "-2e-324", "[0.0, -1e309]"}) {
    ASSERT_NO_FATAL_FAILURE(CheckLiteralError(registry, literal, "out of range for f64"));
  }
  for (const char* literal : {"1e39f32", "-1e39f32", "1e-100f32", "1e-46f32", "7e-46f32", "[0f32, -1e39f32]"}) {
    ASSERT_NO_FATAL_FAILURE(CheckLiteralError(registry, literal, "out of range for f32"));
  }
}

TEST(ConstValueTest, FloatingPointLiteralOverflowReturnsParseError) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  const std::string huge = std::string(400, '9');
  ASSERT_NO_FATAL_FAILURE(CheckLiteralError(registry, huge + ".0", "out of range for f64"));
  ASSERT_NO_FATAL_FAILURE(CheckLiteralError(registry, huge + ".0f64", "out of range for f64"));
  ASSERT_NO_FATAL_FAILURE(CheckLiteralError(registry, huge + "f64", "out of range for f64"));
  ASSERT_NO_FATAL_FAILURE(CheckLiteralError(registry, huge + ".0f32", "out of range for f32"));
  ASSERT_NO_FATAL_FAILURE(CheckLiteralError(registry, huge + "f32", "out of range for f32"));
}

TEST(ConstValueTest, FloatingPointLiteralUnderflowReturnsParseError) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  const std::string tiny = "0." + std::string(400, '0') + "1";
  ASSERT_NO_FATAL_FAILURE(CheckLiteralError(registry, tiny, "out of range for f64"));
  ASSERT_NO_FATAL_FAILURE(CheckLiteralError(registry, tiny + "f32", "out of range for f32"));
}

TEST(ConstValueTest, CompileSucceedsAfterLiteralParseError) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  AthenaExpression expression;
  auto st = jitfusion::Status::OK();
  ASSERT_NO_THROW(st = expression.Compile("18446744073709551616u64;", registry));
  ASSERT_FALSE(st.ok());
  st = expression.Compile("42;", registry);
  ASSERT_TRUE(st.ok()) << st.ToString();
  RetType result;
  ASSERT_TRUE(expression.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<int32_t>(result), 42);
}

TEST(ConstValueTest, Test1) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  ASSERT_TRUE(athena.Compile("r = 42;", func_registry).ok());
  RetType ret;
  ASSERT_TRUE(athena.Execute(nullptr, &ret).ok());
  EXPECT_EQ(std::get<int32_t>(ret), 42);
}

TEST(ConstValueTest, Test2) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  ASSERT_TRUE(athena.Compile("r = 42f64;", func_registry).ok());
  RetType ret;
  ASSERT_TRUE(athena.Execute(nullptr, &ret).ok());
  EXPECT_NEAR(std::get<double>(ret), 42., 1e-9);
}

TEST(ConstValueTest, Test3) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  ASSERT_TRUE(athena.Compile("r = [1, 2, 3];", func_registry).ok());
  RetType ret;
  ASSERT_TRUE(athena.Execute(nullptr, &ret).ok());
  std::vector<int32_t> expected{1, 2, 3};
  std::vector<int32_t> actual = std::get<std::vector<int32_t>>(ret);
  EXPECT_EQ(expected, actual);
}

TEST(ConstValueTest, Test4) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  ASSERT_TRUE(athena.Compile(R"(r = "abcde";)", func_registry).ok());
  RetType ret;
  ASSERT_TRUE(athena.Execute(nullptr, &ret).ok());
  EXPECT_EQ(std::get<std::string>(ret), "abcde");
}

TEST(ConstValueTest, QuotedStringsDecodeCppEscapes) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, R"dsl(StringLen("\n"))dsl", uint64_t{1}));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, R"("a\"b")", std::string("a\"b")));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, R"('a\'b')", std::string("a'b")));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, R"("\\\?\a\b\f\n\r\t\v")", std::string("\\?\a\b\f\n\r\t\v")));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, R"("\1012\x42Z\0C\377")", std::string("A2BZ\0C\377", 7)));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, R"("\u4E2D\U0001F600")", std::string(u8"\u4E2D\U0001F600")));
}

TEST(ConstValueTest, RawStringsPreserveBytesAndMatchDelimiters) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, R"dsl(StringLen(R"(\n)"))dsl", uint64_t{2}));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, R"dsl(R"()")dsl", std::string()));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, R"dsl(R"(C:\new\test\)")dsl", std::string(R"(C:\new\test\)")));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, R"dsl(R"tag(first)"
second)wrong"// \n))tag")dsl",
                                             std::string("first)\"\nsecond)wrong\"// \\n)")));
  ASSERT_NO_FATAL_FAILURE(
      CheckScalarLiteral(registry, R"dsl(R"0123456789abcdef(x)0123456789abcdef"+"y")dsl", std::string("xy")));
  ASSERT_NO_FATAL_FAILURE(CheckScalarLiteral(registry, R"dsl(["a\0b", R"(\n)"])dsl",
                                             std::vector<std::string>{std::string("a\0b", 3), "\\n"}));
}

TEST(ConstValueTest, InvalidStringLiteralEscapesAndDelimiters) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  ASSERT_NO_FATAL_FAILURE(CheckLiteralError(registry, R"("\q")", "unknown escape sequence"));
  ASSERT_NO_FATAL_FAILURE(CheckLiteralError(registry, R"("\x")", "hexadecimal escape requires at least one digit"));
  for (const char* literal : {R"("\x100")", R"("\400")", R"("\xffffffffffffffffffffffff")"}) {
    ASSERT_NO_FATAL_FAILURE(CheckLiteralError(registry, literal, "numeric escape is out of range for one byte"));
  }
  for (const char* literal : {R"("\u123")", R"("\uD800")", R"("\U00110000")", R"("\u004z")"}) {
    ASSERT_NO_FATAL_FAILURE(CheckLiteralError(registry, literal, "invalid Unicode escape"));
  }
  ASSERT_NO_FATAL_FAILURE(CheckLiteralError(registry, "\"a\nb\"", "unterminated string literal"));
  ASSERT_NO_FATAL_FAILURE(CheckLiteralError(registry, "R\"bad tag(body)bad tag\"", "invalid raw string delimiter"));
  ASSERT_NO_FATAL_FAILURE(
      CheckLiteralError(registry, "R\"0123456789abcdefg(x)0123456789abcdefg\"", "invalid raw string delimiter"));
  ASSERT_NO_FATAL_FAILURE(CheckLiteralError(registry, "R\"tag(body)wrong\"", "unterminated raw string literal"));
}

TEST(ConstValueTest, ListMergeOptimizeTest) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  std::string code = R"(
  a = [1, 2, 3];
  b = [1, 2, 3];
  c = ListAdd(a, b);
  d = ListAdd(b, a);
  e = ListAdd(c, d);
  )";
  ASSERT_TRUE(athena.Compile(code, func_registry).ok());
  RetType ret;
  ASSERT_TRUE(athena.Execute(nullptr, &ret).ok());
  std::vector<int32_t> expect{4, 8, 12};
  EXPECT_EQ(std::get<std::vector<std::int32_t>>(ret), expect);
}

TEST(StringAddTest, Test1) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  ASSERT_TRUE(
      athena
          .Compile(
              R"(r = "*&^$%^&$&^" + "abcdhdaskjdhsakj" + "asdhiuewhiucubwiochgbieuoasgfcuydskjgbcjhkszdgcsdjhakgcasjk";)",
              func_registry)
          .ok());
  RetType ret;
  ASSERT_TRUE(athena.Execute(nullptr, &ret).ok());
  EXPECT_EQ(std::get<std::string>(ret),
            "*&^$%^&$&^abcdhdaskjdhsakjasdhiuewhiucubwiochgbieuoasgfcuydskjgbcjhkszdgcsdjhakgcasjk");
}
