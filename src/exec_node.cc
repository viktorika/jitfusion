/*
 * @Author: victorika
 * @Date: 2025-01-15 10:59:27
 * @Last Modified by: victorika
 * @Last Modified time: 2025-04-16 16:11:21
 */
#include "exec_node.h"
#include "type.h"

namespace jitfusion {

std::string ExecNode::ToString(const std::string& prefix) { return ToStringImpl(prefix); }

std::unique_ptr<ExecNode> ExecNode::Clone() {
  auto cloned = CloneImpl();
  cloned->SetLocation(loc_);
  return cloned;
}

std::string EntryArgumentNode::ToStringImpl(const std::string& prefix) { return prefix + "|--entry_argument\n"; }
Status EntryArgumentNode::Accept(Visitor* visitor) { return visitor->Visit(*this); }
ExecNodeType EntryArgumentNode::GetExecNodeType() { return ExecNodeType::kEntryArgumentNode; }
std::unique_ptr<ExecNode> EntryArgumentNode::CloneImpl() { return std::make_unique<EntryArgumentNode>(); }

std::string ExecContextNode::ToStringImpl(const std::string& prefix) { return prefix + "|--exec_context\n"; }
Status ExecContextNode::Accept(Visitor* visitor) { return visitor->Visit(*this); }
ExecNodeType ExecContextNode::GetExecNodeType() { return ExecNodeType::kExecContextNode; }
std::unique_ptr<ExecNode> ExecContextNode::CloneImpl() { return std::make_unique<ExecContextNode>(); }

std::string OutputNode::ToStringImpl(const std::string& prefix) { return prefix + "|--output\n"; }
Status OutputNode::Accept(Visitor* visitor) { return visitor->Visit(*this); }
ExecNodeType OutputNode::GetExecNodeType() { return ExecNodeType::kOutputNode; }
std::unique_ptr<ExecNode> OutputNode::CloneImpl() { return std::make_unique<OutputNode>(); }

struct ValueToString {
  template <typename T>
  std::string operator()(const T& value) const {
    if constexpr (std::is_same_v<std::string, T>) {
      return value;
    } else {
      return std::to_string(value);
    }
  }
};

std::string ConstantValueNode::ToStringImpl(const std::string& prefix) {
  return prefix + "|--" + std::visit(ValueToString{}, val_) + "\n";
}

Status ConstantValueNode::Accept(Visitor* visitor) { return visitor->Visit(*this); }
ExecNodeType ConstantValueNode::GetExecNodeType() { return ExecNodeType::kConstValueNode; }
std::unique_ptr<ExecNode> ConstantValueNode::CloneImpl() { return std::make_unique<ConstantValueNode>(*this); }

struct VectorValueToString {
  template <typename T>
  std::string operator()(const T& value_list) const {
    std::string result = "[";
    bool is_first = true;
    for (const auto& value : value_list) {
      if (!is_first) {
        result += ",";
      }
      if constexpr (std::is_same_v<T, std::vector<std::string>>) {
        result += value;
      } else {
        result += std::to_string(value);
      }
      is_first = false;
    }
    result += "]";
    return result;
  }
};

std::string ConstantListValueNode::ToStringImpl(const std::string& prefix) {
  return prefix + "|--" + std::visit(VectorValueToString{}, val_list_) + "\n";
}

Status ConstantListValueNode::Accept(Visitor* visitor) { return visitor->Visit(*this); }
ExecNodeType ConstantListValueNode::GetExecNodeType() { return ExecNodeType::kConstListValueNode; }
std::unique_ptr<ExecNode> ConstantListValueNode::CloneImpl() { return std::make_unique<ConstantListValueNode>(*this); }

std::string UnaryOPNode::ToStringImpl(const std::string& prefix) {
  std::string result = prefix + "|--" + TypeHelper::UnaryOPTypeToString(op_) + "\n" + child_->ToString(prefix + "|   ");
  return result;
}

Status UnaryOPNode::Accept(Visitor* visitor) { return visitor->Visit(*this); }
ExecNodeType UnaryOPNode::GetExecNodeType() { return ExecNodeType::kUnaryOPNode; }
std::unique_ptr<ExecNode> UnaryOPNode::CloneImpl() { return std::make_unique<UnaryOPNode>(op_, child_->Clone()); }

std::string BinaryOPNode::ToStringImpl(const std::string& prefix) {
  return prefix + "|--" + TypeHelper::BinaryOPTypeToString(op_) + "\n" + left_->ToString(prefix + "|   ") +
         right_->ToString(prefix + "|   ");
}

Status BinaryOPNode::Accept(Visitor* visitor) { return visitor->Visit(*this); }
ExecNodeType BinaryOPNode::GetExecNodeType() { return ExecNodeType::kBinaryOPNode; }

std::unique_ptr<ExecNode> BinaryOPNode::CloneImpl() {
  return std::make_unique<BinaryOPNode>(op_, left_->Clone(), right_->Clone());
}

std::string FunctionNode::ToStringImpl(const std::string& prefix) {
  std::string result = prefix + "|--" + func_name_ + "\n";
  for (const auto& child : args_) {
    result += child->ToString(prefix + "|   ");
  }
  return result;
}

void FunctionNode::AppendArgs(std::unique_ptr<ExecNode>&& arg) { args_.emplace_back(std::move(arg)); }
Status FunctionNode::Accept(Visitor* visitor) { return visitor->Visit(*this); }
ExecNodeType FunctionNode::GetExecNodeType() { return ExecNodeType::kFunctionNode; }

std::unique_ptr<ExecNode> FunctionNode::CloneImpl() {
  std::vector<std::unique_ptr<ExecNode>> args;
  args.reserve(args_.size());
  for (const auto& arg : args_) {
    args.emplace_back(arg->Clone());
  }
  return std::make_unique<FunctionNode>(func_name_, std::move(args));
}

std::string NoOPNode::ToStringImpl(const std::string& prefix) {
  std::string result = prefix + (result_mode_ == ResultMode::kLastValue ? "|--no_op(last_value)\n" : "|--no_op\n");
  for (size_t i = 0; i < args_.size(); ++i) {
    if (i < var_infos_.size() && !var_infos_[i].name.empty()) {
      result += prefix;
      result += "|   |--[";
      if (var_infos_[i].is_const) {
        result += "let ";
      }
      result += var_infos_[i].name;
      result += "]\n";
    }
    result += args_[i]->ToString(prefix + "|   ");
  }
  return result;
}

Status NoOPNode::Accept(Visitor* visitor) { return visitor->Visit(*this); }
ExecNodeType NoOPNode::GetExecNodeType() { return ExecNodeType::kNoOPNode; }
void NoOPNode::AppendArgs(std::unique_ptr<ExecNode>&& arg) {
  var_infos_.emplace_back();
  args_.emplace_back(std::move(arg));
}
void NoOPNode::AppendArgs(std::string name, std::unique_ptr<ExecNode>&& arg) {
  var_infos_.emplace_back(std::move(name), false);
  args_.emplace_back(std::move(arg));
}
void NoOPNode::AppendArgs(std::string name, std::unique_ptr<ExecNode>&& arg, bool is_const) {
  var_infos_.emplace_back(std::move(name), is_const);
  args_.emplace_back(std::move(arg));
}

std::unique_ptr<ExecNode> NoOPNode::CloneImpl() {
  std::vector<std::unique_ptr<ExecNode>> args;
  args.reserve(args_.size());
  for (const auto& arg : args_) {
    args.emplace_back(arg->Clone());
  }
  return std::make_unique<NoOPNode>(var_infos_, std::move(args), isolated_, result_mode_);
}

std::string IfNode::ToStringImpl(const std::string& prefix) {
  std::string result = prefix + "|--if\n";
  for (const auto& child : args_) {
    result += child->ToString(prefix + "|   ");
  }
  return result;
}

Status IfNode::Accept(Visitor* visitor) { return visitor->Visit(*this); }
ExecNodeType IfNode::GetExecNodeType() { return ExecNodeType::kIfNode; }
void IfNode::AppendArgs(std::unique_ptr<ExecNode>&& arg) { args_.emplace_back(std::move(arg)); }

std::unique_ptr<ExecNode> IfNode::CloneImpl() {
  std::vector<std::unique_ptr<ExecNode>> args;
  args.reserve(args_.size());
  for (const auto& arg : args_) {
    args.emplace_back(arg->Clone());
  }
  return std::make_unique<IfNode>(std::move(args));
}

std::string SwitchNode::ToStringImpl(const std::string& prefix) {
  std::string result = prefix + "|--switch\n";
  for (const auto& child : args_) {
    result += child->ToString(prefix + "|   ");
  }
  return result;
}

Status SwitchNode::Accept(Visitor* visitor) { return visitor->Visit(*this); }
ExecNodeType SwitchNode::GetExecNodeType() { return ExecNodeType::kSwitchNode; }
void SwitchNode::AppendArgs(std::unique_ptr<ExecNode>&& arg) { args_.emplace_back(std::move(arg)); }

std::unique_ptr<ExecNode> SwitchNode::CloneImpl() {
  std::vector<std::unique_ptr<ExecNode>> args;
  args.reserve(args_.size());
  for (const auto& arg : args_) {
    args.emplace_back(arg->Clone());
  }
  return std::make_unique<SwitchNode>(std::move(args));
}

std::string IfBlockNode::ToStringImpl(const std::string& prefix) {
  std::string result = prefix + "|--if_block\n";
  for (const auto& child : args_) {
    result += child->ToString(prefix + "|   ");
  }
  return result;
}

Status IfBlockNode::Accept(Visitor* visitor) { return visitor->Visit(*this); }
ExecNodeType IfBlockNode::GetExecNodeType() { return ExecNodeType::kIfBlockNode; }

std::unique_ptr<ExecNode> IfBlockNode::CloneImpl() {
  std::vector<std::unique_ptr<ExecNode>> args;
  args.reserve(args_.size());
  for (const auto& arg : args_) {
    args.emplace_back(arg->Clone());
  }
  return std::make_unique<IfBlockNode>(std::move(args));
}

std::string RefNode::ToStringImpl(const std::string& prefix) { return prefix + "|--ref(" + name_ + ")\n"; }
Status RefNode::Accept(Visitor* visitor) { return visitor->Visit(*this); }
ExecNodeType RefNode::GetExecNodeType() { return ExecNodeType::kRefNode; }
std::unique_ptr<ExecNode> RefNode::CloneImpl() { return std::make_unique<RefNode>(name_); }

}  // namespace jitfusion
