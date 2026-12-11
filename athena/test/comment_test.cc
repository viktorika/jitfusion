/*
 * @Author: victorika
 * @Date: 2026-05-09 14:39:08
 * @Last Modified by: victorika
 * @Last Modified time: 2026-12-11 11:15:48
 */
#include <athena.h>
#include <array>
#include "gtest/gtest.h"

using athena::AthenaExpression;
using athena::FunctionRegistry;
using athena::FunctionRegistryFactory;
using athena::RetType;

namespace {

std::unique_ptr<FunctionRegistry> MakeRegistry() {
  std::unique_ptr<FunctionRegistry> reg;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&reg).ok());
  return reg;
}

}  // namespace

TEST(CommentTest, LineCommentAtEol) {
  AthenaExpression athena;
  auto reg = MakeRegistry();
  ASSERT_TRUE(athena.Compile("r = 42; // this is a trailing comment\n", reg).ok());
  RetType ret;
  ASSERT_TRUE(athena.Execute(nullptr, &ret).ok());
  EXPECT_EQ(std::get<int32_t>(ret), 42);
}

TEST(CommentTest, LineCommentWholeLine) {
  AthenaExpression athena;
  auto reg = MakeRegistry();
  std::string code = R"(
    // top-level comment
    r = 1 + 2;
    // another comment after
  )";
  ASSERT_TRUE(athena.Compile(code, reg).ok());
  RetType ret;
  ASSERT_TRUE(athena.Execute(nullptr, &ret).ok());
  EXPECT_EQ(std::get<int32_t>(ret), 3);
}

TEST(CommentTest, BlockCommentInline) {
  AthenaExpression athena;
  auto reg = MakeRegistry();
  ASSERT_TRUE(athena.Compile("r = 1 /* mid */ + 2;", reg).ok());
  RetType ret;
  ASSERT_TRUE(athena.Execute(nullptr, &ret).ok());
  EXPECT_EQ(std::get<int32_t>(ret), 3);
}

TEST(CommentTest, BlockCommentMultiline) {
  AthenaExpression athena;
  auto reg = MakeRegistry();
  std::string code = R"(
    /* this is
       a multi line
       comment */
    r = 10 * 2;
  )";
  ASSERT_TRUE(athena.Compile(code, reg).ok());
  RetType ret;
  ASSERT_TRUE(athena.Execute(nullptr, &ret).ok());
  EXPECT_EQ(std::get<int32_t>(ret), 20);
}

TEST(CommentTest, BlockCommentWithStars) {
  AthenaExpression athena;
  auto reg = MakeRegistry();
  std::string code = R"(
    /***** banner *****/
    /* a / b * c ** d */
    r = 7;
  )";
  ASSERT_TRUE(athena.Compile(code, reg).ok());
  RetType ret;
  ASSERT_TRUE(athena.Execute(nullptr, &ret).ok());
  EXPECT_EQ(std::get<int32_t>(ret), 7);
}

TEST(CommentTest, CommentsPreserveFollowingTokenLocation) {
  AthenaExpression athena;
  auto reg = MakeRegistry();
  struct CodeLocationCase {
    const char* code;
    const char* location;
  };
  const std::array<CodeLocationCase, 9> cases = {
      CodeLocationCase{"/* abc */ @;", "line 1, column 11"},
      CodeLocationCase{"/* a\nb */ @;", "line 2, column 6"},
      CodeLocationCase{"/* a\nb */@;", "line 2, column 5"},
      CodeLocationCase{"r = 1; /* a\nb\nlong end */ @;", "line 3, column 13"},
      CodeLocationCase{"/* a\n*/ @;", "line 2, column 4"},
      CodeLocationCase{"/* a\nb */\n@;", "line 3, column 1"},
      CodeLocationCase{"// abc\n@;", "line 2, column 1"},
      CodeLocationCase{"/* a\nb */ /* c\nd */ @;", "line 3, column 6"},
      CodeLocationCase{"/* a\r\nb */ @;", "line 2, column 6"},
  };
  for (const auto& test : cases) {
    SCOPED_TRACE(test.code);
    const auto status = athena.Compile(test.code, reg);
    ASSERT_FALSE(status.ok());
    const std::string message = status.ToString();
    EXPECT_EQ(message.find("Parse Error:"), 0U) << message;
    EXPECT_NE(message.find("invalid character '@'"), std::string::npos) << message;
    EXPECT_NE(message.find(std::string(test.location) + '\n'), std::string::npos) << message;
  }
}

TEST(CommentTest, MultilineBlockCommentPreservesUndefinedVariableLocation) {
  AthenaExpression athena;
  auto reg = MakeRegistry();
  const auto status = athena.Compile("/* a\nb */ missing;", reg);
  ASSERT_FALSE(status.ok());
  const std::string message = status.ToString();
  EXPECT_NE(message.find("variable 'missing' is not defined"), std::string::npos) << message;
  EXPECT_NE(message.find("line 2, column 6\n"), std::string::npos) << message;
  EXPECT_NE(message.find("^^^^^^^"), std::string::npos) << message;
}

TEST(CommentTest, MultilineBlockCommentPreservesSyntaxErrorLocation) {
  AthenaExpression athena;
  auto reg = MakeRegistry();
  const auto status = athena.Compile("/* a\nb */ r = );", reg);
  ASSERT_FALSE(status.ok());
  const std::string message = status.ToString();
  EXPECT_NE(message.find("syntax error, unexpected )"), std::string::npos) << message;
  EXPECT_NE(message.find("line 2, column 10\n"), std::string::npos) << message;
}

TEST(CommentTest, LineCommentSwallowsBlockOpen) {
  AthenaExpression athena;
  auto reg = MakeRegistry();
  std::string code = R"(
    // this looks like /* but is just a line comment
    r = 5;
  )";
  ASSERT_TRUE(athena.Compile(code, reg).ok());
  RetType ret;
  ASSERT_TRUE(athena.Execute(nullptr, &ret).ok());
  EXPECT_EQ(std::get<int32_t>(ret), 5);
}

TEST(CommentTest, StringLiteralIsNotComment) {
  AthenaExpression athena;
  auto reg = MakeRegistry();
  ASSERT_TRUE(athena.Compile(R"(r = "a // not comment /* still */ b";)", reg).ok());
  RetType ret;
  ASSERT_TRUE(athena.Execute(nullptr, &ret).ok());
  EXPECT_EQ(std::get<std::string>(ret), "a // not comment /* still */ b");
}

TEST(CommentTest, StringLiteralsPreserveUnterminatedBlockCommentMarkers) {
  AthenaExpression athena;
  auto reg = MakeRegistry();
  struct CodeExpectationCase {
    const char* code;
    const char* expected;
  };
  std::array<CodeExpectationCase, 10> cases = {
      CodeExpectationCase{R"dsl(r = "/*";)dsl", "/*"},
      CodeExpectationCase{R"dsl(r = "a /* b";)dsl", "a /* b"},
      CodeExpectationCase{R"dsl(r = '/*';)dsl", "/*"},
      CodeExpectationCase{R"dsl(r = 'a /* b';)dsl", "a /* b"},
      CodeExpectationCase{R"dsl(r = "a \" /* b";)dsl", "a \" /* b"},
      CodeExpectationCase{R"dsl(r = R"(/*)";)dsl", "/*"},
      CodeExpectationCase{R"dsl(r = R"tag(a /* b)tag";)dsl", "a /* b"},
      CodeExpectationCase{R"dsl(r = R"(a
/* b)";)dsl",
                          "a\n/* b"},
      CodeExpectationCase{R"dsl(r = "/*"; // /*)dsl", "/*"},
      CodeExpectationCase{R"dsl(r = "/*"; /* closed */)dsl", "/*"},
  };
  for (const auto& test : cases) {
    SCOPED_TRACE(test.code);
    const auto status = athena.Compile(test.code, reg);
    ASSERT_TRUE(status.ok()) << status.ToString();
    RetType ret;
    ASSERT_TRUE(athena.Execute(nullptr, &ret).ok());
    const auto* value = std::get_if<std::string>(&ret);
    ASSERT_NE(value, nullptr);
    EXPECT_EQ(*value, test.expected);
  }
}

TEST(CommentTest, MixedCommentsBetweenStatements) {
  AthenaExpression athena;
  auto reg = MakeRegistry();
  std::string code = R"(
    a = 1;            // line
    /* block */ b = 2;
    c = a + b /* trailing */ ;
    r = c;
  )";
  ASSERT_TRUE(athena.Compile(code, reg).ok());
  RetType ret;
  ASSERT_TRUE(athena.Execute(nullptr, &ret).ok());
  EXPECT_EQ(std::get<int32_t>(ret), 3);
}

TEST(CommentTest, EmptyBlockComment) {
  AthenaExpression athena;
  auto reg = MakeRegistry();
  ASSERT_TRUE(athena.Compile("r = 1 /**/ + 2;", reg).ok());
  RetType ret;
  ASSERT_TRUE(athena.Execute(nullptr, &ret).ok());
  EXPECT_EQ(std::get<int32_t>(ret), 3);
}

TEST(CommentTest, OnlyCommentFails) {
  AthenaExpression athena;
  auto reg = MakeRegistry();
  std::string code = R"(
    // just a comment
    /* nothing else */
  )";
  EXPECT_FALSE(athena.Compile(code, reg).ok());
}

TEST(CommentTest, UnterminatedBlockCommentReportsOpeningLocation) {
  AthenaExpression athena;
  auto reg = MakeRegistry();
  struct CodeLocationCase {
    const char* code;
    const char* location;
  };
  std::array<CodeLocationCase, 7> cases = {
      CodeLocationCase{"/*", "line 1, column 1"},
      CodeLocationCase{"r = 42; /*", "line 1, column 9"},
      CodeLocationCase{"r = 1 /* unfinished", "line 1, column 7"},
      CodeLocationCase{"r = 42; /***", "line 1, column 9"},
      CodeLocationCase{"r = 42;\n  /* unfinished\ncomment", "line 2, column 3"},
      CodeLocationCase{"r = 42; /* ok */ /* unfinished", "line 1, column 18"},
      CodeLocationCase{"/* closed\ncomment */\nr = 42; /*", "line 3, column 9"},
  };
  for (const auto& test : cases) {
    SCOPED_TRACE(test.code);
    auto status = athena::Status::OK();
    ASSERT_NO_THROW(status = athena.Compile(test.code, reg));
    ASSERT_FALSE(status.ok());
    const std::string message = status.ToString();
    EXPECT_EQ(message.find("Parse Error:"), 0U) << message;
    EXPECT_NE(message.find("unterminated block comment"), std::string::npos) << message;
    EXPECT_NE(message.find(test.location), std::string::npos) << message;
    EXPECT_NE(message.find("^^"), std::string::npos) << message;
  }

  ASSERT_TRUE(athena.Compile("r = 42; /* closed */", reg).ok());
  RetType ret;
  ASSERT_TRUE(athena.Execute(nullptr, &ret).ok());
  EXPECT_EQ(std::get<int32_t>(ret), 42);
}

TEST(CommentTest, PipelineRejectsUnterminatedBlockComment) {
  athena::AthenaPipeline pipeline;
  auto reg = MakeRegistry();
  auto status = athena::Status::OK();
  ASSERT_NO_THROW(status = pipeline.Compile({"r = 42;\n/* unfinished"}, reg));
  ASSERT_FALSE(status.ok());
  const std::string message = status.ToString();
  EXPECT_EQ(message.find("Parse Error:"), 0U) << message;
  EXPECT_NE(message.find("unterminated block comment"), std::string::npos) << message;
  EXPECT_NE(message.find("line 2, column 1"), std::string::npos) << message;
  EXPECT_NE(message.find("^^"), std::string::npos) << message;
}
