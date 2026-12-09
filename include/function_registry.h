/*
 * @Author: victorika
 * @Date: 2025-01-15 15:47:48
 * @Last Modified by: victorika
 * @Last Modified time: 2026-12-08 15:24:38
 */
#pragma once

#include <functional>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>
#include "llvm/ExecutionEngine/Orc/LLJIT.h"
#include "llvm/IR/Attributes.h"
#include "llvm/IR/BasicBlock.h"
#include "llvm/IR/DerivedTypes.h"
#include "llvm/IR/Function.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/LLVMContext.h"
#include "llvm/IR/Module.h"
#include "llvm/IR/Type.h"
#include "llvm/IR/Verifier.h"
#include "llvm/Object/ObjectFile.h"
#include "status.h"
#include "type.h"

namespace jitfusion {

class FunctionSignature;
class FunctionRegistry;
class FunctionRegistryFactory;

enum class FunctionType : uint8_t {
  kLLVMIntrinicFunc = 1,
  kCFunc = 2,
};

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

constexpr const char *kCommutative = "commutative";

struct ConstantListValueLess {
  bool operator()(const ConstantListValueType &left, const ConstantListValueType &right) const;
};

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
  std::map<ConstantListValueType, llvm::Value *, ConstantListValueLess> const_list_cache;
  std::map<std::string, llvm::Constant *> const_string_cache;
  const std::unique_ptr<FunctionRegistry> &function_registry;
};

using CodeGenFunc = std::function<llvm::Value *(const FunctionSignature &, const std::vector<llvm::Type *> &,
                                                const std::vector<llvm::Value *> &, IRCodeGenContext &)>;

struct FunctionStructure {
  FunctionType func_type;
  void *c_func_ptr;
  CodeGenFunc codegen_func;
  std::function<void(llvm::Module *, llvm::Function *)> func_attr_setter{nullptr};
  // True for kCFunc registrations whose user-visible signature does NOT
  // include the trailing `void* exec_ctx` argument: the C implementation
  // still expects exec_ctx as its last parameter, but FunctionNode codegen
  // injects it automatically (pulled from the entry function's arg(1)).
  // Lets callers and AST authors write the natural N-arg signature while
  // keeping the C side ABI (N+1 args, last one is the context) unchanged.
  bool needs_exec_ctx{false};
};

class FunctionSignature {
 public:
  FunctionSignature() = delete;
  FunctionSignature(std::string func_name, std::vector<ValueType> param_types, ValueType ret_type)
      : func_name_(std::move(func_name)), param_types_(std::move(param_types)), ret_type_(ret_type) {}

  bool operator==(const FunctionSignature &other) const;

  void SetRetType(ValueType ret_type);

  [[nodiscard]] size_t Hash() const;

  [[nodiscard]] ValueType GetRetType() const { return ret_type_; }

  [[nodiscard]] const std::string &GetName() const { return func_name_; }

  [[nodiscard]] const std::vector<ValueType> &GetParamTypes() const { return param_types_; }

  [[nodiscard]] std::string ToString() const;

 private:
  std::string func_name_;
  std::vector<ValueType> param_types_;
  ValueType ret_type_;
};

class FunctionRegistry {
 public:
  // Register function to registry.
  // If allow_override is false (default), registering a function whose signature is already
  // present returns Status::InvalidArgument; set it to true to intentionally overwrite.
  Status RegisterFunc(const FunctionSignature &func_sign, FunctionStructure func_struct, bool allow_override = false);

  // Register LLVMIntrinicFunc
  Status RegisterLLVMIntrinicFunc(const FunctionSignature &func_sign, CodeGenFunc codegen_func,
                                  bool allow_override = false);

  // Register ReadOnlyCFunc
  Status RegisterReadOnlyCFunc(const FunctionSignature &func_sign, void *c_func_ptr, bool allow_override = false);

  // Register a ReadOnlyCFunc whose C implementation takes a trailing
  // `void* exec_ctx` argument that the user-visible signature should NOT
  // expose. The user-supplied `func_sign` describes the natural N-arg
  // shape (no trailing kPtr); FunctionNode codegen automatically appends
  // the entry function's exec_ctx as the final actual argument when
  // emitting the call site. The C function itself must still accept the
  // trailing void* in its physical signature.
  Status RegisterReadOnlyCFuncWithExecCtx(const FunctionSignature &func_sign, void *c_func_ptr,
                                          bool allow_override = false);

  // Register StoreCFunc
  // store_args_index is the index of the args in the function signature that is OuputNode
  Status RegisterStoreCFunc(const FunctionSignature &func_sign, void *c_func_ptr, uint32_t store_args_index,
                            bool allow_override = false);

  // Register a function that satisfies the commutative property.
  Status RegisterCommutativeCFunc(const FunctionSignature &func_sign, void *c_func_ptr, bool allow_override = false);

  // Register a commutative C function whose user-visible signature does
  // NOT include the trailing exec_ctx; mirror semantics of
  // RegisterReadOnlyCFuncWithExecCtx (FunctionNode codegen will inject
  // the exec_ctx automatically at call sites).
  Status RegisterCommutativeCFuncWithExecCtx(const FunctionSignature &func_sign, void *c_func_ptr,
                                             bool allow_override = false);

  Status GetFuncBySign(FunctionSignature &func_sign, FunctionStructure *func_struct) const;

  Status SetCFuncAttr(llvm::Module *m);
  // The one-argument overload maps all C functions; the others map only dependencies.
  Status MappingToJIT(llvm::orc::LLJIT *jit);
  Status MappingToJIT(llvm::orc::LLJIT *jit, const llvm::Module &module);
  Status MappingToJIT(llvm::orc::LLJIT *jit, const llvm::object::ObjectFile &object);

 private:
  FunctionRegistry() = default;
  struct KeyHash {
    std::size_t operator()(const FunctionSignature &k) const { return k.Hash(); }
  };

  struct KeyEquals {
    bool operator()(const FunctionSignature &s1, const FunctionSignature &s2) const { return s1 == s2; }
  };

  std::unordered_map<FunctionSignature, FunctionStructure, KeyHash, KeyEquals> signature2funcstruct_;

  friend FunctionRegistryFactory;

  Status Init();
  Status MappingToJIT(llvm::orc::LLJIT *jit, const std::function<bool(llvm::StringRef)> &is_required);
};

class FunctionRegistryFactory {
 public:
  static Status CreateFunctionRegistry(std::unique_ptr<FunctionRegistry> *func_registry) {
    *func_registry = std::unique_ptr<FunctionRegistry>(new FunctionRegistry());
    JF_RETURN_NOT_OK((*func_registry)->Init());
    return Status::OK();
  }
};

}  // namespace jitfusion
