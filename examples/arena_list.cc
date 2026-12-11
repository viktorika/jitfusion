/*
 * @Author: victorika
 * @Date: 2026-12-11 13:26:21
 * @Last Modified by: victorika
 * @Last Modified time: 2026-12-11 13:45:59
 */
#include <cstdint>
#include <iostream>
#include <memory>
#include <vector>
#include "exec_engine.h"

using namespace jitfusion;

namespace {
U32ListStruct CreateU32List(void* context) {
  auto* exec_context = static_cast<ExecContext*>(context);
  auto* data = reinterpret_cast<uint32_t*>(exec_context->arena.Allocate(sizeof(uint32_t) * 4));
  if (data == nullptr) {
    exec_context->AddError("failed to allocate example list");
    return {nullptr, 0};
  }
  for (uint32_t i = 0; i < 4; ++i) {
    data[i] = i + 1;
  }
  return {data, 4};
}
}  // namespace

int main() {
  std::unique_ptr<FunctionRegistry> registry;
  auto status = FunctionRegistryFactory::CreateFunctionRegistry(&registry);
  if (!status.ok()) {
    std::cerr << status.ToString() << '\n';
    return 1;
  }
  status = registry->RegisterReadOnlyCFuncWithExecCtx(FunctionSignature("create_list", {}, ValueType::kU32List),
                                                      reinterpret_cast<void*>(CreateU32List));
  if (!status.ok()) {
    std::cerr << status.ToString() << '\n';
    return 1;
  }
  std::unique_ptr<ExecNode> root =
      std::make_unique<FunctionNode>("create_list", std::vector<std::unique_ptr<ExecNode>>{});
  ExecEngine engine;
  status = engine.Compile(root, registry);
  if (!status.ok()) {
    std::cerr << status.ToString() << '\n';
    return 1;
  }
  ExecContext context(4096);
  RetType result;
  status = engine.Execute(context, nullptr, &result);
  if (!status.ok()) {
    std::cerr << status.ToString() << '\n';
    return 1;
  }
  const auto& values = std::get<std::vector<uint32_t>>(result);
  for (size_t i = 0; i < values.size(); ++i) {
    if (i != 0) {
      std::cout << ' ';
    }
    std::cout << values[i];
  }
  std::cout << '\n';
}
