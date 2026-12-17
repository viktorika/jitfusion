/*
 * @Author: victorika
 * @Date: 2025-01-15 14:26:36
 * @Last Modified by: victorika
 * @Last Modified time: 2026-12-11 14:56:30
 */
#include "function_registry.h"
#include <cstddef>
#include <cstdint>
#include <functional>
#include <sstream>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>
#include "function/function_init.h"
#include "llvm/ExecutionEngine/JITSymbol.h"
#include "llvm/ExecutionEngine/Orc/Core.h"
#include "llvm/ExecutionEngine/Orc/LLJIT.h"
#include "llvm/ExecutionEngine/Orc/Mangling.h"
#include "llvm/ExecutionEngine/Orc/Shared/ExecutorAddress.h"
#include "llvm/IR/Attributes.h"
#include "llvm/IR/Function.h"
#include "llvm/IR/Module.h"
#include "llvm/Object/ObjectFile.h"
#include "llvm/Object/SymbolicFile.h"
#include "llvm/Support/Error.h"
#include "status.h"
#include "type.h"

namespace jitfusion {

namespace {
#define HASH_ROTL32(x, r) (((x) << (r)) | ((x) >> (32 - (r))))

template <typename SizeT>
inline void hash_combine_impl(SizeT& seed, SizeT value) {
  if constexpr (std::is_same_v<SizeT, uint32_t>) {
    const uint32_t c1 = 0xcc9e2d51;
    const uint32_t c2 = 0x1b873593;

    value *= c1;
    value = HASH_ROTL32(value, 15);
    value *= c2;

    seed ^= value;
    seed = HASH_ROTL32(seed, 13);
    seed = seed * 5 + 0xe6546b64;
  } else {
    seed ^= value + 0x9e3779b9 + (seed << 6) + (seed >> 2);
  }
}

template <class T>
inline void hash_combine(std::size_t& seed, T const& v) {
  std::hash<T> hasher;
  return hash_combine_impl(seed, hasher(v));
}

inline void ReadOnlyFunctionAttributeSetter(llvm::Module* /*m*/, llvm::Function* f) {
  f->setOnlyReadsMemory();
  f->setDoesNotThrow();
}

inline void CommutantFunctionAttributeSetter(llvm::Module* m, llvm::Function* f) {
  ReadOnlyFunctionAttributeSetter(m, f);
  f->addFnAttr(kCommutative);
}

struct StoreFunctionSetter {
  uint32_t output_arg_position;
  void operator()(llvm::Module* /*m*/, llvm::Function* f) const {
    f->setDoesNotThrow();
    f->addAttributeAtIndex(output_arg_position, llvm::Attribute::get(f->getContext(), llvm::Attribute::NoAlias));
    f->addAttributeAtIndex(output_arg_position, llvm::Attribute::get(f->getContext(), llvm::Attribute::NoCapture));
    f->setOnlyAccessesArgMemory();
  }
};

Status DefineSymbols(llvm::orc::LLJIT* jit, llvm::orc::SymbolMap symbols) {
  if (symbols.empty()) {
    return Status::OK();
  }
  if (auto err = jit->getMainJITDylib().define(absoluteSymbols(std::move(symbols)))) {
    return Status::RuntimeError("Failed to define symbol in JIT: ", llvm::toString(std::move(err)));
  }
  return Status::OK();
}

Status CheckOverride(const FunctionSignature& sign, const FunctionStructure& replacement,
                     const FunctionSignature& existing_sign, const FunctionStructure& existing, bool allow_override) {
  if (!allow_override) {
    return Status::InvalidArgument("function ", sign.ToString(),
                                   " is already registered; pass allow_override=true to overwrite");
  }
  if (existing_sign.GetRetType() != sign.GetRetType()) {
    return Status::InvalidArgument("cannot override function ", sign.ToString(), ": return type must remain ",
                                   TypeHelper::TypeToString(existing_sign.GetRetType()), " (got ",
                                   TypeHelper::TypeToString(sign.GetRetType()), ")");
  }
  if (existing.internal_only) {
    return Status::InvalidArgument("cannot override internal function ", sign.ToString());
  }
  if (existing.func_type == FunctionType::kCFunc && replacement.func_type == FunctionType::kCFunc &&
      existing.needs_exec_ctx != replacement.needs_exec_ctx) {
    return Status::InvalidArgument("cannot override function ", sign.ToString(),
                                   ": implicit execution-context requirement must remain unchanged");
  }
  return Status::OK();
}

}  // namespace

bool FunctionSignature::operator==(const FunctionSignature& other) const {
  if (param_types_.size() != other.param_types_.size() || func_name_ != other.func_name_) {
    return false;
  }
  for (std::size_t idx = 0; idx < param_types_.size(); idx++) {
    if (param_types_[idx] != other.param_types_[idx]) {
      return false;
    }
  }
  return true;
}

std::size_t FunctionSignature::Hash() const {
  constexpr std::size_t kSeedValue = 17;
  std::size_t result = kSeedValue;
  hash_combine(result, func_name_);
  for (const auto& param_type : param_types_) {
    hash_combine(result, static_cast<std::size_t>(param_type));
  }
  return result;
}

void FunctionSignature::SetRetType(ValueType ret_type) { ret_type_ = ret_type; }

std::string FunctionSignature::ToString() const {
  std::stringstream s;
  s << func_name_ << "(";
  for (std::size_t i = 0; i < param_types_.size(); i++) {
    if (i > 0) {
      s << ", ";
    }
    s << TypeHelper::TypeToString(param_types_[i]);
  }
  s << ")";
  return s.str();
}

Status FunctionRegistry::RegisterFunc(const FunctionSignature& func_sign, FunctionStructure func_struct,
                                      bool allow_override) {
  if (FunctionType::kLLVMIntrinicFunc == func_struct.func_type && !func_struct.codegen_func) {
    return Status::InvalidArgument("llvm instrinic function must supply codegen function");
  }
  if (FunctionType::kCFunc == func_struct.func_type && nullptr == func_struct.c_func_ptr) {
    return Status::InvalidArgument("c function must supply the c function address");
  }
  auto [iter, inserted] = signature2funcstruct_.try_emplace(func_sign, std::move(func_struct));
  if (!inserted) {
    JF_RETURN_NOT_OK(CheckOverride(func_sign, func_struct, iter->first, iter->second, allow_override));
    iter->second = std::move(func_struct);
  }
  const auto& registered = iter->second;
  if (registered.func_type == FunctionType::kCFunc && !registered.needs_exec_ctx) {
    symbol2cfuncstruct_.insert_or_assign(iter->first.ToString(), registered);
  } else if (!inserted) {
    symbol2cfuncstruct_.erase(iter->first.ToString());
  }
  return Status::OK();
}

Status FunctionRegistry::RegisterLLVMIntrinicFunc(const FunctionSignature& func_sign, CodeGenFunc codegen_func,
                                                  bool allow_override) {
  if (nullptr == codegen_func) {
    return Status::InvalidArgument("codegen function is nullptr");
  }
  FunctionStructure func_struct;
  func_struct.func_type = FunctionType::kLLVMIntrinicFunc;
  func_struct.codegen_func = std::move(codegen_func);
  return RegisterFunc(func_sign, std::move(func_struct), allow_override);
}

Status FunctionRegistry::RegisterReadOnlyCFunc(const FunctionSignature& func_sign, void* c_func_ptr,
                                               bool allow_override) {
  if (nullptr == c_func_ptr) {
    return Status::InvalidArgument("c_func_ptr is nullptr");
  }
  FunctionStructure func_struct;
  func_struct.func_type = FunctionType::kCFunc;
  func_struct.c_func_ptr = c_func_ptr;
  func_struct.func_attr_setter = ReadOnlyFunctionAttributeSetter;
  return RegisterFunc(func_sign, std::move(func_struct), allow_override);
}

Status FunctionRegistry::RegisterInternalReadOnlyCFunc(const FunctionSignature& func_sign, void* c_func_ptr) {
  FunctionStructure func_struct;
  func_struct.func_type = FunctionType::kCFunc;
  func_struct.c_func_ptr = c_func_ptr;
  func_struct.func_attr_setter = ReadOnlyFunctionAttributeSetter;
  func_struct.internal_only = true;
  return RegisterFunc(func_sign, std::move(func_struct));
}

Status FunctionRegistry::RegisterReadOnlyCFuncWithExecCtx(const FunctionSignature& func_sign, void* c_func_ptr,
                                                          bool allow_override) {
  FunctionStructure func_struct;
  func_struct.func_type = FunctionType::kCFunc;
  func_struct.c_func_ptr = c_func_ptr;
  func_struct.func_attr_setter = ReadOnlyFunctionAttributeSetter;
  return RegisterCFuncWithExecCtx(func_sign, std::move(func_struct), allow_override);
}

Status FunctionRegistry::RegisterCFuncWithExecCtx(const FunctionSignature& func_sign, FunctionStructure func_struct,
                                                  bool allow_override) {
  if (nullptr == func_struct.c_func_ptr) {
    return Status::InvalidArgument("c_func_ptr is nullptr");
  }
  // Keep an explicit-context alias for existing AST and DSL callers.
  std::vector<ValueType> legacy_params = func_sign.GetParamTypes();
  legacy_params.emplace_back(ValueType::kPtr);
  FunctionSignature legacy_sign(func_sign.GetName(), std::move(legacy_params), func_sign.GetRetType());

  func_struct.needs_exec_ctx = true;
  auto legacy_struct = func_struct;
  legacy_struct.needs_exec_ctx = false;
  // Check both signatures before committing either registration.
  const auto check = [&](const FunctionSignature& sign, const FunctionStructure& replacement) {
    auto iter = signature2funcstruct_.find(sign);
    return iter == signature2funcstruct_.end()
               ? Status::OK()
               : CheckOverride(sign, replacement, iter->first, iter->second, allow_override);
  };
  JF_RETURN_NOT_OK(check(func_sign, func_struct));
  JF_RETURN_NOT_OK(check(legacy_sign, legacy_struct));
  JF_RETURN_NOT_OK(RegisterFunc(func_sign, std::move(func_struct), allow_override));
  return RegisterFunc(legacy_sign, std::move(legacy_struct), allow_override);
}

Status FunctionRegistry::RegisterStoreCFunc(const FunctionSignature& func_sign, void* c_func_ptr,
                                            uint32_t output_arg_position, bool allow_override) {
  if (nullptr == c_func_ptr) {
    return Status::InvalidArgument("c_func_ptr is nullptr");
  }
  const auto& param_types = func_sign.GetParamTypes();
  if (output_arg_position == 0 || output_arg_position > param_types.size()) {
    return Status::InvalidArgument("output_arg_position must be in [1, ", param_types.size(), "] for function ",
                                   func_sign.ToString());
  }
  if (param_types[output_arg_position - 1] != ValueType::kPtr) {
    return Status::InvalidArgument("output_arg_position must identify a pointer parameter in function ",
                                   func_sign.ToString());
  }
  FunctionStructure func_struct;
  func_struct.func_type = FunctionType::kCFunc;
  func_struct.c_func_ptr = c_func_ptr;
  func_struct.func_attr_setter = StoreFunctionSetter{output_arg_position};
  return RegisterFunc(func_sign, std::move(func_struct), allow_override);
}

Status FunctionRegistry::RegisterCommutativeCFunc(const FunctionSignature& func_sign, void* c_func_ptr,
                                                  bool allow_override) {
  if (nullptr == c_func_ptr) {
    return Status::InvalidArgument("c_func_ptr is nullptr");
  }
  FunctionStructure func_struct;
  func_struct.func_type = FunctionType::kCFunc;
  func_struct.c_func_ptr = c_func_ptr;
  func_struct.func_attr_setter = CommutantFunctionAttributeSetter;
  return RegisterFunc(func_sign, std::move(func_struct), allow_override);
}

Status FunctionRegistry::RegisterCommutativeCFuncWithExecCtx(const FunctionSignature& func_sign, void* c_func_ptr,
                                                             bool allow_override) {
  FunctionStructure func_struct;
  func_struct.func_type = FunctionType::kCFunc;
  func_struct.c_func_ptr = c_func_ptr;
  func_struct.func_attr_setter = CommutantFunctionAttributeSetter;
  return RegisterCFuncWithExecCtx(func_sign, std::move(func_struct), allow_override);
}

Status FunctionRegistry::GetFuncBySign(FunctionSignature& func_sign, FunctionStructure* func_struct) const {
  auto iter = signature2funcstruct_.find(func_sign);
  if (iter == signature2funcstruct_.end() || iter->second.internal_only) {
    return Status::RuntimeError("function ", func_sign.ToString(), " not found");
  }
  func_sign.SetRetType(iter->first.GetRetType());
  *func_struct = iter->second;
  return Status::OK();
}

Status FunctionRegistry::SetCFuncAttr(llvm::Module* m) {
  for (auto& func : *m) {
    if (!func.isDeclaration()) {
      continue;
    }
    auto iter = symbol2cfuncstruct_.find(func.getName().str());
    if (iter != symbol2cfuncstruct_.end() && iter->second.func_attr_setter) {
      iter->second.func_attr_setter(m, &func);
    }
  }
  return Status::OK();
}

Status FunctionRegistry::MappingToJIT(llvm::orc::LLJIT* jit) {
  llvm::orc::SymbolMap symbols;
  llvm::orc::MangleAndInterner mangle(jit->getExecutionSession(), jit->getDataLayout());
  for (const auto& [name, fc] : symbol2cfuncstruct_) {
    symbols.try_emplace(mangle(name), llvm::orc::ExecutorAddr::fromPtr(fc.c_func_ptr), llvm::JITSymbolFlags::Exported);
  }
  return DefineSymbols(jit, std::move(symbols));
}

Status FunctionRegistry::MappingToJIT(llvm::orc::LLJIT* jit, const llvm::Module& module) {
  llvm::orc::SymbolMap symbols;
  llvm::orc::MangleAndInterner mangle(jit->getExecutionSession(), jit->getDataLayout());
  for (const auto& func : module) {
    if (!func.isDeclaration() || func.use_empty()) {
      continue;
    }
    auto iter = symbol2cfuncstruct_.find(func.getName().str());
    if (iter != symbol2cfuncstruct_.end()) {
      symbols.try_emplace(mangle(func.getName()), llvm::orc::ExecutorAddr::fromPtr(iter->second.c_func_ptr),
                          llvm::JITSymbolFlags::Exported);
    }
  }
  return DefineSymbols(jit, std::move(symbols));
}

Status FunctionRegistry::MappingToJIT(llvm::orc::LLJIT* jit, const llvm::object::ObjectFile& object) {
  llvm::orc::SymbolMap symbols;
  const char prefix = jit->getDataLayout().getGlobalPrefix();
  for (const auto& symbol : object.symbols()) {
    auto flags = symbol.getFlags();
    if (!flags) {
      return Status::RuntimeError("LoadCompiled: failed to read object symbol flags: ",
                                  llvm::toString(flags.takeError()));
    }
    if ((*flags & llvm::object::BasicSymbolRef::SF_Undefined) == 0) {
      continue;
    }
    auto name = symbol.getName();
    if (!name) {
      return Status::RuntimeError("LoadCompiled: failed to read object symbol name: ",
                                  llvm::toString(name.takeError()));
    }
    // Object names are already mangled; strip the target prefix for registry lookup.
    llvm::StringRef lookup_name = *name;
    if (prefix != '\0') {
      if (lookup_name.empty() || lookup_name.front() != prefix) {
        continue;
      }
      lookup_name = lookup_name.drop_front();
    }
    auto iter = symbol2cfuncstruct_.find(lookup_name.str());
    if (iter != symbol2cfuncstruct_.end()) {
      symbols.try_emplace(jit->getExecutionSession().intern(*name),
                          llvm::orc::ExecutorAddr::fromPtr(iter->second.c_func_ptr), llvm::JITSymbolFlags::Exported);
    }
  }
  return DefineSymbols(jit, std::move(symbols));
}

Status FunctionRegistry::Init() {
  JF_RETURN_NOT_OK(InitMathInternalFunc(this));
  JF_RETURN_NOT_OK(InitStringInternalFunc(this));
  JF_RETURN_NOT_OK(InitListInternalFunc(this));
  return Status::OK();
}

}  // namespace jitfusion
