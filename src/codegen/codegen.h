/*
 * @Author: victorika
 * @Date: 2025-01-20 14:16:13
 * @Last Modified by: victorika
 * @Last Modified time: 2026-12-15 10:58:33
 */
#pragma once

#include "exec_node.h"
#include "function_registry.h"
#include "ir_codegen_context.h"
#include "llvm/IR/Attributes.h"
#include "scope_stack.h"
#include "type.h"

namespace jitfusion {

class CodeGen : public Visitor {
 public:
  explicit CodeGen(IRCodeGenContext &ctx) : ctx_(ctx) {}

  Status GetValue(ExecNode *node, llvm::Value **ret_value);

  Status Visit(EntryArgumentNode &entry_argument_node) override;
  Status Visit(ExecContextNode &exec_context_node) override;
  Status Visit(OutputNode &output_node) override;
  Status Visit(ConstantValueNode &const_node) override;
  Status Visit(ConstantListValueNode &const_list_node) override;
  Status Visit(UnaryOPNode &unary_op_node) override;
  Status Visit(BinaryOPNode &binary_op_node) override;
  Status Visit(FunctionNode &function_node) override;
  Status Visit(NoOPNode &no_op_node) override;
  Status Visit(IfNode &if_node) override;
  Status Visit(SwitchNode &switch_node) override;
  Status Visit(IfBlockNode &if_block_node) override;
  Status Visit(RefNode &ref_node) override;

  static Status NumericTypeConvert(IRCodeGenContext &ctx, ValueType from, ValueType to, llvm::Value **value);
  static Status ValueTypeToLLVMType(IRCodeGenContext &ctx, ValueType value_type, llvm::Type **llvm_type);
  static llvm::Attribute::AttrKind GetIntegerArgumentABIExtension(ValueType type);
  static llvm::Attribute::AttrKind GetIntegerReturnABIExtension(const llvm::Module &module, ValueType type);
  static Status EmitFunctionCall(FunctionSignature sign, std::vector<llvm::Type *> args_llvm_type_list,
                                 std::vector<llvm::Value *> args, IRCodeGenContext &ctx, llvm::Value **value);

 private:
  Status SolveBinaryOpNumericType(BinaryOPNode &binary_node, llvm::Value *lhs_value, llvm::Value *rhs_value);
  Status SolveBinaryOpComplexType(BinaryOPNode &binary_node, llvm::Value *lhs_value, llvm::Value *rhs_value);
  Status SolveShortCircuitLogicalOp(BinaryOPNode &binary_op_node);

  IRCodeGenContext &ctx_;
  llvm::Value *value_{nullptr};
  ScopeStack<llvm::Value *> scope_stack_;
};

}  // namespace jitfusion
