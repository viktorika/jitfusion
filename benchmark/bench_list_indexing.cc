/*
 * @Author: victorika
 * @Date: 2026-05-06 12:48:50
 * @Last Modified by: victorika
 * @Last Modified time: 2026-05-11 16:58:25
 */
// K. List indexing kernels: lookup / compact / gather.
//
// Kernel overview:
//   ListLookupIndex(a, b)              : for each element in a, find its first
//                                        occurrence in b, return the position
//                                        (u64max on miss). Built on a hash
//                                        table over b.
//   ListCompactPositions(raw)          : given a U64 list produced by
//                                        ListLookupIndex, return the positions
//                                        in `a` that hit (i.e. the indices
//                                        themselves, filtered by "not miss").
//   ListCompactIndex(raw)              : same filter, but returns the looked-up
//                                        b-side indices directly.
//   ListGather(values, idx, dflt)      : out[k] = (idx[k] < values.len) ?
//                                        values[idx[k]] : dflt. The typical
//                                        join-realign kernel.

#include <cstddef>
#include <cstdint>
#include <limits>
#include <memory>
#include <utility>
#include <vector>

#include "benchmark/bench_common.h"

namespace {

using ::jitfusion::ConstantListValueNode;
using ::jitfusion::ConstantValueNode;
using ::jitfusion::ExecContext;
using ::jitfusion::ExecNode;
using ::jitfusion::FunctionNode;
using ::jitfusion::RetType;
using ::jitfusion::bench::CompileOrDie;
using ::jitfusion::bench::MakeRegistry;

// Build `ListLookupIndex(a, b)` where both are i64 lists of length `len`.
// Half of a's keys hit in b (pattern chosen to exercise both hit and miss
// branches of the inner loop).
std::unique_ptr<ExecNode> MakeLookupIndexCall(int len) {
  std::vector<int64_t> a;
  std::vector<int64_t> b;
  a.reserve(len);
  b.reserve(len);
  for (int i = 0; i < len; ++i) {
    a.push_back(i);                            // keys 0..len-1
    b.push_back(static_cast<int64_t>(i) * 2);  // keys 0,2,4,... — only even keys from a will hit
  }
  std::vector<std::unique_ptr<ExecNode>> args;
  args.emplace_back(new ConstantListValueNode(std::move(a)));
  args.emplace_back(new ConstantListValueNode(std::move(b)));

  return std::unique_ptr<ExecNode>(new FunctionNode("ListLookupIndex", std::move(args)));
}

void BM_Execute_ListLookupIndex(benchmark::State& state) {
  const int len = static_cast<int>(state.range(0));
  auto reg = MakeRegistry();
  auto engine = CompileOrDie(MakeLookupIndexCall(len), reg);
  ExecContext ctx(4096);
  for (auto _ : state) {
    ctx.Clear();
    RetType result;
    auto st = engine->Execute(ctx, nullptr, &result);
    benchmark::DoNotOptimize(result);
    if (!st.ok()) {
      state.SkipWithError("execute failed");
    }
  }
}
BENCHMARK(BM_Execute_ListLookupIndex)->Arg(256)->Arg(4096);

// Build a raw U64 list that alternates between a hit (some valid index) and
// a miss (u64max) — matches the expected shape of a ListLookupIndex output and
// lets the compact kernel do real work.
std::unique_ptr<ExecNode> MakeRawLookupList(int len) {
  std::vector<uint64_t> raw;
  raw.reserve(len);
  constexpr uint64_t kMiss = std::numeric_limits<uint64_t>::max();
  for (int i = 0; i < len; ++i) {
    raw.push_back((i & 1) == 0 ? static_cast<uint64_t>(i / 2) : kMiss);
  }
  return std::unique_ptr<ExecNode>(new ConstantListValueNode(std::move(raw)));
}

void BM_Execute_ListCompactPositions(benchmark::State& state) {
  const int len = static_cast<int>(state.range(0));
  auto reg = MakeRegistry();
  std::vector<std::unique_ptr<ExecNode>> args;
  args.emplace_back(MakeRawLookupList(len));

  std::unique_ptr<ExecNode> node(new FunctionNode("ListCompactPositions", std::move(args)));

  auto engine = CompileOrDie(std::move(node), reg);
  ExecContext ctx(4096);
  for (auto _ : state) {
    ctx.Clear();
    RetType result;
    auto st = engine->Execute(ctx, nullptr, &result);
    benchmark::DoNotOptimize(result);
    if (!st.ok()) {
      state.SkipWithError("execute failed");
    }
  }
}
BENCHMARK(BM_Execute_ListCompactPositions)->Arg(256)->Arg(4096);

void BM_Execute_ListCompactIndex(benchmark::State& state) {
  const int len = static_cast<int>(state.range(0));
  auto reg = MakeRegistry();
  std::vector<std::unique_ptr<ExecNode>> args;
  args.emplace_back(MakeRawLookupList(len));

  std::unique_ptr<ExecNode> node(new FunctionNode("ListCompactIndex", std::move(args)));

  auto engine = CompileOrDie(std::move(node), reg);
  ExecContext ctx(4096);
  for (auto _ : state) {
    ctx.Clear();
    RetType result;
    auto st = engine->Execute(ctx, nullptr, &result);
    benchmark::DoNotOptimize(result);
    if (!st.ok()) {
      state.SkipWithError("execute failed");
    }
  }
}
BENCHMARK(BM_Execute_ListCompactIndex)->Arg(256)->Arg(4096);

// ListGather(values<i64>, idx<u64>, default<i64>). `idx` is arranged so
// every lookup hits (j < values.len) — the common hot path.
void BM_Execute_ListGather(benchmark::State& state) {
  const int len = static_cast<int>(state.range(0));
  auto reg = MakeRegistry();
  std::vector<int64_t> values;
  std::vector<uint64_t> idx;
  values.reserve(len);
  idx.reserve(len);
  for (int i = 0; i < len; ++i) {
    values.push_back(i * 10);
    idx.push_back(static_cast<uint64_t>(len - 1 - i));  // reverse permutation
  }
  std::vector<std::unique_ptr<ExecNode>> args;
  args.emplace_back(new ConstantListValueNode(std::move(values)));
  args.emplace_back(new ConstantListValueNode(std::move(idx)));
  args.emplace_back(new ConstantValueNode(static_cast<int64_t>(-1)));

  std::unique_ptr<ExecNode> node(new FunctionNode("ListGather", std::move(args)));

  auto engine = CompileOrDie(std::move(node), reg);
  ExecContext ctx(4096);
  for (auto _ : state) {
    ctx.Clear();
    RetType result;
    auto st = engine->Execute(ctx, nullptr, &result);
    benchmark::DoNotOptimize(result);
    if (!st.ok()) {
      state.SkipWithError("execute failed");
    }
  }
}
BENCHMARK(BM_Execute_ListGather)->Arg(256)->Arg(4096);

// Find(a<i64>, value<i64>). Two patterns:
//   * Middle-hit: value lives in the middle of the list (avg-case ~len/2 scan).
//   * All-miss : value is absent (worst-case full scan, len comparisons).
void BM_Execute_Find_MidHit(benchmark::State& state) {
  const int len = static_cast<int>(state.range(0));
  auto reg = MakeRegistry();
  std::vector<int64_t> a;
  a.reserve(len);
  for (int i = 0; i < len; ++i) {
    a.push_back(i);
  }
  std::vector<std::unique_ptr<ExecNode>> args;
  args.emplace_back(new ConstantListValueNode(std::move(a)));
  args.emplace_back(new ConstantValueNode(static_cast<int64_t>(len / 2)));
  std::unique_ptr<ExecNode> node(new FunctionNode("Find", std::move(args)));

  auto engine = CompileOrDie(std::move(node), reg);
  ExecContext ctx(4096);
  for (auto _ : state) {
    ctx.Clear();
    RetType result;
    auto st = engine->Execute(ctx, nullptr, &result);
    benchmark::DoNotOptimize(result);
    if (!st.ok()) {
      state.SkipWithError("execute failed");
    }
  }
}
BENCHMARK(BM_Execute_Find_MidHit)->Arg(256)->Arg(4096);

void BM_Execute_Find_AllMiss(benchmark::State& state) {
  const int len = static_cast<int>(state.range(0));
  auto reg = MakeRegistry();
  std::vector<int64_t> a;
  a.reserve(len);
  for (int i = 0; i < len; ++i) {
    a.push_back(i);
  }
  std::vector<std::unique_ptr<ExecNode>> args;
  args.emplace_back(new ConstantListValueNode(std::move(a)));
  args.emplace_back(new ConstantValueNode(static_cast<int64_t>(-1)));  // not present
  std::unique_ptr<ExecNode> node(new FunctionNode("Find", std::move(args)));

  auto engine = CompileOrDie(std::move(node), reg);
  ExecContext ctx(4096);
  for (auto _ : state) {
    ctx.Clear();
    RetType result;
    auto st = engine->Execute(ctx, nullptr, &result);
    benchmark::DoNotOptimize(result);
    if (!st.ok()) {
      state.SkipWithError("execute failed");
    }
  }
}
BENCHMARK(BM_Execute_Find_AllMiss)->Arg(256)->Arg(4096);

// FindSorted: O(log n) binary-search counterpart of Find. Expected to scale far
// better than Find on large sorted lists; paired with the Find benchmarks so
// the gap is easy to read off.
void BM_Execute_FindSorted_MidHit(benchmark::State& state) {
  const int len = static_cast<int>(state.range(0));
  auto reg = MakeRegistry();
  std::vector<int64_t> a;
  a.reserve(len);
  for (int i = 0; i < len; ++i) {
    a.push_back(i);  // already sorted ascending
  }
  std::vector<std::unique_ptr<ExecNode>> args;
  args.emplace_back(new ConstantListValueNode(std::move(a)));
  args.emplace_back(new ConstantValueNode(static_cast<int64_t>(len / 2)));
  std::unique_ptr<ExecNode> node(new FunctionNode("FindSorted", std::move(args)));

  auto engine = CompileOrDie(std::move(node), reg);
  ExecContext ctx(4096);
  for (auto _ : state) {
    ctx.Clear();
    RetType result;
    auto st = engine->Execute(ctx, nullptr, &result);
    benchmark::DoNotOptimize(result);
    if (!st.ok()) {
      state.SkipWithError("execute failed");
    }
  }
}
BENCHMARK(BM_Execute_FindSorted_MidHit)->Arg(256)->Arg(4096);

void BM_Execute_FindSorted_AllMiss(benchmark::State& state) {
  const int len = static_cast<int>(state.range(0));
  auto reg = MakeRegistry();
  std::vector<int64_t> a;
  a.reserve(len);
  for (int i = 0; i < len; ++i) {
    a.push_back(i);
  }
  std::vector<std::unique_ptr<ExecNode>> args;
  args.emplace_back(new ConstantListValueNode(std::move(a)));
  args.emplace_back(new ConstantValueNode(static_cast<int64_t>(-1)));  // below min
  std::unique_ptr<ExecNode> node(new FunctionNode("FindSorted", std::move(args)));

  auto engine = CompileOrDie(std::move(node), reg);
  ExecContext ctx(4096);
  for (auto _ : state) {
    ctx.Clear();
    RetType result;
    auto st = engine->Execute(ctx, nullptr, &result);
    benchmark::DoNotOptimize(result);
    if (!st.ok()) {
      state.SkipWithError("execute failed");
    }
  }
}
BENCHMARK(BM_Execute_FindSorted_AllMiss)->Arg(256)->Arg(4096);

// Batch FindSorted(keys<i64>, values<i64>): vary the target length and query
// count independently. Unsorted queries alternate between hits and gaps.
void BM_Execute_FindSorted_Batch(benchmark::State& state) {
  const int key_count = static_cast<int>(state.range(0));
  const int query_count = static_cast<int>(state.range(1));
  auto reg = MakeRegistry();
  std::vector<int64_t> keys;
  std::vector<int64_t> values;
  keys.reserve(key_count);
  values.reserve(query_count);
  for (int i = 0; i < key_count; ++i) {
    keys.push_back(static_cast<int64_t>(i) * 2);
  }
  for (int i = 0; i < query_count; ++i) {
    const int64_t position = (static_cast<int64_t>(i) * 1315423911LL) % key_count;
    values.push_back((position * 2) + (i & 1));
  }
  std::vector<std::unique_ptr<ExecNode>> args;
  args.emplace_back(std::make_unique<ConstantListValueNode>(std::move(keys)));
  args.emplace_back(std::make_unique<ConstantListValueNode>(std::move(values)));
  auto engine = CompileOrDie(std::make_unique<FunctionNode>("FindSorted", std::move(args)), reg);
  ExecContext ctx(4096);
  for (auto _ : state) {
    ctx.Clear();
    RetType result;
    auto st = engine->Execute(ctx, nullptr, &result);
    benchmark::DoNotOptimize(result);
    if (!st.ok()) {
      state.SkipWithError("execute failed");
    }
  }
  state.SetItemsProcessed(state.iterations() * query_count);
}
BENCHMARK(BM_Execute_FindSorted_Batch)
    ->Args({256, 16})
    ->Args({256, 256})
    ->Args({4096, 16})
    ->Args({4096, 256})
    ->Args({4096, 4096});

// Bucketize(values<i64>, boundaries<i64>). Per-element cost is
// O(log |boundaries|), so we sweep both axes:
//   * values  length: 256, 4096 (matches the rest of the file)
//   * bucket count : 16, 256 (representative for feature-engineering use)
// Boundaries are evenly spaced and values are spread across the full range so
// the lower_bound walks both halves of the tree on average.
void BM_Execute_Bucketize(benchmark::State& state) {
  const int len = static_cast<int>(state.range(0));
  const int n_buckets = static_cast<int>(state.range(1));
  auto reg = MakeRegistry();

  std::vector<int64_t> values;
  values.reserve(len);
  for (int i = 0; i < len; ++i) {
    // Spread values across [0, n_buckets * 100) so each bucket sees
    // roughly equal traffic regardless of len.
    values.push_back(static_cast<int64_t>((i * 1315423911LL) % (n_buckets * 100LL)));
  }
  std::vector<int64_t> boundaries;
  boundaries.reserve(n_buckets);
  for (int i = 1; i <= n_buckets; ++i) {
    boundaries.push_back(static_cast<int64_t>(i * 100));  // 100, 200, ...
  }

  std::vector<std::unique_ptr<ExecNode>> args;
  args.emplace_back(new ConstantListValueNode(std::move(values)));
  args.emplace_back(new ConstantListValueNode(std::move(boundaries)));

  std::unique_ptr<ExecNode> node(new FunctionNode("Bucketize", std::move(args)));

  auto engine = CompileOrDie(std::move(node), reg);
  ExecContext ctx(4096);
  for (auto _ : state) {
    ctx.Clear();
    RetType result;
    auto st = engine->Execute(ctx, nullptr, &result);
    benchmark::DoNotOptimize(result);
    if (!st.ok()) {
      state.SkipWithError("execute failed");
    }
  }
}
BENCHMARK(BM_Execute_Bucketize)->Args({256, 16})->Args({256, 256})->Args({4096, 16})->Args({4096, 256});

}  // namespace
