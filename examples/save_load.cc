/*
 * @Author: victorika
 * @Date: 2026-12-11 13:26:48
 * @Last Modified by: victorika
 * @Last Modified time: 2026-12-11 13:47:00
 */
#include <cstdint>
#include <iostream>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include "exec_engine.h"

using namespace jitfusion;

namespace {
int32_t Twice(int32_t value) { return value * 2; }

Status MakeRegistry(std::unique_ptr<FunctionRegistry>* registry) {
  JF_RETURN_NOT_OK(FunctionRegistryFactory::CreateFunctionRegistry(registry));
  return (*registry)->RegisterReadOnlyCFunc(FunctionSignature("twice", {ValueType::kI32}, ValueType::kI32),
                                            reinterpret_cast<void*>(Twice));
}

Status Save(std::string* bytes) {
  std::unique_ptr<FunctionRegistry> registry;
  JF_RETURN_NOT_OK(MakeRegistry(&registry));
  std::vector<std::unique_ptr<ExecNode>> arguments;
  arguments.emplace_back(std::make_unique<ConstantValueNode>(int32_t{21}));
  std::unique_ptr<ExecNode> root = std::make_unique<FunctionNode>("twice", std::move(arguments));
  ExecEngineOption option;
  option.enable_save_compiled = true;
  ExecEngine producer(option);
  JF_RETURN_NOT_OK(producer.Compile(root, registry));
  return producer.SaveCompiled(bytes);
}
}  // namespace

int main() {
  std::string bytes;
  auto status = Save(&bytes);
  if (!status.ok()) {
    std::cerr << status.ToString() << '\n';
    return 1;
  }
  std::unique_ptr<FunctionRegistry> registry;
  status = MakeRegistry(&registry);
  if (!status.ok()) {
    std::cerr << status.ToString() << '\n';
    return 1;
  }
  ExecEngine consumer;
  status = consumer.LoadCompiled(bytes, registry);
  if (!status.ok()) {
    std::cerr << status.ToString() << '\n';
    return 1;
  }
  RetType result;
  status = consumer.Execute(nullptr, &result);
  if (!status.ok()) {
    std::cerr << status.ToString() << '\n';
    return 1;
  }
  std::cout << std::get<int32_t>(result) << '\n';
}
