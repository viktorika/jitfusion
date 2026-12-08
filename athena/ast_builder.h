/*
 * @Author: victorika
 * @Date: 2025-04-09 15:44:37
 * @Last Modified by: victorika
 * @Last Modified time: 2026-04-07 15:23:37
 */
#pragma once

#include <memory>
#include <string_view>
#include <unordered_map>
#include <vector>
#include "exec_node.h"
#include "location.hh"
#include "status.h"

namespace athena {

class Parser;

using jitfusion::ExecNode;
using jitfusion::Status;

struct Statement {
  Statement() = default;
  Statement(std::string vname, std::unique_ptr<jitfusion::ExecNode> exp)
      : var_name(std::move(vname)), expression(std::move(exp)) {}
  Statement(std::string vname, std::unique_ptr<jitfusion::ExecNode> exp, bool is_const_var)
      : var_name(std::move(vname)), expression(std::move(exp)), is_const(is_const_var) {}
  explicit Statement(std::unique_ptr<jitfusion::ExecNode> exp) : expression(std::move(exp)) {}
  ~Statement() = default;
  Statement(Statement&& s) = default;
  Statement& operator=(Statement&& other) = default;

  std::string var_name;
  std::unique_ptr<jitfusion::ExecNode> expression;
  bool is_const{false};
};

class ProgramAstBuilder {
 public:
  Status BuildExpression(const std::string& code, std::unique_ptr<ExecNode>* result);
  Status BuildPipeline(const std::string& code, std::unique_ptr<ExecNode>* result);

  std::unique_ptr<ExecNode> MakeRefNode(const std::string& var_name);

  void AddStatement(Statement statement);

  void EnterBlock();
  std::unique_ptr<ExecNode> LeaveBlock();

  [[nodiscard]] bool IsExpressionMode() const { return build_mode_ == BuildMode::kExpression; }

  location& GetLocation() { return location_; }

  [[nodiscard]] std::string_view GetSourceCode() const { return source_code_; }

 private:
  enum class BuildMode : uint8_t { kExpression, kPipeline };

  Status Scan(const std::string& code);
  std::unique_ptr<ExecNode> BuildStatementSequence(
      jitfusion::NoOPNode::ResultMode result_mode = jitfusion::NoOPNode::ResultMode::kDiscard);

  std::vector<Statement> statements_;
  std::unordered_map<std::string, uint32_t> var2index_;
  std::string parser_error_message_;
  std::string_view source_code_;
  location location_;
  BuildMode build_mode_{BuildMode::kExpression};

  struct BlockContext {
    std::vector<Statement> statements;
    std::unordered_map<std::string, uint32_t> var2index;
    BlockContext(std::vector<Statement> stmts, std::unordered_map<std::string, uint32_t> var_idx)
        : statements(std::move(stmts)), var2index(std::move(var_idx)) {}
  };
  std::vector<BlockContext> block_stack_;

  friend class Parser;
};

}  // namespace athena
