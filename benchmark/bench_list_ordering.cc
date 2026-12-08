/*
 * @Author: victorika 
 * @Date: 2026-12-08 11:46:06 
 * @Last Modified by:   victorika 
 * @Last Modified time: 2026-12-08 11:46:06 
 */
#include <algorithm>
#include <cmath>
#include <limits>
#include <random>
#include <type_traits>

#include "benchmark/bench_common.h"

namespace {

using namespace jitfusion;

// Patterns: 0 = random, 1 = ascending, 2 = descending, 3 = sparse NaNs, 4 = trailing NaN.
template <typename T>
std::vector<T> MakeOrderingInput(size_t len, int pattern) {
  std::mt19937 generator(42);
  std::uniform_int_distribution<int32_t> distribution(-1000000, 1000000);
  std::vector<T> values(len);
  for (auto& value : values) {
    value = static_cast<T>(distribution(generator)) / static_cast<T>(16);
  }
  if (pattern == 1 || pattern == 2) {
    std::sort(values.begin(), values.end());
    if (pattern == 2) {
      std::reverse(values.begin(), values.end());
    }
  }
  if constexpr (std::is_floating_point_v<T>) {
    if (pattern == 3) {
      for (size_t i = 1; i < len; i += 97) {
        values[i] = std::numeric_limits<T>::quiet_NaN();
      }
    } else if (pattern == 4) {
      values.back() = std::numeric_limits<T>::quiet_NaN();
    }
  }
  return values;
}

template <typename ListType>
void BenchmarkOrderingKernel(benchmark::State& state, const char* func_name, ValueType list_type, bool is_sort) {
  using T = typename ListType::CElementType;
  const size_t len = static_cast<size_t>(state.range(0));
  const int pattern = static_cast<int>(state.range(1));
  auto values = MakeOrderingInput<T>(len, pattern);
  if (std::string(func_name) == "SortedMedian") {
    // SortedMedian's input contract requires ascending numbers followed by NaNs.
    auto end = values.end();
    if constexpr (std::is_floating_point_v<T>) {
      end = std::partition(values.begin(), end, [](T value) { return !std::isnan(value); });
    }
    std::sort(values.begin(), end);
  }
  auto registry = bench::MakeRegistry();
  FunctionSignature signature(func_name, {list_type}, is_sort ? list_type : ValueType::kF64);
  FunctionStructure implementation;
  if (!registry->GetFuncBySign(signature, &implementation).ok()) {
    state.SkipWithError("kernel lookup failed");
    return;
  }
  ListType input{values.data(), static_cast<uint32_t>(values.size())};

  if (is_sort) {
    auto kernel = reinterpret_cast<ListType (*)(ListType, void*)>(implementation.c_func_ptr);
    ExecContext context(static_cast<int64_t>(std::max<size_t>(4096, len * sizeof(T))));
    for (auto _ : state) {
      auto result = kernel(input, &context);
      benchmark::DoNotOptimize(result);
      benchmark::ClobberMemory();
      context.Clear();
    }
  } else {
    auto kernel = reinterpret_cast<double (*)(ListType)>(implementation.c_func_ptr);
    for (auto _ : state) {
      auto result = kernel(input);
      benchmark::DoNotOptimize(result);
    }
  }
  state.SetItemsProcessed(state.iterations() * static_cast<int64_t>(len));
}

#define JITFUSION_ORDERING_BM(NAME, TYPE, LIST_TYPE, VALUE_TYPE, IS_SORT)             \
  void BM_Kernel_##NAME##_##TYPE(benchmark::State& state) {                           \
    BenchmarkOrderingKernel<LIST_TYPE>(state, #NAME, ValueType::VALUE_TYPE, IS_SORT); \
  }                                                                                   \
  BENCHMARK(BM_Kernel_##NAME##_##TYPE)                                                \
      ->ArgsProduct({{16, 256, 4096, 65536}, {0, 1, 2, 3, 4}})                        \
      ->ArgNames({"len", "pattern"})

JITFUSION_ORDERING_BM(SortAsc, f32, F32ListStruct, kF32List, true);
JITFUSION_ORDERING_BM(SortAsc, f64, F64ListStruct, kF64List, true);
JITFUSION_ORDERING_BM(SortDesc, f32, F32ListStruct, kF32List, true);
JITFUSION_ORDERING_BM(SortDesc, f64, F64ListStruct, kF64List, true);
JITFUSION_ORDERING_BM(Median, f32, F32ListStruct, kF32List, false);
JITFUSION_ORDERING_BM(Median, f64, F64ListStruct, kF64List, false);
JITFUSION_ORDERING_BM(SortedMedian, f32, F32ListStruct, kF32List, false);
JITFUSION_ORDERING_BM(SortedMedian, f64, F64ListStruct, kF64List, false);

#undef JITFUSION_ORDERING_BM

}  // namespace
