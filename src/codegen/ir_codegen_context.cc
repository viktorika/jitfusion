/*
 * @Author: victorika
 * @Date: 2026-12-09 11:33:42
 * @Last Modified by:   victorika
 * @Last Modified time: 2026-12-09 11:33:42
 */
#include "ir_codegen_context.h"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <type_traits>
#include "codegen/const_global_emit.h"

namespace jitfusion {

namespace {

template <typename T>
auto FloatingBits(const T &value) {
  std::conditional_t<std::is_same_v<T, float>, uint32_t, uint64_t> bits;
  static_assert(sizeof(bits) == sizeof(value));
  std::memcpy(&bits, &value, sizeof(bits));
  return bits;
}

}  // namespace

IRCodeGenContext::IRCodeGenContext(llvm::LLVMContext &context, llvm::Module &module, llvm::IRBuilder<> &builder,
                                   llvm::Function *entry_function, LLVMStructType complex_type,
                                   const std::unique_ptr<FunctionRegistry> &function_registry)
    : context(context),
      module(module),
      builder(builder),
      entry_function(entry_function),
      complex_type(complex_type),
      function_registry(function_registry) {}

bool IRCodeGenContext::ConstantListValueLess::operator()(const ConstantListValueType &left,
                                                         const ConstantListValueType &right) const {
  if (left.index() != right.index()) {
    return left.index() < right.index();
  }
  return std::visit(
      [&right](const auto &left_list) {
        using List = std::decay_t<decltype(left_list)>;
        const auto &right_list = std::get<List>(right);
        if constexpr (std::is_floating_point_v<typename List::value_type>) {
          // Cache identity must distinguish signed zeros and NaN payloads.
          return std::lexicographical_compare(
              left_list.begin(), left_list.end(), right_list.begin(), right_list.end(),
              [](const auto &a, const auto &b) { return FloatingBits(a) < FloatingBits(b); });
        } else {
          return left_list < right_list;
        }
      },
      left);
}

llvm::Value *IRCodeGenContext::GetOrCreateConstantList(const ConstantListValueType &list) {
  if (auto it = const_list_cache_.find(list); it != const_list_cache_.end()) {
    return it->second;
  }
  auto *value = EmitConstantList(*this, list);
  const_list_cache_.emplace(list, value);
  return value;
}

llvm::Constant *IRCodeGenContext::GetOrCreateStringPayload(const std::string &value) {
  if (value.empty()) {
    return EmitStringPayloadGlobal(*this, value);
  }
  if (auto it = const_string_cache_.find(value); it != const_string_cache_.end()) {
    return it->second;
  }
  auto *payload = EmitStringPayloadGlobal(*this, value);
  const_string_cache_.emplace(value, payload);
  return payload;
}

}  // namespace jitfusion
