/*
 * @Author: victorika
 * @Date: 2025-01-14 14:55:53
 * @Last Modified by: victorika
 * @Last Modified time: 2026-12-11 14:55:35
 */
#pragma once

#include <memory>
#include <string>
#include <string_view>
#include <vector>
#include "status.h"
#include "type.h"

namespace jitfusion {

class ExecNode;
class Visitor;

struct SourceLocation {
  std::string_view source_code;
  int begin_line{0};
  int begin_col{0};
  int end_line{0};
  int end_col{0};

  [[nodiscard]] bool Valid() const { return begin_line > 0; }
};

/**
 * This is the base class node of the execution engine.
 */
class ExecNode {
 public:
  virtual ~ExecNode() = default;
  std::string ToString(const std::string& prefix = "");
  virtual Status Accept(Visitor* visitor) = 0;
  virtual ExecNodeType GetExecNodeType() = 0;

  std::unique_ptr<ExecNode> Clone();

  [[nodiscard]] ValueType GetReturnType() const { return return_type_; }
  void SetReturnType(ValueType return_type) { return_type_ = return_type; }

  [[nodiscard]] const SourceLocation& GetLocation() const { return loc_; }
  void SetLocation(const SourceLocation& loc) { loc_ = loc; }

 private:
  virtual std::string ToStringImpl(const std::string& prefix) = 0;
  virtual std::unique_ptr<ExecNode> CloneImpl() = 0;

  ValueType return_type_{ValueType::kUnknown};
  SourceLocation loc_{};
};

class EntryArgumentNode : public ExecNode {
 public:
  Status Accept(Visitor* visitor) override;
  ExecNodeType GetExecNodeType() override;

 private:
  std::string ToStringImpl(const std::string& prefix) override;
  std::unique_ptr<ExecNode> CloneImpl() override;
};

class ExecContextNode : public ExecNode {
 public:
  Status Accept(Visitor* visitor) override;
  ExecNodeType GetExecNodeType() override;

 private:
  std::string ToStringImpl(const std::string& prefix) override;
  std::unique_ptr<ExecNode> CloneImpl() override;
};

class OutputNode : public ExecNode {
 public:
  Status Accept(Visitor* visitor) override;
  ExecNodeType GetExecNodeType() override;

 private:
  std::string ToStringImpl(const std::string& prefix) override;
  std::unique_ptr<ExecNode> CloneImpl() override;
};

class ConstantValueNode : public ExecNode {
 public:
  ConstantValueNode() = delete;
  explicit ConstantValueNode(ConstantValueType val) : val_(std::move(val)) {}
  Status Accept(Visitor* visitor) override;
  ExecNodeType GetExecNodeType() override;

  [[nodiscard]] const ConstantValueType& GetVal() const { return val_; }

 private:
  std::string ToStringImpl(const std::string& prefix) override;
  std::unique_ptr<ExecNode> CloneImpl() override;

  ConstantValueType val_;
};

class ConstantListValueNode : public ExecNode {
 public:
  ConstantListValueNode() = delete;
  explicit ConstantListValueNode(ConstantListValueType val_list) : val_list_(std::move(val_list)) {}
  Status Accept(Visitor* visitor) override;
  ExecNodeType GetExecNodeType() override;

  [[nodiscard]] const ConstantListValueType& GetValList() const { return val_list_; }

 private:
  std::string ToStringImpl(const std::string& prefix) override;
  std::unique_ptr<ExecNode> CloneImpl() override;

  ConstantListValueType val_list_;
};

class UnaryOPNode : public ExecNode {
 public:
  UnaryOPNode() = delete;
  UnaryOPNode(UnaryOPType op, std::unique_ptr<ExecNode> child) : op_(op), child_(std::move(child)) {}
  Status Accept(Visitor* visitor) override;
  ExecNodeType GetExecNodeType() override;

  [[nodiscard]] ExecNode* GetChild() const { return child_.get(); }
  [[nodiscard]] UnaryOPType GetOp() const { return op_; }

 private:
  std::string ToStringImpl(const std::string& prefix) override;
  std::unique_ptr<ExecNode> CloneImpl() override;

  UnaryOPType op_;
  std::unique_ptr<ExecNode> child_;
};

class BinaryOPNode : public ExecNode {
 public:
  BinaryOPNode() = delete;
  BinaryOPNode(BinaryOPType op, std::unique_ptr<ExecNode> left, std::unique_ptr<ExecNode> right)
      : op_(op), left_(std::move(left)), right_(std::move(right)) {}
  Status Accept(Visitor* visitor) override;
  ExecNodeType GetExecNodeType() override;

  [[nodiscard]] ExecNode* GetLeft() const { return left_.get(); }
  [[nodiscard]] ExecNode* GetRight() const { return right_.get(); }

  [[nodiscard]] BinaryOPType GetOp() const { return op_; }

 private:
  std::string ToStringImpl(const std::string& prefix) override;
  std::unique_ptr<ExecNode> CloneImpl() override;

  BinaryOPType op_;
  std::unique_ptr<ExecNode> left_, right_;
};

class FunctionNode : public ExecNode {
 public:
  FunctionNode() = delete;
  FunctionNode(std::string func_name, std::vector<std::unique_ptr<ExecNode>> args)
      : func_name_(std::move(func_name)), args_(std::move(args)) {}
  Status Accept(Visitor* visitor) override;
  ExecNodeType GetExecNodeType() override;
  void AppendArgs(std::unique_ptr<ExecNode>&& arg);

  [[nodiscard]] std::string GetFuncName() const { return func_name_; }
  [[nodiscard]] const std::vector<std::unique_ptr<ExecNode>>& GetArgs() const { return args_; }

 private:
  std::string ToStringImpl(const std::string& prefix) override;
  std::unique_ptr<ExecNode> CloneImpl() override;

  std::string func_name_;
  std::vector<std::unique_ptr<ExecNode>> args_;
};

struct VarInfo {
  VarInfo() = default;
  VarInfo(std::string name, bool is_const) : name(std::move(name)), is_const(is_const) {}
  std::string name;
  bool is_const{false};
};

class NoOPNode : public ExecNode {
 public:
  enum class ResultMode : uint8_t { kDiscard, kLastValue };

  NoOPNode() = delete;
  explicit NoOPNode(std::vector<std::unique_ptr<ExecNode>> args, bool isolated = false,
                    ResultMode result_mode = ResultMode::kDiscard)
      : var_infos_(args.size()), args_(std::move(args)), isolated_(isolated), result_mode_(result_mode) {}
  // var_infos must contain one entry per child; Compile rejects mismatched counts.
  NoOPNode(std::vector<VarInfo> var_infos, std::vector<std::unique_ptr<ExecNode>> args, bool isolated = false,
           ResultMode result_mode = ResultMode::kDiscard)
      : var_infos_(std::move(var_infos)), args_(std::move(args)), isolated_(isolated), result_mode_(result_mode) {}
  Status Accept(Visitor* visitor) override;
  ExecNodeType GetExecNodeType() override;
  void AppendArgs(std::unique_ptr<ExecNode>&& arg);
  void AppendArgs(std::string name, std::unique_ptr<ExecNode>&& arg);
  void AppendArgs(std::string name, std::unique_ptr<ExecNode>&& arg, bool is_const);

  [[nodiscard]] const std::vector<std::unique_ptr<ExecNode>>& GetArgs() const { return args_; }
  [[nodiscard]] const std::vector<VarInfo>& GetVarInfos() const { return var_infos_; }

  [[nodiscard]] bool IsIsolated() const { return isolated_; }
  [[nodiscard]] ResultMode GetResultMode() const { return result_mode_; }

 private:
  std::string ToStringImpl(const std::string& prefix) override;
  std::unique_ptr<ExecNode> CloneImpl() override;

  std::vector<VarInfo> var_infos_;
  std::vector<std::unique_ptr<ExecNode>> args_;
  bool isolated_{false};
  // Returning the last value requires a nonempty, nonisolated sequence ending in a value.
  ResultMode result_mode_{ResultMode::kDiscard};
};

class IfNode : public ExecNode {
 public:
  IfNode() = delete;
  explicit IfNode(std::vector<std::unique_ptr<ExecNode>> args) : args_(std::move(args)) {}
  Status Accept(Visitor* visitor) override;
  ExecNodeType GetExecNodeType() override;

  void AppendArgs(std::unique_ptr<ExecNode>&& arg);

  [[nodiscard]] const std::vector<std::unique_ptr<ExecNode>>& GetArgs() const { return args_; }

 private:
  std::string ToStringImpl(const std::string& prefix) override;
  std::unique_ptr<ExecNode> CloneImpl() override;
  std::vector<std::unique_ptr<ExecNode>> args_;
};

class SwitchNode : public ExecNode {
 public:
  SwitchNode() = delete;
  explicit SwitchNode(std::vector<std::unique_ptr<ExecNode>> args) : args_(std::move(args)) {}
  Status Accept(Visitor* visitor) override;
  ExecNodeType GetExecNodeType() override;

  void AppendArgs(std::unique_ptr<ExecNode>&& arg);

  [[nodiscard]] const std::vector<std::unique_ptr<ExecNode>>& GetArgs() const { return args_; }

 private:
  std::string ToStringImpl(const std::string& prefix) override;
  std::unique_ptr<ExecNode> CloneImpl() override;
  std::vector<std::unique_ptr<ExecNode>> args_;
};

class IfBlockNode : public ExecNode {
 public:
  IfBlockNode() = delete;
  explicit IfBlockNode(std::vector<std::unique_ptr<ExecNode>> args) : args_(std::move(args)) {}
  Status Accept(Visitor* visitor) override;
  ExecNodeType GetExecNodeType() override;

  [[nodiscard]] const std::vector<std::unique_ptr<ExecNode>>& GetArgs() const { return args_; }

 private:
  std::string ToStringImpl(const std::string& prefix) override;
  std::unique_ptr<ExecNode> CloneImpl() override;
  std::vector<std::unique_ptr<ExecNode>> args_;
};

class RefNode : public ExecNode {
 public:
  RefNode() = delete;
  explicit RefNode(std::string name) : name_(std::move(name)) {}
  Status Accept(Visitor* visitor) override;
  ExecNodeType GetExecNodeType() override;

  [[nodiscard]] const std::string& GetName() const { return name_; }

 private:
  std::string ToStringImpl(const std::string& prefix) override;
  std::unique_ptr<ExecNode> CloneImpl() override;

  std::string name_;
};

class Visitor {
 public:
  virtual ~Visitor() = default;

  virtual Status Visit(EntryArgumentNode& entry_argument_node) = 0;
  virtual Status Visit(ExecContextNode& exec_context_node) = 0;
  virtual Status Visit(OutputNode& output_node) = 0;
  virtual Status Visit(ConstantValueNode& const_node) = 0;
  virtual Status Visit(ConstantListValueNode& const_list_node) = 0;
  virtual Status Visit(UnaryOPNode& unary_op_node) = 0;
  virtual Status Visit(BinaryOPNode& binary_op_node) = 0;
  virtual Status Visit(FunctionNode& function_node) = 0;
  virtual Status Visit(NoOPNode& no_op_node) = 0;
  virtual Status Visit(IfNode& if_node) = 0;
  virtual Status Visit(SwitchNode& switch_node) = 0;
  virtual Status Visit(IfBlockNode& if_block_node) = 0;
  virtual Status Visit(RefNode& ref_node) = 0;
};

}  // namespace jitfusion
