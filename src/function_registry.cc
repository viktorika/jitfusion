/*
 * @Author: victorika
 * @Date: 2025-01-15 14:26:36
 * @Last Modified by: victorika
 * @Last Modified time: 2026-12-08 15:25:23
 */
#include "function_registry.h"
#include <type_traits>
#include "function/function_init.h"
#include "llvm/ADT/StringSet.h"
#include "llvm/ExecutionEngine/JITSymbol.h"
#include "llvm/ExecutionEngine/Orc/LLJIT.h"
#include "llvm/IR/Attributes.h"
#include "llvm/IR/Function.h"
#include "llvm/IR/Module.h"
#include "llvm/Object/ObjectFile.h"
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
  if (!allow_override && signature2funcstruct_.find(func_sign) != signature2funcstruct_.end()) {
    return Status::InvalidArgument("function ", func_sign.ToString(),
                                   " is already registered; pass allow_override=true to overwrite");
  }
  signature2funcstruct_[func_sign] = std::move(func_struct);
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

Status FunctionRegistry::RegisterReadOnlyCFuncWithExecCtx(const FunctionSignature& func_sign, void* c_func_ptr,
                                                          bool allow_override) {
  if (nullptr == c_func_ptr) {
    return Status::InvalidArgument("c_func_ptr is nullptr");
  }
  // Modern user-visible signature: no trailing kPtr; codegen auto-injects
  // exec_ctx when emitting the call so the C ABI (N+1 args) is preserved.
  {
    FunctionStructure func_struct;
    func_struct.func_type = FunctionType::kCFunc;
    func_struct.c_func_ptr = c_func_ptr;
    func_struct.func_attr_setter = ReadOnlyFunctionAttributeSetter;
    func_struct.needs_exec_ctx = true;
    JF_RETURN_NOT_OK(RegisterFunc(func_sign, std::move(func_struct), allow_override));
  }
  // Legacy compatibility signature: with trailing kPtr; behaves exactly
  // like the old RegisterReadOnlyCFunc registration. Existing callers
  // (AST builders that still create an ExecContextNode tail arg, or
  // athena DSL code using `EXEC_CTX`) keep working unchanged.
  std::vector<ValueType> legacy_params = func_sign.GetParamTypes();
  legacy_params.emplace_back(ValueType::kPtr);
  FunctionSignature legacy_sign(func_sign.GetName(), std::move(legacy_params), func_sign.GetRetType());
  FunctionStructure legacy_struct;
  legacy_struct.func_type = FunctionType::kCFunc;
  legacy_struct.c_func_ptr = c_func_ptr;
  legacy_struct.func_attr_setter = ReadOnlyFunctionAttributeSetter;
  legacy_struct.needs_exec_ctx = false;
  return RegisterFunc(legacy_sign, std::move(legacy_struct), allow_override);
}

Status FunctionRegistry::RegisterStoreCFunc(const FunctionSignature& func_sign, void* c_func_ptr,
                                            uint32_t output_arg_position, bool allow_override) {
  if (nullptr == c_func_ptr) {
    return Status::InvalidArgument("c_func_ptr is nullptr");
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
  if (nullptr == c_func_ptr) {
    return Status::InvalidArgument("c_func_ptr is nullptr");
  }
  // Modern user-visible signature: no trailing kPtr; codegen auto-injects.
  {
    FunctionStructure func_struct;
    func_struct.func_type = FunctionType::kCFunc;
    func_struct.c_func_ptr = c_func_ptr;
    func_struct.func_attr_setter = CommutantFunctionAttributeSetter;
    func_struct.needs_exec_ctx = true;
    JF_RETURN_NOT_OK(RegisterFunc(func_sign, std::move(func_struct), allow_override));
  }
  // Legacy compatibility signature: with trailing kPtr; identical to the
  // old RegisterCommutativeCFunc registration so existing AST/DSL code
  // that still passes ExecContextNode keeps resolving.
  std::vector<ValueType> legacy_params = func_sign.GetParamTypes();
  legacy_params.emplace_back(ValueType::kPtr);
  FunctionSignature legacy_sign(func_sign.GetName(), std::move(legacy_params), func_sign.GetRetType());
  FunctionStructure legacy_struct;
  legacy_struct.func_type = FunctionType::kCFunc;
  legacy_struct.c_func_ptr = c_func_ptr;
  legacy_struct.func_attr_setter = CommutantFunctionAttributeSetter;
  legacy_struct.needs_exec_ctx = false;
  return RegisterFunc(legacy_sign, std::move(legacy_struct), allow_override);
}

Status FunctionRegistry::GetFuncBySign(FunctionSignature& func_sign, FunctionStructure* func_struct) const {
  auto iter = signature2funcstruct_.find(func_sign);
  if (iter == signature2funcstruct_.end()) {
    return Status::RuntimeError("function ", func_sign.ToString(), " not found");
  }
  func_sign.SetRetType(iter->first.GetRetType());
  *func_struct = iter->second;
  return Status::OK();
}

Status FunctionRegistry::SetCFuncAttr(llvm::Module* m) {
  for (const auto& [sign, fc] : signature2funcstruct_) {
    if (FunctionType::kLLVMIntrinicFunc == fc.func_type) {
      continue;
    }
    if (fc.needs_exec_ctx) {
      continue;
    }
    auto* func = m->getFunction(sign.ToString());
    if (func == nullptr) {
      continue;
    }
    if (fc.func_attr_setter) {
      fc.func_attr_setter(m, func);
    }
  }
  return Status::OK();
}

Status FunctionRegistry::MappingToJIT(llvm::orc::LLJIT* jit) {
  return MappingToJIT(jit, [](llvm::StringRef) { return true; });
}

Status FunctionRegistry::MappingToJIT(llvm::orc::LLJIT* jit, const llvm::Module& module) {
  return MappingToJIT(jit, [&module](llvm::StringRef name) {
    const auto* function = module.getFunction(name);
    return function != nullptr && function->isDeclaration() && !function->use_empty();
  });
}

Status FunctionRegistry::MappingToJIT(llvm::orc::LLJIT* jit, const llvm::object::ObjectFile& object) {
  llvm::StringSet<> undefined_symbols;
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
    undefined_symbols.insert(*name);
  }
  return MappingToJIT(
      jit, [&undefined_symbols, jit](llvm::StringRef name) { return undefined_symbols.contains(jit->mangle(name)); });
}

Status FunctionRegistry::MappingToJIT(llvm::orc::LLJIT* jit, const std::function<bool(llvm::StringRef)>& is_required) {
  auto symbols = llvm::orc::SymbolMap();
  llvm::orc::MangleAndInterner mangle(jit->getExecutionSession(), jit->getDataLayout());
  auto& mainjd = jit->getMainJITDylib();
  for (const auto& [sign, fc] : signature2funcstruct_) {
    if (FunctionType::kLLVMIntrinicFunc == fc.func_type) {
      continue;
    }
    if (fc.needs_exec_ctx) {
      continue;
    }
    auto name = sign.ToString();
    // Filter before interning so unused names do not stay in the JIT's symbol pool.
    if (!is_required(name)) {
      continue;
    }
    auto function_a_address = llvm::orc::ExecutorAddr::fromPtr(fc.c_func_ptr);
    symbols.try_emplace(mangle(name), function_a_address, llvm::JITSymbolFlags::Exported);
  }
  if (symbols.empty()) {
    return Status::OK();
  }
  if (auto err = mainjd.define(absoluteSymbols(std::move(symbols)))) {
    return Status::RuntimeError("Failed to define symbol in JIT: ", llvm::toString(std::move(err)));
  }
  return Status::OK();
}

Status FunctionRegistry::Init() {
  JF_RETURN_NOT_OK(InitMathInternalFunc(this));
  JF_RETURN_NOT_OK(InitStringInternalFunc(this));
  JF_RETURN_NOT_OK(InitListInternalFunc(this));
  return Status::OK();
}

}  // namespace jitfusion
