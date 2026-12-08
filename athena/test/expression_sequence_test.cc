/*
 * @Author: victorika
 * @Date: 2026-12-08 11:43:49
 * @Last Modified by: victorika
 * @Last Modified time: 2026-12-08 12:44:49
 */
#include <cmath>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>
#include "ast_builder.h"
#include "athena.h"
#include "gtest/gtest.h"

namespace {

class ExpressionSequenceTest : public ::testing::Test {
 public:
  void SetUp() override {
    ASSERT_TRUE(athena::FunctionRegistryFactory::CreateFunctionRegistry(&registry_).ok());
    athena::FunctionSignature sign("load", {athena::ValueType::kPtr}, athena::ValueType::kF64);
    ASSERT_TRUE(registry_
                    ->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(+[](void* input) -> double {
                                              return *static_cast<double*>(input);
                                            }))
                    .ok());
  }

  std::unique_ptr<athena::FunctionRegistry> registry_;
};

std::string MakeDoublingChain(int depth) {
  std::string code = "a0 = load(entry_arg);\n";
  for (int i = 1; i <= depth; ++i) {
    const std::string previous = "a" + std::to_string(i - 1);
    code += "a" + std::to_string(i) + " = " + previous + " + ";
    code += previous + ";\n";
  }
  return code + "a" + std::to_string(depth) + ";";
}

TEST_F(ExpressionSequenceTest, ReturnsFinalAssignmentValue) {
  athena::AthenaExpression expression;
  auto status = expression.Compile("a = load(entry_arg); b = a + 1.0;", registry_);
  ASSERT_TRUE(status.ok()) << status.ToString();
  double input = 10.0;
  athena::RetType result;
  ASSERT_TRUE(expression.Execute(&input, &result).ok());
  EXPECT_DOUBLE_EQ(std::get<double>(result), 11.0);
}

TEST_F(ExpressionSequenceTest, ReassignmentDoesNotChangePreviouslyBoundValue) {
  athena::AthenaExpression expression;
  double input = 10.0;
  for (const char* last : {"b", "a"}) {
    SCOPED_TRACE(last);
    auto status = expression.Compile(std::string("a = load(entry_arg); b = a; a = a + 1.0; ") + last + ";", registry_);
    ASSERT_TRUE(status.ok()) << status.ToString();
    athena::RetType result;
    ASSERT_TRUE(expression.Execute(&input, &result).ok());
    EXPECT_DOUBLE_EQ(std::get<double>(result), std::string(last) == "b" ? 10.0 : 11.0);
  }
}

TEST_F(ExpressionSequenceTest, StringAndListReferencesReturnOwnedValues) {
  athena::AthenaExpression expression;
  auto status = expression.Compile("a = \"hello\"; b = a; b;", registry_);
  ASSERT_TRUE(status.ok()) << status.ToString();
  athena::RetType result;
  ASSERT_TRUE(expression.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<std::string>(result), "hello");

  status = expression.Compile("a = [1, 2]; b = ListAdd(a, a); b;", registry_);
  ASSERT_TRUE(status.ok()) << status.ToString();
  athena::ExecContext context(4096);
  ASSERT_TRUE(expression.Execute(context, nullptr, &result).ok());
  EXPECT_EQ(std::get<std::vector<int32_t>>(result), (std::vector<int32_t>{2, 4}));
}

TEST_F(ExpressionSequenceTest, ValidatesAllStatementsAndBindings) {
  struct TestCase {
    const char* code;
    const char* error;
  };
  for (const auto& test_case : {
           TestCase{"let a = 1;\na = 2;\n7;", "cannot reassign const variable 'a'"},
           TestCase{"a = 1;\nlet a = 2;\n7;", "cannot redeclare variable 'a' with let"},
           TestCase{"a = 1;\na = \"text\";\n7;", "cannot assign string to variable 'a' of type i32"},
           TestCase{"a = 1;\nunused = MissingFunction();\n7;", "MissingFunction()"},
       }) {
    SCOPED_TRACE(test_case.code);
    athena::AthenaExpression expression;
    auto status = expression.Compile(test_case.code, registry_);
    ASSERT_FALSE(status.ok());
    EXPECT_NE(status.ToString().find(test_case.error), std::string::npos) << status.ToString();
    EXPECT_NE(status.ToString().find("line 2"), std::string::npos) << status.ToString();
  }
}

TEST_F(ExpressionSequenceTest, AssignmentIsEvaluatedBeforeConditionalReference) {
  athena::AthenaExpression expression;
  auto status = expression.Compile("x = Len(ListAdd([1], [1, 2])); if(false, x, 7u32);", registry_);
  ASSERT_TRUE(status.ok()) << status.ToString();
  athena::RetType result;
  status = expression.Execute(nullptr, &result);
  ASSERT_FALSE(status.ok());
  EXPECT_NE(status.ToString().find("ListAddList"), std::string::npos) << status.ToString();
}

TEST_F(ExpressionSequenceTest, InlineConditionalExpressionsStillShortCircuit) {
  for (const char* code : {"if(false, Len(ListAdd([1], [1, 2])), 7u32);", "false and Len(ListAdd([1], [1, 2]));",
                           "true or Len(ListAdd([1], [1, 2]));"}) {
    SCOPED_TRACE(code);
    athena::AthenaExpression expression;
    auto status = expression.Compile(code, registry_);
    ASSERT_TRUE(status.ok()) << status.ToString();
    athena::RetType result;
    status = expression.Execute(nullptr, &result);
    ASSERT_TRUE(status.ok()) << status.ToString();
  }
}

TEST_F(ExpressionSequenceTest, ReferencesWorkAfterControlFlowMerge) {
  athena::AthenaExpression expression;
  auto status = expression.Compile(
      "a = load(entry_arg); b = if(a > 0.0, a + 1.0, a - 1.0); c = a > 0.0 and b > 0.0; c;", registry_);
  ASSERT_TRUE(status.ok()) << status.ToString();
  for (double input : {-10.0, 10.0}) {
    athena::RetType result;
    ASSERT_TRUE(expression.Execute(&input, &result).ok());
    EXPECT_EQ(std::get<uint8_t>(result), input > 0.0);
  }
}

TEST_F(ExpressionSequenceTest, RejectsVoidFinalStatementWithSourceLocation) {
  athena::FunctionSignature sign("discard", {}, athena::ValueType::kVoid);
  ASSERT_TRUE(registry_->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(+[]() {})).ok());
  athena::AthenaExpression expression;
  auto status = expression.Compile("a = 1;\ndiscard();", registry_);
  ASSERT_FALSE(status.ok());
  EXPECT_NE(status.ToString().find("must end with a non-void expression"), std::string::npos) << status.ToString();
  EXPECT_NE(status.ToString().find("line 2, column 1"), std::string::npos) << status.ToString();
}

TEST_F(ExpressionSequenceTest, RejectsEmptyAndWhenPrograms) {
  for (const char* code : {"", "// comment only\n", "a = 1; when true { a = 2; } a;"}) {
    SCOPED_TRACE(code);
    athena::AthenaExpression expression;
    EXPECT_FALSE(expression.Compile(code, registry_).ok());
  }
}

TEST_F(ExpressionSequenceTest, DoublingChainAstGrowsLinearly) {
  for (int depth : {18, 64}) {
    SCOPED_TRACE(depth);
    const std::string code = MakeDoublingChain(depth);
    athena::ProgramAstBuilder builder;
    std::unique_ptr<jitfusion::ExecNode> node;
    auto status = builder.BuildExpression(code, &node);
    ASSERT_TRUE(status.ok()) << status.ToString();
    auto* root = dynamic_cast<jitfusion::NoOPNode*>(node.get());
    ASSERT_NE(root, nullptr);
    EXPECT_FALSE(root->IsIsolated());
    EXPECT_EQ(root->GetResultMode(), jitfusion::NoOPNode::ResultMode::kLastValue);
    ASSERT_EQ(root->GetArgs().size(), static_cast<size_t>(depth + 2));
    for (int i = 1; i <= depth; ++i) {
      auto* addition = dynamic_cast<jitfusion::BinaryOPNode*>(root->GetArgs()[i].get());
      ASSERT_NE(addition, nullptr);
      auto* left = dynamic_cast<jitfusion::RefNode*>(addition->GetLeft());
      auto* right = dynamic_cast<jitfusion::RefNode*>(addition->GetRight());
      ASSERT_NE(left, nullptr);
      ASSERT_NE(right, nullptr);
      EXPECT_EQ(left->GetName(), "a" + std::to_string(i - 1));
      EXPECT_EQ(right->GetName(), left->GetName());
    }
    EXPECT_EQ(root->GetArgs().back()->GetExecNodeType(), jitfusion::ExecNodeType::kRefNode);
  }
}

TEST_F(ExpressionSequenceTest, CompilesAndExecutesDeepDoublingChain) {
  constexpr int kDepth = 64;
  athena::AthenaExpression expression;
  auto status = expression.Compile(MakeDoublingChain(kDepth), registry_);
  ASSERT_TRUE(status.ok()) << status.ToString();
  for (double input : {-1.25, 1.25}) {
    athena::RetType result;
    ASSERT_TRUE(expression.Execute(&input, &result).ok());
    EXPECT_DOUBLE_EQ(std::get<double>(result), std::ldexp(input, kDepth));
  }
}

}  // namespace
