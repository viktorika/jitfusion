/*
 * @Author: victorika
 * @Date: 2026-04-02 16:26:46
 * @Last Modified by: victorika
 * @Last Modified time: 2026-04-02 16:43:57
 */

#include <cstdint>
#include <memory>
#include <string>
#include <vector>
#include "batch_exec_engine.h"
#include "exec_engine.h"
#include "exec_node.h"
#include "function_registry.h"
#include "gtest/gtest.h"
#include "status.h"
#include "type.h"

using namespace jitfusion;

namespace {
std::unique_ptr<ExecNode> MakeListAddNode(const std::vector<uint32_t>& lhs, const std::vector<uint32_t>& rhs) {
  auto l_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(lhs));
  auto r_node = std::unique_ptr<ExecNode>(new ConstantListValueNode(rhs));
  std::vector<std::unique_ptr<ExecNode>> args;
  args.emplace_back(std::move(l_node));
  args.emplace_back(std::move(r_node));
  return std::unique_ptr<ExecNode>(new FunctionNode("ListAdd", std::move(args)));
}

std::unique_ptr<ExecNode> MakeSimpleAddNode(uint32_t lhs, uint32_t rhs) {
  auto l_node = std::unique_ptr<ExecNode>(new ConstantValueNode(lhs));
  auto r_node = std::unique_ptr<ExecNode>(new ConstantValueNode(rhs));
  return std::unique_ptr<ExecNode>(new BinaryOPNode(BinaryOPType::kAdd, std::move(l_node), std::move(r_node)));
}

std::unique_ptr<ExecNode> MakeVariableRoot(const ConstantValueType& value, bool is_const = false) {
  auto root = std::make_unique<NoOPNode>(std::vector<std::unique_ptr<ExecNode>>{});
  root->AppendArgs("tmp", std::make_unique<ConstantValueNode>(value), is_const);
  root->AppendArgs(std::make_unique<RefNode>("tmp"));
  return root;
}

}  // namespace

TEST(ExecErrorTest, ExecuteReturnsRuntimeError) {
  std::unique_ptr<FunctionRegistry> func_registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());

  auto exec_node = MakeListAddNode({1, 2, 3}, {4, 5});

  ExecEngine exec_engine;
  ASSERT_TRUE(exec_engine.Compile(exec_node, func_registry).ok());

  RetType result;
  Status st = exec_engine.Execute(nullptr, &result);
  EXPECT_FALSE(st.ok());
  EXPECT_NE(st.ToString().find("ListAddList"), std::string::npos);
  EXPECT_NE(st.ToString().find("len mismatch"), std::string::npos);
}

TEST(ExecErrorTest, ExecuteWithCtxReturnsRuntimeErrorAndClears) {
  std::unique_ptr<FunctionRegistry> func_registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());

  auto exec_node = MakeListAddNode({1, 2, 3}, {4, 5});

  ExecEngine exec_engine;
  ASSERT_TRUE(exec_engine.Compile(exec_node, func_registry).ok());

  ExecContext exec_ctx(4096);
  RetType result;
  Status st = exec_engine.Execute(exec_ctx, nullptr, &result);
  EXPECT_FALSE(st.ok());
  EXPECT_NE(st.ToString().find("ListAddList"), std::string::npos);
  EXPECT_FALSE(exec_ctx.HasErrors());
}

TEST(ExecErrorTest, ExecuteAtReturnsRuntimeError) {
  std::unique_ptr<FunctionRegistry> func_registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());

  std::vector<std::unique_ptr<ExecNode>> nodes;
  nodes.emplace_back(MakeSimpleAddNode(1, 2));
  nodes.emplace_back(MakeListAddNode({1, 2, 3}, {4, 5}));

  BatchExecEngine exec_engine;
  ASSERT_TRUE(exec_engine.Compile(nodes, func_registry).ok());

  RetType result0;
  Status st0 = exec_engine.ExecuteAt(0, nullptr, &result0);
  EXPECT_TRUE(st0.ok());
  EXPECT_EQ(std::get<uint32_t>(result0), 3U);

  RetType result1;
  Status st1 = exec_engine.ExecuteAt(1, nullptr, &result1);
  EXPECT_FALSE(st1.ok());
  EXPECT_NE(st1.ToString().find("ListAddList"), std::string::npos);
}

TEST(ExecErrorTest, ExecuteAtWithCtxReturnsRuntimeErrorAndClears) {
  std::unique_ptr<FunctionRegistry> func_registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());

  std::vector<std::unique_ptr<ExecNode>> nodes;
  nodes.emplace_back(MakeListAddNode({1, 2, 3}, {4, 5}));

  BatchExecEngine exec_engine;
  ASSERT_TRUE(exec_engine.Compile(nodes, func_registry).ok());

  ExecContext exec_ctx(4096);
  RetType result;
  Status st = exec_engine.ExecuteAt(0, exec_ctx, nullptr, &result);
  EXPECT_FALSE(st.ok());
  EXPECT_NE(st.ToString().find("ListAddList"), std::string::npos);
  EXPECT_FALSE(exec_ctx.HasErrors());
}

TEST(ExecErrorTest, ExecuteAtOutOfRange) {
  std::unique_ptr<FunctionRegistry> func_registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());

  std::vector<std::unique_ptr<ExecNode>> nodes;
  nodes.emplace_back(MakeSimpleAddNode(1, 2));

  BatchExecEngine exec_engine;
  ASSERT_TRUE(exec_engine.Compile(nodes, func_registry).ok());

  RetType result;
  Status st = exec_engine.ExecuteAt(999, nullptr, &result);
  EXPECT_FALSE(st.ok());
  EXPECT_NE(st.ToString().find("index out of range"), std::string::npos);
}

TEST(ExecErrorTest, ExecuteAllPartialFailureCollectsAllErrors) {
  std::unique_ptr<FunctionRegistry> func_registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());

  std::vector<std::unique_ptr<ExecNode>> nodes;
  nodes.emplace_back(MakeSimpleAddNode(10, 20));
  nodes.emplace_back(MakeListAddNode({1, 2, 3}, {4, 5}));
  nodes.emplace_back(MakeSimpleAddNode(100, 200));
  nodes.emplace_back(MakeListAddNode({1}, {4, 5, 6}));

  BatchExecEngine exec_engine;
  ASSERT_TRUE(exec_engine.Compile(nodes, func_registry).ok());

  std::vector<RetType> results;
  Status st = exec_engine.ExecuteAll(nullptr, &results);

  EXPECT_FALSE(st.ok());

  EXPECT_EQ(results.size(), 4U);

  EXPECT_EQ(std::get<uint32_t>(results[0]), 30U);
  EXPECT_EQ(std::get<uint32_t>(results[2]), 300U);

  std::string err_msg = st.ToString();
  EXPECT_NE(err_msg.find("ListAddList"), std::string::npos);

  size_t first_pos = err_msg.find("ListAddList");
  EXPECT_NE(first_pos, std::string::npos);
  size_t second_pos = err_msg.find("ListAddList", first_pos + 1);
  EXPECT_NE(second_pos, std::string::npos);
}

TEST(ExecErrorTest, ExecuteAllWithCtxPartialFailure) {
  std::unique_ptr<FunctionRegistry> func_registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());

  std::vector<std::unique_ptr<ExecNode>> nodes;
  nodes.emplace_back(MakeSimpleAddNode(1, 2));
  nodes.emplace_back(MakeListAddNode({1, 2}, {4, 5, 6}));
  nodes.emplace_back(MakeSimpleAddNode(3, 4));

  BatchExecEngine exec_engine;
  ASSERT_TRUE(exec_engine.Compile(nodes, func_registry).ok());

  ExecContext exec_ctx(4096);
  std::vector<RetType> results;
  Status st = exec_engine.ExecuteAll(exec_ctx, nullptr, &results);

  EXPECT_FALSE(st.ok());

  EXPECT_EQ(results.size(), 3U);
  EXPECT_EQ(std::get<uint32_t>(results[0]), 3U);
  EXPECT_EQ(std::get<uint32_t>(results[2]), 7U);

  EXPECT_FALSE(exec_ctx.HasErrors());
}

TEST(ExecErrorTest, MultipleExecuteCallsDoNotAccumulateErrors) {
  std::unique_ptr<FunctionRegistry> func_registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());

  auto exec_node = MakeListAddNode({1, 2, 3}, {4, 5});

  ExecEngine exec_engine;
  ASSERT_TRUE(exec_engine.Compile(exec_node, func_registry).ok());

  ExecContext exec_ctx(4096);

  RetType result1;
  Status st1 = exec_engine.Execute(exec_ctx, nullptr, &result1);
  EXPECT_FALSE(st1.ok());
  EXPECT_FALSE(exec_ctx.HasErrors());

  RetType result2;
  Status st2 = exec_engine.Execute(exec_ctx, nullptr, &result2);
  EXPECT_FALSE(st2.ok());
  EXPECT_FALSE(exec_ctx.HasErrors());

  EXPECT_EQ(st1.ToString(), st2.ToString());
}

TEST(ExecErrorTest, BatchCompileAndExecuteAllSuccess) {
  std::unique_ptr<FunctionRegistry> func_registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());

  std::vector<std::unique_ptr<ExecNode>> nodes;
  nodes.emplace_back(MakeSimpleAddNode(10, 20));
  nodes.emplace_back(MakeSimpleAddNode(100, 200));
  nodes.emplace_back(MakeSimpleAddNode(1000, 2000));

  BatchExecEngine exec_engine;
  ASSERT_TRUE(exec_engine.Compile(nodes, func_registry).ok());

  std::vector<RetType> results;
  Status st = exec_engine.ExecuteAll(nullptr, &results);
  EXPECT_TRUE(st.ok());

  ASSERT_EQ(results.size(), 3U);
  EXPECT_EQ(std::get<uint32_t>(results[0]), 30U);
  EXPECT_EQ(std::get<uint32_t>(results[1]), 300U);
  EXPECT_EQ(std::get<uint32_t>(results[2]), 3000U);
}

TEST(ExecErrorTest, BatchCompileIsolatesVariableTypesBetweenRoots) {
  std::unique_ptr<FunctionRegistry> func_registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());

  std::vector<std::unique_ptr<ExecNode>> nodes;
  nodes.emplace_back(MakeVariableRoot(int32_t{42}));
  nodes.emplace_back(MakeVariableRoot(std::string{"hello"}));

  BatchExecEngine exec_engine;
  auto st = exec_engine.Compile(nodes, func_registry);
  ASSERT_TRUE(st.ok()) << st.ToString();

  RetType result;
  ASSERT_TRUE(exec_engine.ExecuteAt(0, nullptr, &result).ok());
  ASSERT_TRUE(exec_engine.ExecuteAt(1, nullptr, &result).ok());
}

TEST(ExecErrorTest, BatchCompileIsolatesConstVariablesBetweenRoots) {
  std::unique_ptr<FunctionRegistry> func_registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());

  std::vector<std::unique_ptr<ExecNode>> nodes;
  nodes.emplace_back(MakeVariableRoot(int32_t{42}, true));
  nodes.emplace_back(MakeVariableRoot(int32_t{7}, true));

  BatchExecEngine exec_engine;
  auto st = exec_engine.Compile(nodes, func_registry);
  ASSERT_TRUE(st.ok()) << st.ToString();
}

TEST(ExecErrorTest, BatchCompileRejectsReferencesToVariablesInOtherRoots) {
  std::unique_ptr<FunctionRegistry> func_registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());

  std::vector<std::unique_ptr<ExecNode>> nodes;
  nodes.emplace_back(MakeVariableRoot(int32_t{42}));
  nodes.emplace_back(std::make_unique<RefNode>("tmp"));

  BatchExecEngine exec_engine;
  auto st = exec_engine.Compile(nodes, func_registry);
  ASSERT_FALSE(st.ok());
  EXPECT_EQ(st.ToString().find("Parse Error:"), 0U) << st.ToString();
  EXPECT_NE(st.ToString().find("variable 'tmp' is not defined"), std::string::npos) << st.ToString();
  EXPECT_EQ(st.ToString().find("[internal]"), std::string::npos) << st.ToString();
}

TEST(ExecErrorTest, BatchCompileAndExecuteAllWithCtxSuccess) {
  std::unique_ptr<FunctionRegistry> func_registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());

  std::vector<std::unique_ptr<ExecNode>> nodes;
  nodes.emplace_back(MakeSimpleAddNode(5, 7));
  nodes.emplace_back(MakeSimpleAddNode(11, 13));

  BatchExecEngine exec_engine;
  ASSERT_TRUE(exec_engine.Compile(nodes, func_registry).ok());

  ExecContext exec_ctx(4096);
  std::vector<RetType> results;
  Status st = exec_engine.ExecuteAll(exec_ctx, nullptr, &results);
  EXPECT_TRUE(st.ok());

  ASSERT_EQ(results.size(), 2U);
  EXPECT_EQ(std::get<uint32_t>(results[0]), 12U);
  EXPECT_EQ(std::get<uint32_t>(results[1]), 24U);

  std::vector<RetType> results2;
  Status st2 = exec_engine.ExecuteAll(exec_ctx, nullptr, &results2);
  EXPECT_TRUE(st2.ok());
  ASSERT_EQ(results2.size(), 2U);
  EXPECT_EQ(std::get<uint32_t>(results2[0]), 12U);
  EXPECT_EQ(std::get<uint32_t>(results2[1]), 24U);
}

TEST(ExecErrorTest, ExecContextNormalPathReuse) {
  std::unique_ptr<FunctionRegistry> func_registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());

  auto exec_node = MakeSimpleAddNode(42, 58);

  ExecEngine exec_engine;
  ASSERT_TRUE(exec_engine.Compile(exec_node, func_registry).ok());

  ExecContext exec_ctx(4096);

  RetType result1;
  Status st1 = exec_engine.Execute(exec_ctx, nullptr, &result1);
  EXPECT_TRUE(st1.ok());
  EXPECT_EQ(std::get<uint32_t>(result1), 100U);
  EXPECT_FALSE(exec_ctx.HasErrors());

  RetType result2;
  Status st2 = exec_engine.Execute(exec_ctx, nullptr, &result2);
  EXPECT_TRUE(st2.ok());
  EXPECT_EQ(std::get<uint32_t>(result2), 100U);
  EXPECT_FALSE(exec_ctx.HasErrors());
}
