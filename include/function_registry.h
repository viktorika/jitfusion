/*
 * @Author: victorika
 * @Date: 2025-01-15 15:47:48
 * @Last Modified by: victorika
 * @Last Modified time: 2026-12-08 15:24:38
 */
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>
#include "status.h"
#include "type.h"

namespace llvm {
class Function;
class Module;
class StringRef;
class Type;
class Value;
namespace object {
class ObjectFile;
}
namespace orc {
class LLJIT;
}
}  // namespace llvm

namespace jitfusion {

class FunctionSignature;
class FunctionRegistry;
class FunctionRegistryFactory;
struct IRCodeGenContext;

enum class FunctionType : uint8_t {
  kLLVMIntrinicFunc = 1,
  kCFunc = 2,
};

constexpr const char *kCommutative = "commutative";

// Include ir_codegen_context.h to access the context in custom codegen callbacks.
using CodeGenFunc = std::function<llvm::Value *(const FunctionSignature &, const std::vector<llvm::Type *> &,
                                                const std::vector<llvm::Value *> &, IRCodeGenContext &)>;

struct FunctionStructure {
  FunctionType func_type;
  void *c_func_ptr{nullptr};
  CodeGenFunc codegen_func;
  std::function<void(llvm::Module *, llvm::Function *)> func_attr_setter{nullptr};
  // True for kCFunc registrations whose user-visible signature does NOT
  // include the trailing `void* exec_ctx` argument: the C implementation
  // still expects exec_ctx as its last parameter, but FunctionNode codegen
  // injects it automatically (pulled from the entry function's arg(1)).
  // Lets callers and AST authors write the natural N-arg signature while
  // keeping the C side ABI (N+1 args, last one is the context) unchanged.
  bool needs_exec_ctx{false};
  // Available to generated IR and the linker, not to ordinary FunctionNode calls.
  bool internal_only{false};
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
  // A duplicate name and parameter list returns Status::InvalidArgument unless
  // allow_override is true and the return type is unchanged. C and LLVM
  // intrinsic implementations may replace one another. C-to-C overrides must
  // preserve the implicit execution-context requirement. Internal entries
  // cannot be overridden. Overrides affect future compilation, not existing code.
  //
  // C functions and LLVM intrinsics may both use composite types; type.h
  // describes how a C function receives them. A parameter of kUnknown or kVoid,
  // or a return type of kUnknown, returns Status::InvalidArgument; the type
  // factories return kUnknown for invalid arguments.
  Status RegisterFunc(const FunctionSignature &func_sign, FunctionStructure func_struct, bool allow_override = false);

  // Register LLVMIntrinicFunc
  Status RegisterLLVMIntrinicFunc(const FunctionSignature &func_sign, CodeGenFunc codegen_func,
                                  bool allow_override = false);

  // Register ReadOnlyCFunc
  Status RegisterReadOnlyCFunc(const FunctionSignature &func_sign, void *c_func_ptr, bool allow_override = false);

  // Register a read-only C function for generated IR only. It cannot be called
  // through FunctionNode or overridden; the signature includes all C arguments.
  Status RegisterInternalReadOnlyCFunc(const FunctionSignature &func_sign, void *c_func_ptr);

  // Register a ReadOnlyCFunc whose C implementation takes a trailing
  // `void* exec_ctx` argument that the user-visible signature should NOT
  // expose. The user-supplied `func_sign` describes the natural N-arg
  // shape (no trailing kPtr); FunctionNode codegen automatically appends
  // the entry function's exec_ctx as the final actual argument when
  // emitting the call site. The C function itself must still accept the
  // trailing void* in its physical signature.
  // A registration conflict on either signature leaves both unchanged.
  Status RegisterReadOnlyCFuncWithExecCtx(const FunctionSignature &func_sign, void *c_func_ptr,
                                          bool allow_override = false);

  // Register a store C function. output_arg_position is the 1-based position
  // of the parameter receiving the OutputNode pointer in func_sign.
  // It must be in [1, func_sign.GetParamTypes().size()] and identify a kPtr parameter.
  // Invalid positions or parameter types return Status::InvalidArgument.
  Status RegisterStoreCFunc(const FunctionSignature &func_sign, void *c_func_ptr, uint32_t output_arg_position,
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
  // Physical C symbols only; owned entries remain valid when the registry is copied.
  std::unordered_map<std::string, FunctionStructure> symbol2cfuncstruct_;

  friend FunctionRegistryFactory;

  Status Init();
  Status RegisterCFuncWithExecCtx(const FunctionSignature &func_sign, FunctionStructure func_struct,
                                  bool allow_override);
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
