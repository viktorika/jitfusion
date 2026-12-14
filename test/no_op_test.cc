/*
 * @Author: victorika
 * @Date: 2025-01-24 10:40:25
 * @Last Modified by: victorika
 * @Last Modified time: 2026-12-11 15:08:14
 */
#include <cstdint>
#include <memory>
#include "exec_engine.h"
#include "exec_node.h"
#include "function_registry.h"
#include "gtest/gtest.h"
#include "status.h"
#include "type.h"

using namespace jitfusion;

TEST(NoOPTest, NoOPTest) {
  std::vector<std::unique_ptr<ExecNode>> child;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  auto node = std::unique_ptr<ExecNode>(new NoOPNode(std::move(child)));
  ExecEngine exec_engine;
  auto st = exec_engine.Compile(node, func_registry);
  ASSERT_TRUE(st.ok());
  RetType result;
  EXPECT_TRUE(exec_engine.Execute(nullptr, &result).ok());
}

TEST(NoOPTest, ReturnsLastValueAfterBindingVariables) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  std::vector<std::unique_ptr<ExecNode>> args;
  args.emplace_back(std::make_unique<ConstantValueNode>(int32_t{7}));
  args.emplace_back(std::make_unique<BinaryOPNode>(BinaryOPType::kAdd, std::make_unique<RefNode>("a"),
                                                   std::make_unique<ConstantValueNode>(int32_t{1})));
  args.emplace_back(std::make_unique<RefNode>("b"));
  std::unique_ptr<ExecNode> node = std::make_unique<NoOPNode>(std::vector<VarInfo>{{"a", true}, {"b", false}, {}},
                                                              std::move(args), false, NoOPNode::ResultMode::kLastValue);
  ExecEngine engine;
  auto status = engine.Compile(node, registry);
  ASSERT_TRUE(status.ok()) << status.ToString();
  EXPECT_EQ(node->GetReturnType(), ValueType::kI32);
  RetType result;
  ASSERT_TRUE(engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<int32_t>(result), 8);
}

TEST(NoOPTest, ClonePreservesResultModeAndBindings) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  NoOPNode original({}, false, NoOPNode::ResultMode::kLastValue);
  original.AppendArgs("a", std::make_unique<ConstantValueNode>(std::string("value")), true);
  original.AppendArgs(std::make_unique<RefNode>("a"));
  auto clone = original.Clone();
  auto* sequence = dynamic_cast<NoOPNode*>(clone.get());
  ASSERT_NE(sequence, nullptr);
  EXPECT_FALSE(sequence->IsIsolated());
  EXPECT_EQ(sequence->GetResultMode(), NoOPNode::ResultMode::kLastValue);
  EXPECT_EQ(sequence->GetVarInfos()[0].name, "a");
  EXPECT_TRUE(sequence->GetVarInfos()[0].is_const);
  ExecEngine engine;
  auto status = engine.Compile(clone, registry);
  ASSERT_TRUE(status.ok()) << status.ToString();
  RetType result;
  ASSERT_TRUE(engine.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<std::string>(result), "value");
}

TEST(NoOPTest, DiscardModeRemainsVoidWithValueReturningChild) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  auto child =
      std::make_unique<NoOPNode>(std::vector<std::unique_ptr<ExecNode>>{}, false, NoOPNode::ResultMode::kLastValue);
  child->AppendArgs(std::make_unique<ConstantValueNode>(int32_t{7}));
  std::vector<std::unique_ptr<ExecNode>> args;
  args.emplace_back(std::move(child));
  std::unique_ptr<ExecNode> root = std::make_unique<NoOPNode>(std::move(args), true);
  ExecEngine engine;
  auto status = engine.Compile(root, registry);
  ASSERT_TRUE(status.ok()) << status.ToString();
  EXPECT_EQ(root->GetReturnType(), ValueType::kVoid);
  EXPECT_TRUE(engine.Execute(nullptr, static_cast<void*>(nullptr)).ok());
}

TEST(NoOPTest, RejectsEmptyValueReturningSequence) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  std::unique_ptr<ExecNode> root =
      std::make_unique<NoOPNode>(std::vector<std::unique_ptr<ExecNode>>{}, false, NoOPNode::ResultMode::kLastValue);
  ExecEngine engine;
  auto status = engine.Compile(root, registry);
  ASSERT_FALSE(status.ok());
  EXPECT_NE(status.ToString().find("must not be empty"), std::string::npos);
}

TEST(NoOPTest, RejectsVoidLastValue) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  std::vector<std::unique_ptr<ExecNode>> args;
  args.emplace_back(std::make_unique<NoOPNode>(std::vector<std::unique_ptr<ExecNode>>{}));
  std::unique_ptr<ExecNode> root = std::make_unique<NoOPNode>(std::move(args), false, NoOPNode::ResultMode::kLastValue);
  ExecEngine engine;
  auto status = engine.Compile(root, registry);
  ASSERT_FALSE(status.ok());
  EXPECT_NE(status.ToString().find("must end with a non-void expression"), std::string::npos);
}

TEST(NoOPTest, RejectsNamedVoidChild) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  auto sequence = std::make_unique<NoOPNode>(std::vector<std::unique_ptr<ExecNode>>{});
  sequence->AppendArgs("x", std::make_unique<NoOPNode>(std::vector<std::unique_ptr<ExecNode>>{}));
  std::unique_ptr<ExecNode> node = std::move(sequence);
  ExecEngine engine;
  auto status = engine.Compile(node, registry);
  ASSERT_FALSE(status.ok());
  EXPECT_NE(status.ToString().find("cannot bind void result to variable 'x'"), std::string::npos);
}

TEST(NoOPTest, AllowsUnnamedVoidChild) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  auto sequence = std::make_unique<NoOPNode>(std::vector<std::unique_ptr<ExecNode>>{});
  sequence->AppendArgs(std::make_unique<NoOPNode>(std::vector<std::unique_ptr<ExecNode>>{}));
  std::unique_ptr<ExecNode> node = std::move(sequence);
  ExecEngine engine;
  auto status = engine.Compile(node, registry);
  ASSERT_TRUE(status.ok()) << status.ToString();
  EXPECT_TRUE(engine.Execute(nullptr, static_cast<void*>(nullptr)).ok());
}

TEST(NoOPTest, RejectsIsolatedValueReturningSequence) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  std::vector<std::unique_ptr<ExecNode>> args;
  args.emplace_back(std::make_unique<ConstantValueNode>(int32_t{7}));
  std::unique_ptr<ExecNode> root = std::make_unique<NoOPNode>(std::move(args), true, NoOPNode::ResultMode::kLastValue);
  ExecEngine engine;
  auto status = engine.Compile(root, registry);
  ASSERT_FALSE(status.ok());
  EXPECT_NE(status.ToString().find("isolated sequence cannot return a value"), std::string::npos);
}

namespace {

void CheckMismatchedMetadata(size_t metadata_count) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  std::vector<std::unique_ptr<ExecNode>> args;
  args.emplace_back(std::make_unique<ConstantValueNode>(int32_t{42}));
  std::unique_ptr<ExecNode> root = std::make_unique<NoOPNode>(std::vector<VarInfo>(metadata_count), std::move(args));
  EXPECT_NE(root->ToString().find("42"), std::string::npos);
  ExecEngine engine;
  auto status = engine.Compile(root, registry);
  ASSERT_FALSE(status.ok());
  EXPECT_NE(status.ToString().find("variable metadata count must match child count"), std::string::npos);

  auto clone = root->Clone();
  status = engine.Compile(clone, registry);
  ASSERT_FALSE(status.ok());
  EXPECT_NE(status.ToString().find("variable metadata count must match child count"), std::string::npos);
}

}  // namespace

TEST(NoOPTest, RejectsMissingVariableMetadata) { CheckMismatchedMetadata(0); }

TEST(NoOPTest, RejectsExtraVariableMetadata) { CheckMismatchedMetadata(2); }
