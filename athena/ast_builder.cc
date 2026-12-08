/*
 * @Author: victorika
 * @Date: 2025-04-09 15:44:50
 * @Last Modified by: victorika
 * @Last Modified time: 2026-04-07 15:23:05
 */
#include "ast_builder.h"
#include <memory>
#include <string>
#include <vector>
#include "exec_node.h"
#include "status.h"

namespace athena {

using jitfusion::NoOPNode;
using jitfusion::RefNode;

Status ProgramAstBuilder::BuildExpression(const std::string& code, std::unique_ptr<ExecNode>* result) {
  statements_.clear();
  var2index_.clear();
  block_stack_.clear();
  parser_error_message_.clear();
  source_code_ = code;
  build_mode_ = BuildMode::kExpression;
  location_.initialize(&code);
  if (auto st = Scan(code); !st.ok()) {
    return st;
  }
  *result = BuildStatementSequence(NoOPNode::ResultMode::kLastValue);
  return Status::OK();
}

Status ProgramAstBuilder::BuildPipeline(const std::string& code, std::unique_ptr<ExecNode>* result) {
  statements_.clear();
  var2index_.clear();
  block_stack_.clear();
  parser_error_message_.clear();
  source_code_ = code;
  build_mode_ = BuildMode::kPipeline;
  location_.initialize(&code);
  if (auto st = Scan(code); !st.ok()) {
    return st;
  }
  *result = BuildStatementSequence();
  return Status::OK();
}

std::unique_ptr<ExecNode> ProgramAstBuilder::MakeRefNode(const std::string& var_name) {
  if (var2index_.find(var_name) != var2index_.end()) {
    return std::make_unique<RefNode>(var_name);
  }
  for (auto it = block_stack_.rbegin(); it != block_stack_.rend(); ++it) {
    if (it->var2index.find(var_name) != it->var2index.end()) {
      return std::make_unique<RefNode>(var_name);
    }
  }
  return nullptr;
}

void ProgramAstBuilder::AddStatement(Statement statement) {
  statements_.emplace_back(std::move(statement));
  const auto& var_name = statements_.back().var_name;
  if (var_name.empty()) {
    return;
  }
  var2index_[var_name] = statements_.size() - 1;
}

void ProgramAstBuilder::EnterBlock() {
  block_stack_.emplace_back(std::move(statements_), std::move(var2index_));
  statements_.clear();
  var2index_.clear();
}

std::unique_ptr<ExecNode> ProgramAstBuilder::LeaveBlock() {
  auto block_node = BuildStatementSequence();

  auto& outer = block_stack_.back();
  statements_ = std::move(outer.statements);
  var2index_ = std::move(outer.var2index);
  block_stack_.pop_back();

  return block_node;
}

std::unique_ptr<ExecNode> ProgramAstBuilder::BuildStatementSequence(NoOPNode::ResultMode result_mode) {
  jitfusion::SourceLocation loc;
  if (!statements_.empty()) {
    loc = statements_.front().expression->GetLocation();
    const auto& last_loc = statements_.back().expression->GetLocation();
    loc.end_line = last_loc.end_line;
    loc.end_col = last_loc.end_col;
  }
  std::vector<jitfusion::VarInfo> var_infos;
  std::vector<std::unique_ptr<ExecNode>> args;
  var_infos.reserve(statements_.size());
  args.reserve(statements_.size());
  for (auto& stmt : statements_) {
    var_infos.emplace_back(std::move(stmt.var_name), stmt.is_const);
    args.emplace_back(std::move(stmt.expression));
  }
  auto root = std::make_unique<NoOPNode>(std::move(var_infos), std::move(args), false, result_mode);
  root->SetLocation(loc);
  return root;
}

}  // namespace athena
