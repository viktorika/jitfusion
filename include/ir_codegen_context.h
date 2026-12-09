/*
 * @Author: victorika 
 * @Date: 2026-12-09 11:36:09 
 * @Last Modified by: victorika
 * @Last Modified time: 2026-12-09 11:41:30
 */
#pragma once

#include <map>
#include <memory>
#include <string>
#include "llvm/IR/DerivedTypes.h"
#include "llvm/IR/Function.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/LLVMContext.h"
#include "llvm/IR/Module.h"
#include "type.h"

namespace jitfusion {

class FunctionRegistry;

struct LLVMStructType {
  llvm::StructType *string_type;
  llvm::StructType *u8list_type;
  llvm::StructType *u16list_type;
  llvm::StructType *u32list_type;
  llvm::StructType *u64list_type;
  llvm::StructType *i8list_type;
  llvm::StructType *i16list_type;
  llvm::StructType *i32list_type;
  llvm::StructType *i64list_type;
  llvm::StructType *f32list_type;
  llvm::StructType *f64list_type;
  llvm::StructType *stringlist_type;
};

// Codegen state for one entry function. Cached constants belong to its LLVM module.
struct IRCodeGenContext {
  IRCodeGenContext(llvm::LLVMContext &context, llvm::Module &module, llvm::IRBuilder<> &builder,
                   llvm::Function *entry_function, LLVMStructType complex_type,
                   const std::unique_ptr<FunctionRegistry> &function_registry);

  llvm::Value *GetOrCreateConstantList(const ConstantListValueType &list);
  llvm::Constant *GetOrCreateStringPayload(const std::string &value);

  llvm::LLVMContext &context;
  llvm::Module &module;
  llvm::IRBuilder<> &builder;
  llvm::Function *entry_function;
  LLVMStructType complex_type;
  const std::unique_ptr<FunctionRegistry> &function_registry;

 private:
  struct ConstantListValueLess {
    bool operator()(const ConstantListValueType &left, const ConstantListValueType &right) const;
  };

  std::map<ConstantListValueType, llvm::Value *, ConstantListValueLess> const_list_cache_;
  std::map<std::string, llvm::Constant *> const_string_cache_;
};

}  // namespace jitfusion
