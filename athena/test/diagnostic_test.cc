/*
 * @Author: victorika
 * @Date: 2026-04-21 10:45:00
 * @Last Modified by: victorika
 * @Last Modified time: 2026-04-21 10:45:00
 */
#include "diagnostic.h"
#include "athena.h"
#include "function_registry.h"
#include "gtest/gtest.h"

using athena::AthenaExpression;
using athena::AthenaPipeline;
using jitfusion::Diagnostic;
using jitfusion::FunctionRegistry;
using jitfusion::FunctionRegistryFactory;
using jitfusion::SourceLocation;

namespace {

std::unique_ptr<FunctionRegistry> MakeRegistry() {
  std::unique_ptr<FunctionRegistry> reg;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&reg).ok());
  return reg;
}

}  // namespace

TEST(DiagnosticTest, RenderWithValidLocation) {
  std::string source = R"(a = 1;
b = a + "hi";
c = b;
)";
  SourceLocation loc{source, 2, 5, 2, 13};
  Diagnostic diag(Diagnostic::Level::kError, "binary operator type mismatch", loc);
  diag.WithNote("left: i32").WithNote("right: string").WithHint("cast one side explicitly");
  std::string rendered = diag.Render();

  EXPECT_NE(rendered.find("error: binary operator type mismatch"), std::string::npos);
  EXPECT_NE(rendered.find("line 2, column 5"), std::string::npos);
  EXPECT_NE(rendered.find("b = a + \"hi\";"), std::string::npos);  // the offending source line
  EXPECT_NE(rendered.find('^'), std::string::npos);                // a caret underline is drawn
  EXPECT_NE(rendered.find("note: left: i32"), std::string::npos);
  EXPECT_NE(rendered.find("note: right: string"), std::string::npos);
  EXPECT_NE(rendered.find("hint: cast one side explicitly"), std::string::npos);
}

TEST(DiagnosticTest, RenderWithoutLocationFallsBack) {
  Diagnostic diag(Diagnostic::Level::kError, "something went wrong", SourceLocation{});
  diag.WithNote("context info");
  std::string rendered = diag.Render();

  EXPECT_NE(rendered.find("error: something went wrong"), std::string::npos);
  EXPECT_NE(rendered.find("note: context info"), std::string::npos);
  EXPECT_EQ(rendered.find("-->"), std::string::npos);
}

TEST(DiagnosticTest, RenderWithEmptySourceFallsBack) {
  Diagnostic diag(Diagnostic::Level::kError, "boom", SourceLocation{{}, 1, 1, 1, 2});
  std::string rendered = diag.Render();
  EXPECT_NE(rendered.find("error: boom"), std::string::npos);
  EXPECT_EQ(rendered.find("-->"), std::string::npos);
}

TEST(DiagnosticTest, UndefinedVariableProducesSourceContext) {
  AthenaExpression athena;
  auto reg = MakeRegistry();
  std::string code = "r = a + 1;";  // 'a' is undefined
  auto st = athena.Compile(code, reg);
  ASSERT_FALSE(st.ok());
  const std::string msg = st.ToString();
  EXPECT_NE(msg.find("variable 'a' is not defined"), std::string::npos) << msg;
  EXPECT_NE(msg.find("line 1"), std::string::npos) << msg;
  EXPECT_NE(msg.find("r = a + 1;"), std::string::npos) << msg;
}

TEST(DiagnosticTest, UndefinedVariableOnLaterLineProducesSourceContext) {
  AthenaExpression athena;
  auto reg = MakeRegistry();
  const std::string code = "a = 1;\nb = missing;\nb;";
  auto st = athena.Compile(code, reg);
  ASSERT_FALSE(st.ok());
  const std::string msg = st.ToString();
  EXPECT_NE(msg.find("variable 'missing' is not defined"), std::string::npos) << msg;
  EXPECT_NE(msg.find("line 2, column 5"), std::string::npos) << msg;
  EXPECT_NE(msg.find("b = missing;"), std::string::npos) << msg;
  EXPECT_NE(msg.find("^^^^^^^"), std::string::npos) << msg;
}

TEST(DiagnosticTest, SyntaxErrorProducesSourceContext) {
  AthenaExpression athena;
  auto reg = MakeRegistry();
  const std::string code = "a = 1;\nb = );";
  auto st = athena.Compile(code, reg);
  ASSERT_FALSE(st.ok());
  const std::string msg = st.ToString();
  EXPECT_NE(msg.find("syntax error, unexpected"), std::string::npos) << msg;
  EXPECT_NE(msg.find("line 2, column 5"), std::string::npos) << msg;
  EXPECT_NE(msg.find("b = );"), std::string::npos) << msg;
  EXPECT_NE(msg.find('^'), std::string::npos) << msg;
  EXPECT_EQ(msg.find(code), std::string::npos) << msg;
  EXPECT_EQ(msg.find("a = 1;"), std::string::npos) << msg;
}

TEST(DiagnosticTest, PipelineSyntaxErrorProducesSourceContextWithoutFilename) {
  AthenaPipeline athena;
  auto reg = MakeRegistry();
  const std::string code = "b = 2;\nc = );";
  auto st = athena.Compile({"a = 1;", code}, reg);
  ASSERT_FALSE(st.ok());
  const std::string msg = st.ToString();
  EXPECT_NE(msg.find("syntax error, unexpected"), std::string::npos) << msg;
  EXPECT_NE(msg.find("line 2, column 5"), std::string::npos) << msg;
  EXPECT_NE(msg.find("c = );"), std::string::npos) << msg;
  EXPECT_NE(msg.find('^'), std::string::npos) << msg;
  EXPECT_EQ(msg.find(code), std::string::npos) << msg;
  EXPECT_EQ(msg.find("a = 1;"), std::string::npos) << msg;
}

TEST(DiagnosticTest, InvalidCharacterProducesSourceContextWithoutEcho) {
  AthenaExpression athena;
  auto reg = MakeRegistry();
  const std::string code = "a = 1;\n1 + 2 @;";
  auto st = jitfusion::Status::OK();
  ::testing::internal::CaptureStdout();
  EXPECT_NO_THROW(st = athena.Compile(code, reg));
  const std::string output = ::testing::internal::GetCapturedStdout();
  EXPECT_TRUE(output.empty()) << output;
  ASSERT_FALSE(st.ok());
  const std::string msg = st.ToString();
  EXPECT_NE(msg.find("invalid character '@'"), std::string::npos) << msg;
  EXPECT_NE(msg.find("line 2, column 7"), std::string::npos) << msg;
  EXPECT_NE(msg.find("1 + 2 @;"), std::string::npos) << msg;
  EXPECT_NE(msg.find('^'), std::string::npos) << msg;
}

TEST(DiagnosticTest, LeadingUnderscoreIsRejectedInsteadOfDiscarded) {
  AthenaExpression athena;
  auto reg = MakeRegistry();
  auto st = athena.Compile("x = 3;\n_x;", reg);
  ASSERT_FALSE(st.ok());
  const std::string msg = st.ToString();
  EXPECT_NE(msg.find("invalid character '_'"), std::string::npos) << msg;
  EXPECT_NE(msg.find("line 2, column 1"), std::string::npos) << msg;
}

TEST(DiagnosticTest, EmbeddedNulIsRejectedInsteadOfTruncatingSource) {
  AthenaExpression athena;
  auto reg = MakeRegistry();
  const std::string code("1;\0@;", 5);
  auto st = athena.Compile(code, reg);
  ASSERT_FALSE(st.ok());
  const std::string msg = st.ToString();
  EXPECT_NE(msg.find("invalid character (byte 0x00)"), std::string::npos) << msg;
  EXPECT_NE(msg.find("line 1, column 3"), std::string::npos) << msg;
}

TEST(DiagnosticTest, UnderscoresAndSpecialCharactersInAllowedContextsRemainValid) {
  AthenaExpression athena;
  auto reg = MakeRegistry();
  auto st = athena.Compile("x_y = \"@ _\"; /* @_ */\nx_y; // @_", reg);
  ASSERT_TRUE(st.ok()) << st.ToString();
  jitfusion::RetType result;
  ASSERT_TRUE(athena.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<std::string>(result), "@ _");
}

TEST(DiagnosticTest, InvalidEscapeAfterMultilineRawString) {
  AthenaExpression athena;
  auto reg = MakeRegistry();
  const std::string code = R"dsl(R"(a
b)" + "c\q";)dsl";
  const auto st = athena.Compile(code, reg);
  ASSERT_FALSE(st.ok());
  const std::string msg = st.ToString();
  EXPECT_NE(msg.find("unknown escape sequence '\\q'"), std::string::npos) << msg;
  EXPECT_NE(msg.find("line 2, column 9"), std::string::npos) << msg;
}

TEST(DiagnosticTest, IntegerLiteralOverflowProducesSourceContext) {
  AthenaExpression athena;
  auto reg = MakeRegistry();
  const std::string code = "a = 1;\nb = 300u8;";
  auto st = athena.Compile(code, reg);
  ASSERT_FALSE(st.ok());
  const std::string msg = st.ToString();
  EXPECT_NE(msg.find("out of range for u8"), std::string::npos) << msg;
  EXPECT_NE(msg.find("line 2, column 5"), std::string::npos) << msg;
  EXPECT_NE(msg.find("b = 300u8;"), std::string::npos) << msg;
  EXPECT_NE(msg.find("^^^^^"), std::string::npos) << msg;
}

TEST(DiagnosticTest, ListElementTypeMismatchPointsToElement) {
  AthenaExpression athena;
  auto reg = MakeRegistry();
  const std::string code = "a = 1;\nb = [-1i8, 2i8];";
  const auto st = athena.Compile(code, reg);
  ASSERT_FALSE(st.ok());
  const std::string msg = st.ToString();
  EXPECT_NE(msg.find("list elements must have the same type"), std::string::npos) << msg;
  EXPECT_NE(msg.find("line 2, column 12"), std::string::npos) << msg;
  EXPECT_NE(msg.find("b = [-1i8, 2i8];"), std::string::npos) << msg;
  EXPECT_NE(msg.find("^^^"), std::string::npos) << msg;
}

TEST(DiagnosticTest, ScientificNotationOverflowProducesSourceContext) {
  AthenaExpression athena;
  auto reg = MakeRegistry();
  const std::string code = "a = 1;\nb = -1e309;";
  const auto st = athena.Compile(code, reg);
  ASSERT_FALSE(st.ok());
  const std::string msg = st.ToString();
  EXPECT_NE(msg.find("out of range for f64"), std::string::npos) << msg;
  EXPECT_NE(msg.find("line 2, column 6"), std::string::npos) << msg;
  EXPECT_NE(msg.find("b = -1e309;"), std::string::npos) << msg;
  EXPECT_NE(msg.find("^^^^^"), std::string::npos) << msg;
}

TEST(DiagnosticTest, PipelineReportsLexicalErrors) {
  AthenaPipeline athena;
  auto reg = MakeRegistry();
  auto st = jitfusion::Status::OK();
  ASSERT_NO_THROW(st = athena.Compile({"a = 1;", "b = 18446744073709551616u64;"}, reg));
  ASSERT_FALSE(st.ok());
  EXPECT_NE(st.ToString().find("out of range for u64"), std::string::npos) << st.ToString();
  st = athena.Compile({"a = 1;", "b = 2 @;"}, reg);
  ASSERT_FALSE(st.ok());
  EXPECT_NE(st.ToString().find("invalid character '@'"), std::string::npos) << st.ToString();
}

TEST(DiagnosticTest, IfBranchTypeMismatchProducesSourceContext) {
  AthenaExpression athena;
  auto reg = MakeRegistry();
  std::string code = "r = if(1, 2, \"hi\");";
  auto st = athena.Compile(code, reg);
  ASSERT_FALSE(st.ok());
  const std::string msg = st.ToString();
  EXPECT_NE(msg.find("if branches have incompatible types"), std::string::npos) << msg;
  EXPECT_NE(msg.find("i32"), std::string::npos) << msg;
  EXPECT_NE(msg.find("string"), std::string::npos) << msg;
  EXPECT_NE(msg.find("line 1"), std::string::npos) << msg;
}

TEST(DiagnosticTest, DivByZeroProducesSourceContext) {
  AthenaExpression athena;
  auto reg = MakeRegistry();
  std::string code = "r = 10 / 0;";
  auto st = athena.Compile(code, reg);
  ASSERT_FALSE(st.ok());
  const std::string msg = st.ToString();
  EXPECT_NE(msg.find("division or modulo by constant zero"), std::string::npos) << msg;
}

TEST(DiagnosticTest, IntegerRemainderByZeroStillRejected) {
  AthenaExpression athena;
  auto reg = MakeRegistry();
  auto st = athena.Compile("r = 10u16 % 0u8;", reg);
  ASSERT_FALSE(st.ok());
  EXPECT_NE(st.ToString().find("division or modulo by constant zero"), std::string::npos) << st.ToString();
}

TEST(DiagnosticTest, LogicalOpOnStringsProducesSourceContext) {
  AthenaExpression athena;
  auto reg = MakeRegistry();
  std::string code = R"(r = "hi" and "world";)";
  auto st = athena.Compile(code, reg);
  ASSERT_FALSE(st.ok());
  const std::string msg = st.ToString();
  EXPECT_NE(msg.find("logical operator requires numeric operands"), std::string::npos) << msg;
  EXPECT_NE(msg.find("string"), std::string::npos) << msg;
  EXPECT_NE(msg.find("line 1"), std::string::npos) << msg;
  EXPECT_NE(msg.find(R"(r = "hi" and "world";)"), std::string::npos) << msg;
}

TEST(DiagnosticTest, BitwiseNotOnFloatProducesSourceContext) {
  AthenaExpression athena;
  auto reg = MakeRegistry();
  std::string code = "r = ~1.5f32;";
  auto st = athena.Compile(code, reg);
  ASSERT_FALSE(st.ok());
  const std::string msg = st.ToString();
  EXPECT_NE(msg.find("bitwise-not requires an integer operand"), std::string::npos) << msg;
  EXPECT_NE(msg.find("f32"), std::string::npos) << msg;
  EXPECT_NE(msg.find("line 1"), std::string::npos) << msg;
  EXPECT_NE(msg.find("r = ~1.5f32;"), std::string::npos) << msg;
}

TEST(DiagnosticTest, UnaryMinusOnStringProducesSourceContext) {
  AthenaExpression athena;
  auto reg = MakeRegistry();
  std::string code = R"(r = -"hi";)";
  auto st = athena.Compile(code, reg);
  ASSERT_FALSE(st.ok());
  const std::string msg = st.ToString();
  EXPECT_NE(msg.find("unary operator requires a numeric operand"), std::string::npos) << msg;
  EXPECT_NE(msg.find("string"), std::string::npos) << msg;
  EXPECT_NE(msg.find("line 1"), std::string::npos) << msg;
}

TEST(DiagnosticTest, IfWrongArityProducesSourceContext) {
  AthenaExpression athena;
  auto reg = MakeRegistry();
  for (const auto* code : {"r = if();", "r = if(1);", "r = if(1, 2);", "r = if(1, 2, 3, 4);"}) {
    SCOPED_TRACE(code);
    const auto st = athena.Compile(code, reg);
    ASSERT_FALSE(st.ok());
    const std::string msg = st.ToString();
    EXPECT_NE(msg.find("syntax error"), std::string::npos) << msg;
    EXPECT_NE(msg.find("line 1"), std::string::npos) << msg;
    EXPECT_NE(msg.find(code), std::string::npos) << msg;
  }
}

TEST(DiagnosticTest, IfConditionNotNumericProducesSourceContext) {
  AthenaExpression athena;
  auto reg = MakeRegistry();
  std::string code = R"(r = if("hi", 1, 2);)";
  auto st = athena.Compile(code, reg);
  ASSERT_FALSE(st.ok());
  const std::string msg = st.ToString();
  EXPECT_NE(msg.find("if condition must be a numeric type"), std::string::npos) << msg;
  EXPECT_NE(msg.find("string"), std::string::npos) << msg;
  EXPECT_NE(msg.find("line 1"), std::string::npos) << msg;
  EXPECT_NE(msg.find(R"(r = if("hi", 1, 2);)"), std::string::npos) << msg;
}

TEST(DiagnosticTest, UnknownFunctionProducesSourceContext) {
  AthenaExpression athena;
  auto reg = MakeRegistry();
  std::string code = "r = definitely_not_a_function(1);";
  auto st = athena.Compile(code, reg);
  ASSERT_FALSE(st.ok());
  const std::string msg = st.ToString();
  EXPECT_NE(msg.find("definitely_not_a_function"), std::string::npos) << msg;
  EXPECT_NE(msg.find("line 1"), std::string::npos) << msg;
  EXPECT_NE(msg.find("r = definitely_not_a_function(1);"), std::string::npos) << msg;
}

TEST(DiagnosticTest, RelationalStringVsNumericProducesSourceContext) {
  AthenaExpression athena;
  auto reg = MakeRegistry();
  std::string code = R"(r = "hi" < 3;)";
  auto st = athena.Compile(code, reg);
  ASSERT_FALSE(st.ok());
  const std::string msg = st.ToString();
  EXPECT_NE(msg.find("relational operator"), std::string::npos) << msg;
  EXPECT_NE(msg.find("string"), std::string::npos) << msg;
  EXPECT_NE(msg.find("line 1"), std::string::npos) << msg;
  EXPECT_NE(msg.find(R"(r = "hi" < 3;)"), std::string::npos) << msg;
}

TEST(DiagnosticTest, RelationalStringVsListProducesSourceContext) {
  AthenaExpression athena;
  auto reg = MakeRegistry();
  std::string code = R"(r = "hi" < [1, 2, 3];)";
  auto st = athena.Compile(code, reg);
  ASSERT_FALSE(st.ok());
  const std::string msg = st.ToString();
  EXPECT_NE(msg.find("relational operator"), std::string::npos) << msg;
  EXPECT_NE(msg.find("line 1"), std::string::npos) << msg;
}

TEST(DiagnosticTest, ArithmeticStringSubProducesSourceContext) {
  AthenaExpression athena;
  auto reg = MakeRegistry();
  std::string code = R"(r = "hi" - "ho";)";
  auto st = athena.Compile(code, reg);
  ASSERT_FALSE(st.ok());
  const std::string msg = st.ToString();
  EXPECT_NE(msg.find("arithmetic operator"), std::string::npos) << msg;
  EXPECT_NE(msg.find("requires numeric operands"), std::string::npos) << msg;
  EXPECT_NE(msg.find("string"), std::string::npos) << msg;
  EXPECT_NE(msg.find("line 1"), std::string::npos) << msg;
}

TEST(DiagnosticTest, ArithmeticStringMulProducesSourceContext) {
  AthenaExpression athena;
  auto reg = MakeRegistry();
  std::string code = R"(r = "hi" * 3;)";
  auto st = athena.Compile(code, reg);
  ASSERT_FALSE(st.ok());
  const std::string msg = st.ToString();
  EXPECT_NE(msg.find("arithmetic operator"), std::string::npos) << msg;
  EXPECT_NE(msg.find("requires numeric operands"), std::string::npos) << msg;
  EXPECT_NE(msg.find("line 1"), std::string::npos) << msg;
}

TEST(DiagnosticTest, BitwiseOnFloatProducesSourceContext) {
  AthenaExpression athena;
  auto reg = MakeRegistry();
  std::string code = "r = 1 & 1.0f32;";
  auto st = athena.Compile(code, reg);
  ASSERT_FALSE(st.ok());
  const std::string msg = st.ToString();
  EXPECT_NE(msg.find("bitwise operator"), std::string::npos) << msg;
  EXPECT_NE(msg.find("requires integer operands"), std::string::npos) << msg;
  EXPECT_NE(msg.find("f32"), std::string::npos) << msg;
  EXPECT_NE(msg.find("line 1"), std::string::npos) << msg;
}

TEST(DiagnosticTest, AddListMismatchProducesSourceContext) {
  AthenaExpression athena;
  auto reg = MakeRegistry();
  std::string code = "r = [1, 2] + [1.0f32, 2.0f32];";
  auto st = athena.Compile(code, reg);
  ASSERT_FALSE(st.ok());
  const std::string msg = st.ToString();
  EXPECT_NE(msg.find("operator '+'"), std::string::npos) << msg;
  EXPECT_NE(msg.find("line 1"), std::string::npos) << msg;
}

TEST(DiagnosticTest, AddListAndScalarProducesSourceContext) {
  AthenaExpression athena;
  auto reg = MakeRegistry();
  std::string code = "r = [1, 2] + 3;";
  auto st = athena.Compile(code, reg);
  ASSERT_FALSE(st.ok());
  const std::string msg = st.ToString();
  EXPECT_NE(msg.find("operator '+'"), std::string::npos) << msg;
  EXPECT_NE(msg.find("line 1"), std::string::npos) << msg;
}

TEST(DiagnosticTest, DemoRenderedOutput) {
  auto reg = MakeRegistry();
  {
    AthenaExpression athena;
    std::string code = R"(a = 10;
b = a + 1;
c = d + 5;
)";
    auto st = athena.Compile(code, reg);
    ASSERT_FALSE(st.ok());
    GTEST_LOG_(INFO) << "\n--- undefined variable ---\n" << st.ToString();
    EXPECT_NE(st.ToString().find("variable 'd' is not defined"), std::string::npos);
    EXPECT_NE(st.ToString().find("line 3"), std::string::npos);
  }
  {
    AthenaExpression athena;
    auto st = athena.Compile("r = if(1, 2, \"hi\");", reg);
    ASSERT_FALSE(st.ok());
    GTEST_LOG_(INFO) << "\n--- if branches mismatch ---\n" << st.ToString();
  }
  {
    AthenaExpression athena;
    auto st = athena.Compile("r = 10 / 0;", reg);
    ASSERT_FALSE(st.ok());
    GTEST_LOG_(INFO) << "\n--- div by zero ---\n" << st.ToString();
  }
  {
    AthenaExpression athena;
    auto st = athena.Compile(R"(r = "hi" and "world";)", reg);
    ASSERT_FALSE(st.ok());
    GTEST_LOG_(INFO) << "\n--- logical op on strings ---\n" << st.ToString();
  }
}

TEST(DiagnosticTest, PipelineUndefinedVariableProducesSourceContext) {
  AthenaPipeline athena;
  auto reg = MakeRegistry();
  std::string code = R"(a = 10;
b = a + 1;
c = d + 5;
)";
  std::vector<std::string> codes = {code};
  auto st = athena.Compile(codes, reg);
  ASSERT_FALSE(st.ok());
  const std::string msg = st.ToString();
  EXPECT_NE(msg.find("variable 'd' is not defined"), std::string::npos) << msg;
  // 'd' is on line 3, starting at column 5 (after "c = " which is 4 chars).
  EXPECT_NE(msg.find("line 3"), std::string::npos) << msg;
  EXPECT_NE(msg.find("column 5"), std::string::npos) << msg;
  EXPECT_NE(msg.find("c = d + 5;"), std::string::npos) << msg;
}

TEST(DiagnosticTest, MultiPipelineErrorAnchorsToOwningPipeline) {
  AthenaPipeline athena;
  auto reg = MakeRegistry();
  std::string ok_code = R"(x = 1;
y = x + 2;
)";
  std::string bad_code = R"(p = 100;
q = p + zzz;
)";
  std::vector<std::string> codes = {ok_code, bad_code};
  auto st = athena.Compile(codes, reg);
  ASSERT_FALSE(st.ok());
  const std::string msg = st.ToString();

  EXPECT_NE(msg.find("variable 'zzz' is not defined"), std::string::npos) << msg;
  EXPECT_NE(msg.find("line 2"), std::string::npos) << msg;
  EXPECT_NE(msg.find("column 9"), std::string::npos) << msg;
  EXPECT_NE(msg.find("q = p + zzz;"), std::string::npos) << msg;
  EXPECT_EQ(msg.find("y = x + 2;"), std::string::npos)
      << "pipeline #1 source should not be rendered for an error in pipeline #2: " << msg;
}

TEST(DiagnosticTest, MultiPipelineCompileAndExecuteHappyPath) {
  AthenaPipeline athena;
  auto reg = MakeRegistry();
  {
    jitfusion::FunctionSignature sign("load", {jitfusion::ValueType::kPtr, jitfusion::ValueType::kI32},
                                      jitfusion::ValueType::kF32);
    ASSERT_TRUE(reg->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(+[](void* arg, int32_t i) -> float {
                                             return static_cast<float*>(arg)[i];
                                           }))
                    .ok());
  }
  {
    jitfusion::FunctionSignature sign(
        "store", {jitfusion::ValueType::kPtr, jitfusion::ValueType::kI32, jitfusion::ValueType::kF32},
        jitfusion::ValueType::kVoid);
    ASSERT_TRUE(reg->RegisterStoreCFunc(sign, reinterpret_cast<void*>(+[](void* out, int32_t i, float v) {
                                          static_cast<float*>(out)[i] = v;
                                        }),
                                        1)
                    .ok());
  }

  std::string code1 = R"(
  a = load(entry_arg, 0);
  b = a + 1.0f32;
  store(output, 0, b);
  )";
  std::string code2 = R"(
  x = load(entry_arg, 1);
  y = x * 2.0f32;
  store(output, 1, y);
  )";
  std::vector<std::string> codes = {code1, code2};
  auto st = athena.Compile(codes, reg);
  ASSERT_TRUE(st.ok()) << st.ToString();

  std::vector<float> input = {10.0F, 3.0F};
  std::vector<float> output = {0.0F, 0.0F};
  ASSERT_TRUE(athena.Execute(input.data(), output.data()).ok());
  EXPECT_FLOAT_EQ(output[0], 11.0F);
  EXPECT_FLOAT_EQ(output[1], 6.0F);
}

TEST(DiagnosticTest, SwitchEvenArityProducesSourceContext) {
  AthenaExpression athena;
  auto reg = MakeRegistry();
  // switch requires (cond, then, ..., default) -> odd arg count; this has 4.
  std::string code = "r = switch(1, 2, 3, 4);";
  auto st = athena.Compile(code, reg);
  ASSERT_FALSE(st.ok());
  const std::string msg = st.ToString();
  EXPECT_NE(msg.find("switch expects an odd number of arguments"), std::string::npos) << msg;
  EXPECT_NE(msg.find("line 1"), std::string::npos) << msg;
  EXPECT_NE(msg.find("r = switch(1, 2, 3, 4);"), std::string::npos) << msg;
}

TEST(DiagnosticTest, SwitchConditionNotNumericProducesSourceContext) {
  AthenaExpression athena;
  auto reg = MakeRegistry();
  std::string code = R"(r = switch("hi", 1, 2);)";
  auto st = athena.Compile(code, reg);
  ASSERT_FALSE(st.ok());
  const std::string msg = st.ToString();
  EXPECT_NE(msg.find("switch condition must be a numeric type"), std::string::npos) << msg;
  EXPECT_NE(msg.find("string"), std::string::npos) << msg;
  EXPECT_NE(msg.find("line 1"), std::string::npos) << msg;
  EXPECT_NE(msg.find(R"(r = switch("hi", 1, 2);)"), std::string::npos) << msg;
}

TEST(DiagnosticTest, SwitchIncompatibleBranchTypesProducesSourceContext) {
  AthenaExpression athena;
  auto reg = MakeRegistry();
  std::string code = "r = switch(1, \"hi\",\n  2);";
  auto st = athena.Compile(code, reg);
  ASSERT_FALSE(st.ok());
  const std::string msg = st.ToString();
  EXPECT_NE(msg.find("switch branches have incompatible types: string vs i32"), std::string::npos) << msg;
  EXPECT_NE(msg.find("line 2, column 3"), std::string::npos) << msg;
}

namespace {
std::unique_ptr<FunctionRegistry> MakeRegistryWithLoadStore() {
  auto reg = MakeRegistry();
  {
    jitfusion::FunctionSignature sign("load", {jitfusion::ValueType::kPtr, jitfusion::ValueType::kI32},
                                      jitfusion::ValueType::kF32);
    EXPECT_TRUE(reg->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(+[](void* arg, int32_t i) -> float {
                                             return static_cast<float*>(arg)[i];
                                           }))
                    .ok());
  }
  {
    jitfusion::FunctionSignature sign(
        "store", {jitfusion::ValueType::kPtr, jitfusion::ValueType::kI32, jitfusion::ValueType::kF32},
        jitfusion::ValueType::kVoid);
    EXPECT_TRUE(reg->RegisterStoreCFunc(sign, reinterpret_cast<void*>(+[](void* out, int32_t i, float v) {
                                          static_cast<float*>(out)[i] = v;
                                        }),
                                        1)
                    .ok());
  }
  return reg;
}
}  // namespace

TEST(DiagnosticTest, IfBlockConditionNotNumericProducesSourceContext) {
  AthenaPipeline athena;
  auto reg = MakeRegistryWithLoadStore();
  std::string code = R"(r = 0.0f32;
if "hello" {
  r = 1.0f32;
}
store(output, 0, r);
)";
  std::vector<std::string> codes = {code};
  auto st = athena.Compile(codes, reg);
  ASSERT_FALSE(st.ok());
  const std::string msg = st.ToString();
  EXPECT_NE(msg.find("if block condition must be a numeric type"), std::string::npos) << msg;
  EXPECT_NE(msg.find("string"), std::string::npos) << msg;
  EXPECT_NE(msg.find("line 2"), std::string::npos) << msg;
  EXPECT_NE(msg.find(R"(if "hello" {)"), std::string::npos) << msg;
}

TEST(DiagnosticTest, IfBlockVariableTypeMismatchProducesSourceContext) {
  AthenaPipeline athena;
  auto reg = MakeRegistryWithLoadStore();
  std::string code = R"(r = 0.0f32;
if r > 0.0f32 {
  r = 42;
}
store(output, 0, r);
)";
  std::vector<std::string> codes = {code};
  auto st = athena.Compile(codes, reg);
  ASSERT_FALSE(st.ok());
  const std::string msg = st.ToString();
  EXPECT_NE(msg.find("variable 'r'"), std::string::npos) << msg;
  EXPECT_NE(msg.find("cannot assign"), std::string::npos) << msg;
}
