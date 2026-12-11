/*
 * @Author: victorika
 * @Date: 2026-12-11 13:26:29
 * @Last Modified by: victorika
 * @Last Modified time: 2026-12-11 13:45:46
 */
#include <cstdint>
#include <iostream>
#include <memory>
#include "athena.h"

using namespace athena;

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

  AthenaExpression expression;
  status = expression.Compile("x = load(entry_arg, 0); x * 2;", registry);
  if (!status.ok()) {
    std::cerr << status.ToString() << '\n';
    return 1;
  }
  int32_t input = 21;
  RetType result;
  status = expression.Execute(&input, &result);
  if (!status.ok()) {
    std::cerr << status.ToString() << '\n';
    return 1;
  }
  std::cout << std::get<int32_t>(result) << '\n';
}
