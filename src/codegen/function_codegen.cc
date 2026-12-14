/*
 * @Author: victorika
 * @Date: 2025-01-22 14:25:33
 * @Last Modified by: victorika
 * @Last Modified time: 2026-12-14 12:41:31
 */
#include <string>
#include <utility>
#include <vector>
#include "codegen.h"
#include "exec_node.h"
#include "function_registry.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/IR/Attributes.h"
#include "llvm/IR/Constants.h"
#include "llvm/IR/DerivedTypes.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/Type.h"
#include "llvm/Support/Alignment.h"
#include "llvm/Support/Casting.h"
#include "llvm/TargetParser/Triple.h"
#include "status.h"
#include "type.h"

namespace jitfusion {

namespace {

constexpr auto kSysVByValAlign = llvm::Align::Constant<8>();
constexpr unsigned kSysVArgumentRegisters = 6;
constexpr unsigned kAArch64ArgumentRegisters = 8;
using ByValArguments = llvm::SmallVector<std::pair<unsigned, llvm::Type*>, 2>;

llvm::Value* CoerceAArch64Aggregate(llvm::IRBuilder<>& builder, llvm::Value* value) {
  // Clang passes {ptr, i64} as a single [2 x i64] argument on AArch64.
  // The array keeps both words together when only one integer register is left.
  auto* word_type = builder.getInt64Ty();
  auto* data = builder.CreatePtrToInt(builder.CreateExtractValue(value, 0), word_type);
  auto* len = builder.CreateExtractValue(value, 1);
  auto* pair_type = llvm::ArrayType::get(word_type, 2);
  auto* pair = builder.CreateInsertValue(llvm::PoisonValue::get(pair_type), data, 0);
  return builder.CreateInsertValue(pair, len, 1);
}

ByValArguments LowerCAggregateArguments(IRCodeGenContext& ctx, std::vector<llvm::Type*>& types,
                                        std::vector<llvm::Value*>& values) {
  if (types.size() <= kSysVArgumentRegisters / 2) {
    return {};
  }
  const llvm::Triple target(ctx.module.getTargetTriple());
  if (!(target.isOSBinFormatELF() || target.isOSBinFormatMachO())) {
    return {};
  }
  const bool sysv = target.getArch() == llvm::Triple::x86_64 && !target.isX32();
  const bool aarch64 = target.isAArch64(64) && types.size() > kAArch64ArgumentRegisters / 2;
  if (!sysv && !aarch64) {
    return {};
  }

  ByValArguments byval_arguments;
  unsigned registers_left = sysv ? kSysVArgumentRegisters : kAArch64ArgumentRegisters;
  for (unsigned i = 0; i < types.size(); ++i) {
    auto* type = types[i];
    if (type->isIntegerTy() || type->isPointerTy()) {
      if (registers_left > 0) {
        --registers_left;
      }
      continue;
    }
    // Floats use separate registers. The only aggregates here are {ptr, i64}.
    if (!type->isStructTy()) {
      continue;
    }
    if (registers_left >= 2) {
      registers_left -= 2;
      continue;
    }

    if (aarch64) {
      if (registers_left == 1) {
        values[i] = CoerceAArch64Aggregate(ctx.builder, values[i]);
        types[i] = values[i]->getType();
      }
      // AAPCS64 leaves no integer argument registers after spilling an aggregate.
      break;
    }

    // The entire aggregate goes on the stack, leaving any remaining register free.
    llvm::IRBuilder<> entry_builder(ctx.context);
    entry_builder.SetInsertPointPastAllocas(ctx.entry_function);
    auto* copy = entry_builder.CreateAlloca(type, nullptr, "arg.byval");
    copy->setAlignment(kSysVByValAlign);
    ctx.builder.CreateAlignedStore(values[i], copy, kSysVByValAlign);
    byval_arguments.emplace_back(i, type);
    types[i] = copy->getType();
    values[i] = copy;
  }
  return byval_arguments;
}

}  // namespace

Status CodeGen::Visit(FunctionNode& function_node) {
  std::vector<ValueType> args_type_list;
  std::vector<llvm::Type*> args_llvm_type_list;
  std::vector<llvm::Value*> args_llvm_value_list;
  const auto& args_list = function_node.GetArgs();
  args_type_list.reserve(args_list.size());
  args_llvm_type_list.reserve(args_list.size());
  args_llvm_value_list.reserve(args_list.size());
  for (const auto& args : args_list) {
    args_type_list.emplace_back(args->GetReturnType());
    llvm::Value* args_value;
    JF_RETURN_NOT_OK(GetValue(args.get(), &args_value));
    args_llvm_type_list.emplace_back(args_value->getType());
    args_llvm_value_list.emplace_back(args_value);
  }

  FunctionSignature sign(function_node.GetFuncName(), args_type_list, ValueType::kUnknown);
  FunctionStructure func_struct;
  JF_RETURN_NOT_OK(ctx_.function_registry->GetFuncBySign(sign, &func_struct));

  switch (func_struct.func_type) {
    case FunctionType::kLLVMIntrinicFunc: {
      value_ = func_struct.codegen_func(sign, args_llvm_type_list, args_llvm_value_list, ctx_);
    } break;
    case FunctionType::kCFunc: {
      std::string call_symbol_name;
      if (func_struct.needs_exec_ctx) {
        llvm::Type* ptr_ty = llvm::PointerType::getUnqual(ctx_.context);
        args_llvm_type_list.emplace_back(ptr_ty);
        args_llvm_value_list.emplace_back(ctx_.entry_function->getArg(1));
        std::vector<ValueType> ctx_param_types = sign.GetParamTypes();
        ctx_param_types.emplace_back(ValueType::kPtr);
        FunctionSignature ctx_sign(sign.GetName(), std::move(ctx_param_types), sign.GetRetType());
        FunctionStructure ctx_func;
        JF_RETURN_NOT_OK(ctx_.function_registry->GetFuncBySign(ctx_sign, &ctx_func));
        if (ctx_sign.GetRetType() != sign.GetRetType() || ctx_func.func_type != FunctionType::kCFunc ||
            ctx_func.needs_exec_ctx || ctx_func.c_func_ptr != func_struct.c_func_ptr) {
          return Status::RuntimeError("inconsistent execution-context alias for function ", sign.ToString(),
                                      "; register or override both signatures through WithExecCtx");
        }
        call_symbol_name = ctx_sign.ToString();
      } else {
        call_symbol_name = sign.ToString();
      }

      llvm::Type* llvm_ret_type;
      JF_RETURN_NOT_OK(ValueTypeToLLVMType(ctx_, function_node.GetReturnType(), &llvm_ret_type));
      const auto byval_arguments = LowerCAggregateArguments(ctx_, args_llvm_type_list, args_llvm_value_list);
      llvm::FunctionType* func_type =
          llvm::FunctionType::get(llvm_ret_type, llvm::ArrayRef<llvm::Type*>(args_llvm_type_list), false);

      llvm::FunctionCallee call_func_callee = ctx_.module.getOrInsertFunction(call_symbol_name, func_type);
      auto* callee = llvm::cast<llvm::Function>(call_func_callee.getCallee());
      const bool is_void = function_node.GetReturnType() == ValueType::kVoid;
      auto* call = ctx_.builder.CreateCall(call_func_callee, args_llvm_value_list,
                                           is_void ? "" : "call_" + function_node.GetFuncName());
      // ABI attributes must agree on the declaration and every call site.
      for (const auto& [index, type] : byval_arguments) {
        const auto byval = llvm::Attribute::getWithByValType(ctx_.context, type);
        const auto alignment = llvm::Attribute::getWithAlignment(ctx_.context, kSysVByValAlign);
        callee->addParamAttr(index, byval);
        callee->addParamAttr(index, alignment);
        call->addParamAttr(index, byval);
        call->addParamAttr(index, alignment);
      }
      for (unsigned i = 0; i < args_type_list.size(); ++i) {
        const auto attr = GetIntegerArgumentABIExtension(args_type_list[i]);
        if (attr != llvm::Attribute::None) {
          callee->addParamAttr(i, attr);
          call->addParamAttr(i, attr);
        }
      }
      const auto ret_attr = GetIntegerReturnABIExtension(ctx_.module, function_node.GetReturnType());
      if (ret_attr != llvm::Attribute::None) {
        callee->addRetAttr(ret_attr);
        call->addRetAttr(ret_attr);
      }
      value_ = is_void ? nullptr : call;
    } break;
    default:
      return Status::NotImplemented("[internal] unsupported function type in codegen (compiler bug)");
  }

  return Status::OK();
}

}  // namespace jitfusion
