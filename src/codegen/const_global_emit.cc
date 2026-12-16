/*
 * @Author: victorika
 * @Date: 2026-05-07 14:19:55
 * @Last Modified by: victorika
 * @Last Modified time: 2026-05-07 14:25:09
 */
#include "codegen/const_global_emit.h"

#include <cstdint>
#include <type_traits>
#include "ir_codegen_context.h"
#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/IR/Constants.h"
#include "llvm/IR/DataLayout.h"
#include "llvm/IR/DerivedTypes.h"
#include "llvm/IR/GlobalValue.h"
#include "llvm/IR/GlobalVariable.h"
#include "llvm/IR/Module.h"
#include "llvm/IR/Type.h"

namespace jitfusion {

namespace {

llvm::GlobalVariable *CreatePrivateGlobal(llvm::Module &m, llvm::Constant *init, llvm::StringRef name_hint,
                                          unsigned alignment) {
  // Avoid passing std::optional across the LLVM library ABI.
  auto *gv =
      new llvm::GlobalVariable(init->getType(), /*isConstant=*/true, llvm::GlobalValue::PrivateLinkage, init, name_hint,
                               llvm::GlobalVariable::NotThreadLocal, m.getDataLayout().getDefaultGlobalsAddressSpace());
  m.insertGlobalVariable(gv);
  gv->setUnnamedAddr(llvm::GlobalValue::UnnamedAddr::Global);
  if (alignment > 0) {
    gv->setAlignment(llvm::Align(alignment));
  }
  return gv;
}

llvm::Constant *AnchorArrayInGlobal(IRCodeGenContext &ctx, llvm::Constant *init, std::size_t alignment) {
  auto *gv = CreatePrivateGlobal(ctx.module, init, "jf.arr", static_cast<unsigned>(alignment == 0 ? 1 : alignment));
  auto *i32_ty = llvm::Type::getInt32Ty(ctx.context);
  return llvm::ConstantExpr::getInBoundsGetElementPtr(
      gv->getValueType(), gv,
      llvm::ArrayRef<llvm::Constant *>{llvm::ConstantInt::get(i32_ty, 0), llvm::ConstantInt::get(i32_ty, 0)});
}

llvm::Constant *NullIfEmpty(IRCodeGenContext &ctx, std::size_t n) {
  if (n == 0) {
    return llvm::ConstantPointerNull::get(llvm::PointerType::getUnqual(ctx.context));
  }
  return nullptr;
}

struct MakeListVisitor {
  explicit MakeListVisitor(IRCodeGenContext &ctx) : ctx_(ctx) {}

  IRCodeGenContext &ctx_;

  llvm::Constant *operator()(const std::vector<std::string> &list) const {
    if (list.empty()) {
      auto *ptr_ty = llvm::PointerType::getUnqual(ctx_.context);
      return BuildPtrLenStructConstant(ctx_, ctx_.complex_type.stringlist_type, llvm::ConstantPointerNull::get(ptr_ty),
                                       0U);
    }

    auto *elem_struct_ty = ctx_.complex_type.string_type;
    std::vector<llvm::Constant *> elems;
    elems.reserve(list.size());
    for (const auto &s : list) {
      llvm::Constant *payload_ptr = EmitStringPayloadGlobal(ctx_, s);
      elems.emplace_back(BuildPtrLenStructConstant(ctx_, elem_struct_ty, payload_ptr, s.size()));
    }
    auto *arr_ty = llvm::ArrayType::get(elem_struct_ty, elems.size());
    auto *arr_init = llvm::ConstantArray::get(arr_ty, elems);
    auto *gv = CreatePrivateGlobal(ctx_.module, arr_init, "jf.strlist", alignof(void *));
    auto *i32_ty = llvm::Type::getInt32Ty(ctx_.context);
    auto *gep = llvm::ConstantExpr::getInBoundsGetElementPtr(
        arr_ty, gv,
        llvm::ArrayRef<llvm::Constant *>{llvm::ConstantInt::get(i32_ty, 0), llvm::ConstantInt::get(i32_ty, 0)});
    return BuildPtrLenStructConstant(ctx_, ctx_.complex_type.stringlist_type, gep, list.size());
  }

  template <typename ElemType>
  llvm::Constant *CreateNumberList(const std::vector<ElemType> &list, llvm::StructType *struct_type) const {
    llvm::Constant *data_ptr =
        EmitTypedArrayGlobal(ctx_, llvm::ArrayRef<ElemType>(list.data(), list.size()), alignof(ElemType));
    return BuildPtrLenStructConstant(ctx_, struct_type, data_ptr, list.size());
  }

  llvm::Constant *operator()(const std::vector<uint8_t> &list) const {
    return CreateNumberList(list, ctx_.complex_type.u8list_type);
  }
  llvm::Constant *operator()(const std::vector<uint16_t> &list) const {
    return CreateNumberList(list, ctx_.complex_type.u16list_type);
  }
  llvm::Constant *operator()(const std::vector<uint32_t> &list) const {
    return CreateNumberList(list, ctx_.complex_type.u32list_type);
  }
  llvm::Constant *operator()(const std::vector<uint64_t> &list) const {
    return CreateNumberList(list, ctx_.complex_type.u64list_type);
  }
  llvm::Constant *operator()(const std::vector<int8_t> &list) const {
    return CreateNumberList(list, ctx_.complex_type.i8list_type);
  }
  llvm::Constant *operator()(const std::vector<int16_t> &list) const {
    return CreateNumberList(list, ctx_.complex_type.i16list_type);
  }
  llvm::Constant *operator()(const std::vector<int32_t> &list) const {
    return CreateNumberList(list, ctx_.complex_type.i32list_type);
  }
  llvm::Constant *operator()(const std::vector<int64_t> &list) const {
    return CreateNumberList(list, ctx_.complex_type.i64list_type);
  }
  llvm::Constant *operator()(const std::vector<float> &list) const {
    return CreateNumberList(list, ctx_.complex_type.f32list_type);
  }
  llvm::Constant *operator()(const std::vector<double> &list) const {
    return CreateNumberList(list, ctx_.complex_type.f64list_type);
  }
};

}  // namespace

llvm::Constant *EmitConstantList(IRCodeGenContext &ctx, const ConstantListValueType &list) {
  return std::visit(MakeListVisitor(ctx), list);
}

llvm::Constant *EmitStringPayloadGlobal(IRCodeGenContext &ctx, const std::string &s) {
  auto *ptr_ty = llvm::PointerType::getUnqual(ctx.context);
  if (s.empty()) {
    return llvm::ConstantPointerNull::get(ptr_ty);
  }

  auto *init = llvm::ConstantDataArray::get(
      ctx.context, llvm::ArrayRef<uint8_t>(reinterpret_cast<const uint8_t *>(s.data()), s.size()));
  auto *gv = CreatePrivateGlobal(ctx.module, init, "jf.str", /*alignment=*/1);
  auto *gep = llvm::ConstantExpr::getInBoundsGetElementPtr(
      gv->getValueType(), gv,
      llvm::ArrayRef<llvm::Constant *>{llvm::ConstantInt::get(llvm::Type::getInt32Ty(ctx.context), 0),
                                       llvm::ConstantInt::get(llvm::Type::getInt32Ty(ctx.context), 0)});
  return gep;
}

template <typename ElemT>
llvm::Constant *EmitTypedArrayGlobal(IRCodeGenContext &ctx, llvm::ArrayRef<ElemT> data, std::size_t alignment) {
  static_assert(std::is_same_v<ElemT, std::uint8_t> || std::is_same_v<ElemT, std::uint16_t> ||
                    std::is_same_v<ElemT, std::uint32_t> || std::is_same_v<ElemT, std::uint64_t> ||
                    std::is_same_v<ElemT, std::int8_t> || std::is_same_v<ElemT, std::int16_t> ||
                    std::is_same_v<ElemT, std::int32_t> || std::is_same_v<ElemT, std::int64_t> ||
                    std::is_same_v<ElemT, float> || std::is_same_v<ElemT, double>,
                "EmitTypedArrayGlobal<ElemT>: ElemT must match one of the "
                "ConstantDataArray::get<T>() specializations (i8/i16/i32/i64 integer "
                "widths, signed or unsigned, plus float/double).");

  if (auto *null_c = NullIfEmpty(ctx, data.size())) {
    return null_c;
  }
  auto *init = llvm::ConstantDataArray::get(ctx.context, data);
  return AnchorArrayInGlobal(ctx, init, alignment);
}

template llvm::Constant *EmitTypedArrayGlobal<std::uint8_t>(IRCodeGenContext &, llvm::ArrayRef<std::uint8_t>,
                                                            std::size_t);
template llvm::Constant *EmitTypedArrayGlobal<std::uint16_t>(IRCodeGenContext &, llvm::ArrayRef<std::uint16_t>,
                                                             std::size_t);
template llvm::Constant *EmitTypedArrayGlobal<std::uint32_t>(IRCodeGenContext &, llvm::ArrayRef<std::uint32_t>,
                                                             std::size_t);
template llvm::Constant *EmitTypedArrayGlobal<std::uint64_t>(IRCodeGenContext &, llvm::ArrayRef<std::uint64_t>,
                                                             std::size_t);
template llvm::Constant *EmitTypedArrayGlobal<std::int8_t>(IRCodeGenContext &, llvm::ArrayRef<std::int8_t>,
                                                           std::size_t);
template llvm::Constant *EmitTypedArrayGlobal<std::int16_t>(IRCodeGenContext &, llvm::ArrayRef<std::int16_t>,
                                                            std::size_t);
template llvm::Constant *EmitTypedArrayGlobal<std::int32_t>(IRCodeGenContext &, llvm::ArrayRef<std::int32_t>,
                                                            std::size_t);
template llvm::Constant *EmitTypedArrayGlobal<std::int64_t>(IRCodeGenContext &, llvm::ArrayRef<std::int64_t>,
                                                            std::size_t);
template llvm::Constant *EmitTypedArrayGlobal<float>(IRCodeGenContext &, llvm::ArrayRef<float>, std::size_t);
template llvm::Constant *EmitTypedArrayGlobal<double>(IRCodeGenContext &, llvm::ArrayRef<double>, std::size_t);

llvm::Constant *BuildPtrLenStructConstant(IRCodeGenContext &ctx, llvm::StructType *struct_type,
                                          llvm::Constant *data_ptr, uint64_t len) {
  auto *i64_ty = llvm::Type::getInt64Ty(ctx.context);
  auto *len_c = llvm::ConstantInt::get(i64_ty, len, /*isSigned=*/false);
  assert(struct_type->getNumElements() == 2 && "PtrLen struct must have exactly 2 fields");
  return llvm::ConstantStruct::get(struct_type, {data_ptr, len_c});
}

}  // namespace jitfusion
