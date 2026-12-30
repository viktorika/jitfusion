/*
 * @Author: victorika
 * @Date: 2026-12-09 11:36:09
 * @Last Modified by: victorika
 * @Last Modified time: 2026-12-09 15:07:53
 */
#pragma once

#include <memory>
#include "llvm/IR/DerivedTypes.h"
#include "llvm/IR/Function.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/LLVMContext.h"
#include "llvm/IR/Module.h"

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
  // Lists other than the builtin lists, {ptr data, i64 len}, like ListStruct.
  // Set, map, struct, and opaque values are pointers.
  llvm::StructType *list_type;
};

// Codegen state for one entry function. Emitted constants belong to its LLVM module.
struct IRCodeGenContext {
  IRCodeGenContext(llvm::LLVMContext &context, llvm::Module &module, llvm::IRBuilder<> &builder,
                   llvm::Function *entry_function, LLVMStructType complex_type,
                   const std::unique_ptr<FunctionRegistry> &function_registry)
      : context(context),
        module(module),
        builder(builder),
        entry_function(entry_function),
        complex_type(complex_type),
        function_registry(function_registry) {}

  llvm::LLVMContext &context;
  llvm::Module &module;
  llvm::IRBuilder<> &builder;
  llvm::Function *entry_function;
  LLVMStructType complex_type;
  const std::unique_ptr<FunctionRegistry> &function_registry;
};

}  // namespace jitfusion
