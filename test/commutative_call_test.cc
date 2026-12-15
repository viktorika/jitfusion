/*
 * @Author: victorika
 * @Date: 2026-12-15 17:11:01
 * @Last Modified by:   victorika
 * @Last Modified time: 2026-12-15 17:11:01
 */
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "exec_engine.h"
#include "exec_node.h"
#include "function_registry.h"
#include "gtest/gtest.h"
#include "type.h"

namespace jitfusion {
namespace {

I32ListStruct LoadList(void* input, int32_t index) { return static_cast<I32ListStruct*>(input)[index]; }

int32_t LoadScalar(void* input, int32_t index) { return LoadList(input, index).data[0]; }

int32_t Add(int32_t left, int32_t right) { return left + right; }

std::unique_ptr<ExecNode> Load(const std::string& name, int32_t index) {
  std::vector<std::unique_ptr<ExecNode>> args;
  args.emplace_back(std::make_unique<EntryArgumentNode>());
  args.emplace_back(std::make_unique<ConstantValueNode>(index));
  return std::make_unique<FunctionNode>(name, std::move(args));
}

std::unique_ptr<ExecNode> Call(const std::string& name, std::unique_ptr<ExecNode> left,
                               std::unique_ptr<ExecNode> right) {
  std::vector<std::unique_ptr<ExecNode>> args;
  args.emplace_back(std::move(left));
  args.emplace_back(std::move(right));
  return std::make_unique<FunctionNode>(name, std::move(args));
}

size_t CountCalls(const std::string& ir, const FunctionSignature& signature) {
  const auto symbol = "@\"" + signature.ToString() + "\"(";
  size_t count = 0;
  size_t start = 0;
  while (start < ir.size()) {
    const auto end = ir.find('\n', start);
    const auto line = ir.substr(start, end - start);
    if (line.find(" call ") != std::string::npos && line.find(symbol) != std::string::npos) {
      ++count;
    }
    if (end == std::string::npos) {
      break;
    }
    start = end + 1;
  }
  return count;
}

ExecEngineOption CaptureOption() {
  ExecEngineOption option;
  option.dump_ir = true;
  option.enable_save_compiled = true;
  return option;
}

class CommutativeCallTest : public ::testing::Test {
 protected:
  void SetUp() override {
    ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry_).ok());
    ASSERT_TRUE(registry_
                    ->RegisterReadOnlyCFunc(
                        FunctionSignature("load_list", {ValueType::kPtr, ValueType::kI32}, ValueType::kI32List),
                        reinterpret_cast<void*>(LoadList))
                    .ok());
    ASSERT_TRUE(registry_
                    ->RegisterReadOnlyCFunc(
                        FunctionSignature("load_scalar", {ValueType::kPtr, ValueType::kI32}, ValueType::kI32),
                        reinterpret_cast<void*>(LoadScalar))
                    .ok());
    ASSERT_TRUE(
        registry_
            ->RegisterCommutativeCFunc(FunctionSignature("add", {ValueType::kI32, ValueType::kI32}, ValueType::kI32),
                                       reinterpret_cast<void*>(Add))
            .ok());
  }

  std::unique_ptr<FunctionRegistry> registry_;
};

TEST_F(CommutativeCallTest, RepeatedCompilesKeepListArgumentOrderAndArtifact) {
  auto node = Call("ListAdd", Load("load_list", 0), Load("load_list", 1));
  ExecEngine engine(CaptureOption());
  int32_t left[] = {1, 2};
  int32_t right[] = {10, 20, 30};
  I32ListStruct input[] = {{left, 2}, {right, 3}};
  std::string first_ir;
  std::string first_artifact;
  for (int i = 0; i < 20; ++i) {
    SCOPED_TRACE(i);
    auto status = engine.Compile(node, registry_);
    ASSERT_TRUE(status.ok()) << status.ToString();
    const std::string ir(engine.GetIRCode());
    std::string artifact;
    status = engine.SaveCompiled(&artifact);
    ASSERT_TRUE(status.ok()) << status.ToString();
    RetType result;
    status = engine.Execute(input, &result);
    ASSERT_FALSE(status.ok());
    EXPECT_EQ(status.ToString(), "Runtime Error: ListAddList: lhs and rhs len mismatch, lhs len: 2, rhs len: 3");
    if (i == 0) {
      first_ir = ir;
      first_artifact = artifact;
    } else {
      EXPECT_EQ(ir, first_ir);
      EXPECT_EQ(artifact, first_artifact);
    }
  }
}

TEST_F(CommutativeCallTest, SwappedListCallsAreMerged) {
  auto forward = Call("ListAdd", Load("load_list", 0), Load("load_list", 1));
  auto reverse = Call("ListAdd", Load("load_list", 1), Load("load_list", 0));
  auto node = Call("ListAdd", std::move(forward), std::move(reverse));
  ExecEngine engine(CaptureOption());
  auto status = engine.Compile(node, registry_);
  ASSERT_TRUE(status.ok()) << status.ToString();
  const std::string ir(engine.GetIRCode());
  EXPECT_EQ(
      CountCalls(ir, {"ListAdd", {ValueType::kI32List, ValueType::kI32List, ValueType::kPtr}, ValueType::kI32List}), 2)
      << ir;
  int32_t left[] = {1, 2};
  int32_t right[] = {10, 20};
  I32ListStruct input[] = {{left, 2}, {right, 2}};
  RetType result;
  status = engine.Execute(input, &result);
  ASSERT_TRUE(status.ok()) << status.ToString();
  EXPECT_EQ(std::get<std::vector<int32_t>>(result), (std::vector<int32_t>{22, 44}));
}

TEST_F(CommutativeCallTest, SwappedConstantCallsAreMerged) {
  auto forward =
      Call("add", std::make_unique<ConstantValueNode>(int32_t{3}), std::make_unique<ConstantValueNode>(int32_t{5}));
  auto reverse =
      Call("add", std::make_unique<ConstantValueNode>(int32_t{5}), std::make_unique<ConstantValueNode>(int32_t{3}));
  std::unique_ptr<ExecNode> node =
      std::make_unique<BinaryOPNode>(BinaryOPType::kAdd, std::move(forward), std::move(reverse));
  ExecEngine engine(CaptureOption());
  auto status = engine.Compile(node, registry_);
  ASSERT_TRUE(status.ok()) << status.ToString();
  const std::string ir(engine.GetIRCode());
  EXPECT_EQ(CountCalls(ir, {"add", {ValueType::kI32, ValueType::kI32}, ValueType::kI32}), 1) << ir;
  RetType result;
  status = engine.Execute(nullptr, &result);
  ASSERT_TRUE(status.ok()) << status.ToString();
  EXPECT_EQ(std::get<int32_t>(result), 16);
}

TEST_F(CommutativeCallTest, SwappedConstantAndRuntimeCallsAreMerged) {
  auto forward = Call("add", Load("load_scalar", 0), std::make_unique<ConstantValueNode>(int32_t{17}));
  auto reverse = Call("add", std::make_unique<ConstantValueNode>(int32_t{17}), Load("load_scalar", 0));
  std::unique_ptr<ExecNode> node =
      std::make_unique<BinaryOPNode>(BinaryOPType::kAdd, std::move(forward), std::move(reverse));
  ExecEngine engine(CaptureOption());
  auto status = engine.Compile(node, registry_);
  ASSERT_TRUE(status.ok()) << status.ToString();
  const std::string ir(engine.GetIRCode());
  EXPECT_EQ(CountCalls(ir, {"add", {ValueType::kI32, ValueType::kI32}, ValueType::kI32}), 1) << ir;
  int32_t value = 11;
  I32ListStruct input[] = {{&value, 1}};
  RetType result;
  status = engine.Execute(input, &result);
  ASSERT_TRUE(status.ok()) << status.ToString();
  EXPECT_EQ(std::get<int32_t>(result), 56);
}

}  // namespace
}  // namespace jitfusion
