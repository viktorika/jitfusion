/*
 * @Author: victorika
 * @Date: 2026-12-11 13:26:43
 * @Last Modified by: victorika
 * @Last Modified time: 2026-12-11 13:46:50
 */
#include "exec_engine.h"
#include <cstdint>
#include <iostream>
#include <memory>
#include <utility>
#include <vector>

using namespace jitfusion;

namespace {
int32_t LoadValue(void* data, int32_t index) { return static_cast<int32_t*>(data)[index]; }
}  // namespace

int main() {
  std::unique_ptr<FunctionRegistry> registry;
  auto status = FunctionRegistryFactory::CreateFunctionRegistry(&registry);
  if (!status.ok()) {
    std::cerr << status.ToString() << '\n';
    return 1;
  }
  FunctionSignature signature("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kI32);
  status = registry->RegisterReadOnlyCFunc(signature, reinterpret_cast<void*>(LoadValue));
  if (!status.ok()) {
    std::cerr << status.ToString() << '\n';
    return 1;
  }

  std::vector<std::unique_ptr<ExecNode>> arguments;
  arguments.emplace_back(std::make_unique<EntryArgumentNode>());
  arguments.emplace_back(std::make_unique<ConstantValueNode>(int32_t{1}));
  std::unique_ptr<ExecNode> root = std::make_unique<FunctionNode>("load", std::move(arguments));
  ExecEngine engine;
  status = engine.Compile(root, registry);
  if (!status.ok()) {
    std::cerr << status.ToString() << '\n';
    return 1;
  }

  std::vector<int32_t> input{100, 200, 300};
  RetType result;
  status = engine.Execute(input.data(), &result);
  if (!status.ok()) {
    std::cerr << status.ToString() << '\n';
    return 1;
  }
  std::cout << std::get<int32_t>(result) << '\n';
}
