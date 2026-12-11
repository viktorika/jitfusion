/*
 * @Author: victorika
 * @Date: 2026-12-11 13:26:52
 * @Last Modified by: victorika
 * @Last Modified time: 2026-12-11 13:47:19
 */
#include <cstdint>
#include <iostream>
#include <memory>
#include <string>
#include <vector>
#include "athena.h"

using namespace athena;

struct Input {
  std::string name;
  std::vector<int32_t> values;
};

struct Output {
  std::string name;
  std::vector<int32_t> values;
};

namespace {
StringStruct LoadName(void* data) {
  auto& name = static_cast<Input*>(data)->name;
  return {name.data(), static_cast<uint64_t>(name.size())};
}

I32ListStruct LoadValues(void* data) {
  auto& values = static_cast<Input*>(data)->values;
  return {values.data(), static_cast<uint64_t>(values.size())};
}

void StoreName(void* output, StringStruct value) {
  auto& name = static_cast<Output*>(output)->name;
  if (value.len == 0) {
    name.clear();
  } else {
    name.assign(value.data, static_cast<size_t>(value.len));
  }
}

void StoreValues(void* output, I32ListStruct value) {
  auto& values = static_cast<Output*>(output)->values;
  if (value.len == 0) {
    values.clear();
  } else {
    values.assign(value.data, value.data + value.len);
  }
}

Status RegisterCallbacks(const std::unique_ptr<FunctionRegistry>& registry) {
  JF_RETURN_NOT_OK(registry->RegisterReadOnlyCFunc(
      FunctionSignature("load_name", {ValueType::kPtr}, ValueType::kString), reinterpret_cast<void*>(LoadName)));
  JF_RETURN_NOT_OK(registry->RegisterReadOnlyCFunc(
      FunctionSignature("load_values", {ValueType::kPtr}, ValueType::kI32List), reinterpret_cast<void*>(LoadValues)));
  JF_RETURN_NOT_OK(registry->RegisterStoreCFunc(
      FunctionSignature("store_name", {ValueType::kPtr, ValueType::kString}, ValueType::kVoid),
      reinterpret_cast<void*>(StoreName), 1));
  return registry->RegisterStoreCFunc(
      FunctionSignature("store_values", {ValueType::kPtr, ValueType::kI32List}, ValueType::kVoid),
      reinterpret_cast<void*>(StoreValues), 1);
}
}  // namespace

int main() {
  std::unique_ptr<FunctionRegistry> registry;
  auto status = FunctionRegistryFactory::CreateFunctionRegistry(&registry);
  if (!status.ok()) {
    std::cerr << status.ToString() << '\n';
    return 1;
  }
  status = RegisterCallbacks(registry);
  if (!status.ok()) {
    std::cerr << status.ToString() << '\n';
    return 1;
  }
  AthenaPipeline pipeline;
  status = pipeline.Compile({R"(store_name(output, load_name(entry_arg) + "!");
          store_values(output, ListAdd(load_values(entry_arg), 1));)"},
                            registry);
  if (!status.ok()) {
    std::cerr << status.ToString() << '\n';
    return 1;
  }
  Input input{"Ada", {1, 2, 3}};
  Output output;
  ExecContext context(4096);
  status = pipeline.Execute(context, &input, &output);
  if (!status.ok()) {
    std::cerr << status.ToString() << '\n';
    return 1;
  }
  std::cout << output.name;
  for (int32_t value : output.values) {
    std::cout << ' ' << value;
  }
  std::cout << '\n';
}
