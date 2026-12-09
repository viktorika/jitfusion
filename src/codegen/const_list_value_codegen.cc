/*
 * @Author: victorika
 * @Date: 2025-01-21 16:16:20
 * @Last Modified by: victorika
 * @Last Modified time: 2026-05-07 14:26:54
 */
#include "codegen.h"
#include "codegen/const_global_emit.h"

namespace jitfusion {

Status CodeGen::Visit(ConstantListValueNode &list_node) {
  value_ = EmitConstantList(ctx_, list_node.GetValList());
  return Status::OK();
}

}  // namespace jitfusion
