/*
 * @Author: victorika
 * @Date: 2026-12-11 13:26:40
 * @Last Modified by: victorika
 * @Last Modified time: 2026-12-11 13:46:37
 */
#include "batch_exec_engine.h"
#include <array>
#include <cstdint>
#include <iostream>
#include <memory>
#include <utility>
#include <vector>

using namespace jitfusion;

namespace {
int32_t LoadValue(void* data, int32_t index) { return static_cast<int32_t*>(data)[index]; }

std::unique_ptr<ExecNode> MakeLoad(int32_t index) {
  std::vector<std::unique_ptr<ExecNode>> arguments;
  arguments.emplace_back(std::make_unique<EntryArgumentNode>());
  arguments.emplace_back(std::make_unique<ConstantValueNode>(index));
  return std::make_unique<FunctionNode>("load", std::move(arguments));
}
}  // namespace

int main() {
  std::unique_ptr<FunctionRegistry> registry;
  auto status = FunctionRegistryFactory::CreateFunctionRegistry(&registry);
  if (!status.ok()) {
    std::cerr << status.ToString() << '\n';
    return 1;
  }
  status =
      registry->RegisterReadOnlyCFunc(FunctionSignature("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kI32),
                                      reinterpret_cast<void*>(LoadValue));
  if (!status.ok()) {
    std::cerr << status.ToString() << '\n';
    return 1;
  }
  std::vector<std::unique_ptr<ExecNode>> roots;
  roots.emplace_back(MakeLoad(0));
  roots.emplace_back(MakeLoad(1));
  roots.emplace_back(std::make_unique<ConstantValueNode>(1.5));
  BatchExecEngine engine;
  status = engine.Compile(roots, registry);
  if (!status.ok()) {
    std::cerr << status.ToString() << '\n';
    return 1;
  }
  std::array<int32_t, 2> input{10, 20};
  ExecContext context(4096);
  RetType first;
  status = engine.ExecuteAt(0, context, input.data(), &first);
  if (!status.ok()) {
    std::cerr << status.ToString() << '\n';
    return 1;
  }
  std::vector<RetType> results;
  status = engine.ExecuteAll(context, input.data(), &results);
  if (!status.ok()) {
    std::cerr << status.ToString() << '\n';
    return 1;
  }
  std::cout << std::get<int32_t>(first) << ' ' << std::get<int32_t>(results[1]) << ' ' << std::get<double>(results[2])
            << '\n';
}
