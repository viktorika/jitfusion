/*
 * @Author: victorika
 * @Date: 2026-12-11 13:26:35
 * @Last Modified by: victorika
 * @Last Modified time: 2026-12-11 13:46:18
 */
#include <array>
#include <cstdint>
#include <iostream>
#include <memory>
#include <string>
#include <vector>
#include "athena.h"

using namespace athena;

namespace {
int32_t LoadValue(void* data, int32_t index) { return static_cast<int32_t*>(data)[index]; }

void StoreValue(void* output, int32_t index, int32_t value) { static_cast<int32_t*>(output)[index] = value; }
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
  status = registry->RegisterStoreCFunc(
      FunctionSignature("store", {ValueType::kPtr, ValueType::kI32, ValueType::kI32}, ValueType::kVoid),
      reinterpret_cast<void*>(StoreValue), 1);
  if (!status.ok()) {
    std::cerr << status.ToString() << '\n';
    return 1;
  }

  const std::vector<std::string> programs{
      R"(x = load(entry_arg, 0);
         y = 0;
         when x > 0 { y = x * 2; }
         else { y = -1; }
         store(output, 0, y);)",
      R"(x = load(entry_arg, 1);
         store(output, 1, if(x > 0, x, 0));)",
  };
  AthenaPipeline pipeline;
  status = pipeline.Compile(programs, registry);
  if (!status.ok()) {
    std::cerr << status.ToString() << '\n';
    return 1;
  }
  std::array<int32_t, 2> input{10, -3};
  std::array<int32_t, 2> output{};
  ExecContext context(4096);
  status = pipeline.Execute(context, input.data(), output.data());
  if (!status.ok()) {
    std::cerr << status.ToString() << '\n';
    return 1;
  }
  std::cout << output[0] << ' ' << output[1] << '\n';
}
