/*
 * @Author: victorika
 * @Date: 2026-12-11 17:21:48
 * @Last Modified by:   victorika
 * @Last Modified time: 2026-12-11 17:21:48
 */
#include <array>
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

using Node = std::unique_ptr<ExecNode>;

int32_t LoadBinding(void* entry, int32_t index) { return static_cast<const int32_t*>(entry)[index]; }

Node Constant(int32_t value) { return std::make_unique<ConstantValueNode>(value); }
Node Ref(const std::string& name = "x") { return std::make_unique<RefNode>(name); }
Node Add(Node lhs, Node rhs) {
  return std::make_unique<BinaryOPNode>(BinaryOPType::kAdd, std::move(lhs), std::move(rhs));
}

Node Load(int32_t index) {
  std::vector<Node> args;
  args.emplace_back(std::make_unique<EntryArgumentNode>());
  args.emplace_back(Constant(index));
  return std::make_unique<FunctionNode>("binding_load", std::move(args));
}

std::unique_ptr<NoOPNode> Sequence() {
  return std::make_unique<NoOPNode>(std::vector<Node>{}, false, NoOPNode::ResultMode::kLastValue);
}

Node Update(int32_t amount, Node result = nullptr) {
  auto sequence = Sequence();
  sequence->AppendArgs("x", Add(Ref(), Constant(amount)));
  sequence->AppendArgs(result == nullptr ? Ref() : std::move(result));
  return sequence;
}

Node Local(int32_t value) {
  auto sequence = Sequence();
  sequence->AppendArgs("local", Constant(value));
  sequence->AppendArgs("local", Add(Ref("local"), Constant(1)));
  sequence->AppendArgs(Ref("local"));
  return sequence;
}

Node If(Node condition, Node then_value, Node else_value) {
  std::vector<Node> args;
  args.emplace_back(std::move(condition));
  args.emplace_back(std::move(then_value));
  args.emplace_back(std::move(else_value));
  return std::make_unique<IfNode>(std::move(args));
}

Node Switch(Node first_condition, Node first_body, Node second_condition, Node second_body, Node default_body) {
  std::vector<Node> args;
  args.emplace_back(std::move(first_condition));
  args.emplace_back(std::move(first_body));
  args.emplace_back(std::move(second_condition));
  args.emplace_back(std::move(second_body));
  args.emplace_back(std::move(default_body));
  return std::make_unique<SwitchNode>(std::move(args));
}

Node Root(Node expression) {
  auto sequence = Sequence();
  sequence->AppendArgs("x", Load(0));
  sequence->AppendArgs("result", std::move(expression));
  auto scaled_result = std::make_unique<BinaryOPNode>(BinaryOPType::kMul, Ref("result"), Constant(100));
  sequence->AppendArgs(Add(std::move(scaled_result), Ref()));
  return sequence;
}

class ConditionalBindingTest : public ::testing::Test {
 protected:
  void SetUp() override {
    ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry_).ok());
    ASSERT_TRUE(registry_
                    ->RegisterReadOnlyCFunc({"binding_load", {ValueType::kPtr, ValueType::kI32}, ValueType::kI32},
                                            reinterpret_cast<void*>(LoadBinding))
                    .ok());
  }

  void CheckPaths(Node expression, const std::array<int32_t, 4>& expected) {
    auto node = Root(std::move(expression));
    ExecEngine engine;
    auto status = engine.Compile(node, registry_);
    ASSERT_TRUE(status.ok()) << status.ToString();
    for (size_t i = 0; i < expected.size(); ++i) {
      std::array<int32_t, 3> input{{10, static_cast<int32_t>(i / 2), static_cast<int32_t>(i % 2)}};
      SCOPED_TRACE(i);
      RetType result;
      status = engine.Execute(input.data(), &result);
      ASSERT_TRUE(status.ok()) << status.ToString();
      EXPECT_EQ(std::get<int32_t>(result), expected[i]);
    }
  }

  void CheckRejected(Node expression, const std::string& message) {
    auto node = Root(std::move(expression));
    ExecEngine engine;
    auto status = engine.Compile(node, registry_);
    ASSERT_FALSE(status.ok());
    EXPECT_NE(status.ToString().find("Parse Error"), std::string::npos);
    EXPECT_NE(status.ToString().find(message), std::string::npos) << status.ToString();
  }

  std::unique_ptr<FunctionRegistry> registry_;
};

TEST_F(ConditionalBindingTest, RejectsNoOpInEveryIfArgument) {
  for (size_t position = 0; position < 3; ++position) {
    SCOPED_TRACE(position);
    std::vector<Node> args;
    args.emplace_back(Load(1));
    args.emplace_back(Ref());
    args.emplace_back(Ref());
    args[position] = Local(1);
    CheckRejected(std::make_unique<IfNode>(std::move(args)), "cannot contain NoOPNode");
    std::vector<Node> update_args;
    update_args.emplace_back(Load(1));
    update_args.emplace_back(Ref());
    update_args.emplace_back(Ref());
    update_args[position] = Update(1);
    CheckRejected(std::make_unique<IfNode>(std::move(update_args)), "cannot contain NoOPNode");
  }
}

TEST_F(ConditionalBindingTest, RejectsNoOpInEverySwitchArgument) {
  for (size_t position = 0; position < 5; ++position) {
    SCOPED_TRACE(position);
    std::vector<Node> args;
    args.emplace_back(Load(1));
    args.emplace_back(Ref());
    args.emplace_back(Load(2));
    args.emplace_back(Ref());
    args.emplace_back(Ref());
    args[position] = Local(1);
    CheckRejected(std::make_unique<SwitchNode>(std::move(args)), "cannot contain NoOPNode");
  }
  CheckRejected(Switch(Update(1), Ref(), Load(2), Ref(), Ref()), "cannot contain NoOPNode");
  CheckRejected(Switch(Load(1), Update(1), Load(2), Ref(), Ref()), "cannot contain NoOPNode");
  CheckRejected(Switch(Load(1), Ref(), Update(1), Ref(), Ref()), "cannot contain NoOPNode");
  CheckRejected(Switch(Load(1), Ref(), Load(2), Update(1), Ref()), "cannot contain NoOPNode");
  CheckRejected(Switch(Load(1), Ref(), Load(2), Ref(), Update(1)), "cannot contain NoOPNode");
}

TEST_F(ConditionalBindingTest, RejectsNoOpInDefaultOnlySwitch) {
  std::vector<Node> args;
  args.emplace_back(Local(1));
  CheckRejected(std::make_unique<SwitchNode>(std::move(args)), "cannot contain NoOPNode");
}

TEST_F(ConditionalBindingTest, RejectsNoOpNestedInIfArguments) {
  CheckRejected(If(Add(Constant(1), Local(1)), Ref(), Ref()), "cannot contain NoOPNode");
  CheckRejected(If(Load(1), Add(Constant(1), Local(1)), Ref()), "cannot contain NoOPNode");
  CheckRejected(If(Load(1), Ref(), std::make_unique<UnaryOPNode>(UnaryOPType::kPlus, Local(1))),
                "cannot contain NoOPNode");
  std::vector<Node> args;
  args.emplace_back(Local(1));
  CheckRejected(If(Load(1), std::make_unique<FunctionNode>("CastI32", std::move(args)), Ref()),
                "cannot contain NoOPNode");
  CheckRejected(If(Load(1), If(Load(2), Local(1), Ref()), Ref()), "cannot contain NoOPNode");
}

TEST_F(ConditionalBindingTest, RejectsNoOpNestedInSwitchArguments) {
  CheckRejected(Switch(Load(1), Ref(), Add(Constant(1), Local(1)), Ref(), Ref()), "cannot contain NoOPNode");
  CheckRejected(Switch(Load(1), Ref(), Load(2), If(Load(1), Ref(), Local(1)), Ref()), "cannot contain NoOPNode");
  CheckRejected(Switch(Load(1), Ref(), Load(2), Ref(), Add(Constant(1), Local(1))), "cannot contain NoOPNode");
}

TEST_F(ConditionalBindingTest, ConditionalNodesAllowOuterReferences) {
  CheckPaths(If(Load(1), Ref(), Add(Ref(), Constant(1))), {{1110, 1110, 1010, 1010}});
  CheckPaths(Switch(Load(1), Ref(), Load(2), Add(Ref(), Constant(1)), Add(Ref(), Constant(2))),
             {{1210, 1110, 1010, 1010}});
  std::vector<Node> args;
  args.emplace_back(Ref());
  CheckPaths(std::make_unique<SwitchNode>(std::move(args)), {{1010, 1010, 1010, 1010}});
}

TEST_F(ConditionalBindingTest, NestedConditionalValuesRemainAllowed) {
  CheckPaths(If(Load(1), Switch(Load(2), Ref(), Load(1), Constant(2), Constant(0)), Constant(3)),
             {{310, 310, 210, 1010}});
  CheckPaths(Switch(Load(1), If(Load(2), Ref(), Constant(2)), Load(2), Constant(3), Constant(4)),
             {{410, 310, 210, 1010}});
}

TEST_F(ConditionalBindingTest, NoOpOutsideConditionalArgumentsRemainsAllowed) {
  CheckPaths(Add(If(Load(1), Constant(1), Constant(0)), Local(1)), {{210, 210, 310, 310}});
  CheckPaths(Add(Switch(Load(1), Constant(1), Load(2), Constant(2), Constant(0)), Local(1)), {{210, 410, 310, 310}});
}

TEST_F(ConditionalBindingTest, RejectsNoOpInWhenAndElifConditions) {
  for (size_t position : {0U, 2U}) {
    SCOPED_TRACE(position);
    std::vector<Node> args;
    args.emplace_back(Constant(1));
    args.emplace_back(std::make_unique<NoOPNode>(std::vector<Node>{}));
    args.emplace_back(Constant(1));
    args.emplace_back(std::make_unique<NoOPNode>(std::vector<Node>{}));
    args[position] = Add(Constant(0), Update(10, Constant(1)));

    auto expression = Sequence();
    expression->AppendArgs(std::make_unique<IfBlockNode>(std::move(args)));
    expression->AppendArgs(Ref());
    CheckRejected(std::move(expression), "IfBlockNode conditions");
  }
}

TEST_F(ConditionalBindingTest, IfBlockKeepsLocalDefinitionsAndOuterAssignments) {
  auto then_body = std::make_unique<NoOPNode>(std::vector<Node>{});
  then_body->AppendArgs("local", Constant(1));
  then_body->AppendArgs("x", Add(Ref(), Ref("local")));
  auto else_body = std::make_unique<NoOPNode>(std::vector<Node>{});
  else_body->AppendArgs("local", Constant(2));
  else_body->AppendArgs("x", Add(Ref(), Ref("local")));
  std::vector<Node> args;
  args.emplace_back(Load(1));
  args.emplace_back(std::move(then_body));
  args.emplace_back(std::move(else_body));
  auto expression = Sequence();
  expression->AppendArgs(If(Load(1), Constant(1), Constant(0)));
  expression->AppendArgs(std::make_unique<IfBlockNode>(std::move(args)));
  expression->AppendArgs(Ref());
  CheckPaths(std::move(expression), {{1212, 1212, 1111, 1111}});
}

TEST_F(ConditionalBindingTest, RejectsNoOpInEitherLogicalOperand) {
  for (auto op : {BinaryOPType::kAnd, BinaryOPType::kOr}) {
    CheckRejected(std::make_unique<BinaryOPNode>(op, Update(1), Load(1)), "operands cannot contain NoOPNode");
    CheckRejected(std::make_unique<BinaryOPNode>(op, Load(1), Update(1)), "operands cannot contain NoOPNode");
    CheckRejected(std::make_unique<BinaryOPNode>(op, Local(1), Load(1)), "operands cannot contain NoOPNode");
    CheckRejected(std::make_unique<BinaryOPNode>(op, Load(1), Local(1)), "operands cannot contain NoOPNode");
    CheckRejected(std::make_unique<BinaryOPNode>(op, Load(1), std::make_unique<NoOPNode>(std::vector<Node>{})),
                  "operands cannot contain NoOPNode");
  }
}

TEST_F(ConditionalBindingTest, RejectsNoOpNestedInArithmeticAndUnaryOperands) {
  for (auto op : {BinaryOPType::kAnd, BinaryOPType::kOr}) {
    CheckRejected(std::make_unique<BinaryOPNode>(op, Add(Constant(1), Local(1)), Load(1)),
                  "operands cannot contain NoOPNode");
    CheckRejected(std::make_unique<BinaryOPNode>(op, Load(1), Add(Constant(1), Local(1))),
                  "operands cannot contain NoOPNode");
    CheckRejected(
        std::make_unique<BinaryOPNode>(op, Load(1), std::make_unique<UnaryOPNode>(UnaryOPType::kNot, Local(1))),
        "operands cannot contain NoOPNode");
  }
}

TEST_F(ConditionalBindingTest, RejectsNoOpNestedInFunctionOperands) {
  for (auto op : {BinaryOPType::kAnd, BinaryOPType::kOr}) {
    std::vector<Node> args;
    args.emplace_back(Local(1));
    CheckRejected(
        std::make_unique<BinaryOPNode>(op, Load(1), std::make_unique<FunctionNode>("CastI32", std::move(args))),
        "operands cannot contain NoOPNode");
  }
}

TEST_F(ConditionalBindingTest, RejectsNoOpNestedInConditionalOperands) {
  for (auto op : {BinaryOPType::kAnd, BinaryOPType::kOr}) {
    CheckRejected(std::make_unique<BinaryOPNode>(op, Load(1), If(Local(1), Constant(1), Constant(0))),
                  "operands cannot contain NoOPNode");
    CheckRejected(std::make_unique<BinaryOPNode>(op, Load(1), If(Load(2), Local(1), Constant(0))),
                  "operands cannot contain NoOPNode");
    CheckRejected(std::make_unique<BinaryOPNode>(op, Load(1), If(Load(2), Constant(1), Local(1))),
                  "operands cannot contain NoOPNode");
    CheckRejected(
        std::make_unique<BinaryOPNode>(op, Load(1), Switch(Load(2), Constant(1), Local(1), Constant(2), Constant(0))),
        "operands cannot contain NoOPNode");
  }
}

TEST_F(ConditionalBindingTest, RejectsNoOpAfterNestedLogicalOperands) {
  auto nested = std::make_unique<BinaryOPNode>(BinaryOPType::kOr, Load(1), Load(2));
  CheckRejected(std::make_unique<BinaryOPNode>(BinaryOPType::kAnd, Ref(), Add(std::move(nested), Local(1))),
                "operands cannot contain NoOPNode");
}

TEST_F(ConditionalBindingTest, LogicalOperandsAllowReferencesAndConditionalValues) {
  CheckPaths(std::make_unique<BinaryOPNode>(BinaryOPType::kAnd, Load(1), If(Load(2), Ref(), Constant(0))),
             {{10, 10, 10, 110}});
  CheckPaths(std::make_unique<BinaryOPNode>(BinaryOPType::kOr, Load(1), If(Load(2), Ref(), Constant(0))),
             {{10, 110, 110, 110}});
  CheckPaths(
      std::make_unique<BinaryOPNode>(BinaryOPType::kAnd, Ref(), Switch(Load(1), Ref(), Load(2), Ref(), Constant(0))),
      {{10, 110, 110, 110}});
}

TEST_F(ConditionalBindingTest, NoOpOutsideLogicalOperandsRemainsAllowed) {
  auto logical = std::make_unique<BinaryOPNode>(BinaryOPType::kAnd, Load(1), Load(2));
  CheckPaths(Add(std::move(logical), Local(1)), {{210, 210, 210, 310}});
}

}  // namespace
}  // namespace jitfusion
