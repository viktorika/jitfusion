/*
 * @Author: victorika
 * @Date: 2026-05-07 18:30:00
 * @Last Modified by: victorika
 * @Last Modified time: 2026-05-07 18:30:00
 */
/*
 * Public configuration / runtime-context types shared by ExecEngine
 * and BatchExecEngine.
 *
 * Why these live in their own header (rather than inside exec_engine.h):
 *   * `ExecContext` is per-call mutable state; users construct one (or
 *     N — one per worker) and pass it to either engine class.
 *   * `ExecEngineOption` and `FPMathMode` parameterize compile-time
 *     behavior of either engine class.
 * They are fundamentally orthogonal to "single vs batch", so giving
 * them an independent home keeps each engine header focused on its
 * own class definition. This file is also small and LLVM-free, so it
 * is cheap for non-engine TUs (e.g. the serialization layer) to depend
 * on directly.
 */

#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include "arena.h"

namespace jitfusion {

// Per-call mutable state used during Execute*.
// An ExecContext holds a memory arena (for values whose lifetime equals one
// execution) and an error list (populated by user-supplied C functions via
// AddError()). It is NOT thread-safe: a single ExecContext must never be
// shared across threads. For parallel execution, give each worker thread
// its own ExecContext; a single ExecEngine / BatchExecEngine can be shared
// by all of them after Compile().
// Within one thread, reusing an ExecContext across calls (via the
// `Execute(ExecContext&, ...)` overloads) avoids re-allocating the arena on
// each call. The engine resets the arena and clears the error list at the
// end of every Execute(ExecContext&, ...) call, so callers do NOT need to
// invoke Clear() manually between calls. Arena-backed string / list
// payloads must not be used after the current execution ends. Store
// callbacks must deep-copy any payloads that need to outlive execution
// into caller-owned storage. Results returned through RetType own their
// string / list data and remain valid independently of the arena.
// Batch execution clears the context after each ExecuteAt call, not just
// after the whole ExecuteAll call. Overloads without an explicit context
// destroy their local context at the end of each execution.
struct ExecContext {
  explicit ExecContext(int64_t alloc_min_chunk_size) : arena(alloc_min_chunk_size) {}
  Arena arena;
  std::vector<std::string> errors;

  void Clear() {
    arena.Reset();
    errors.clear();
  }

  [[nodiscard]] bool HasErrors() const { return !errors.empty(); }

  [[nodiscard]] std::string GetErrorMessage() const {
    std::string msg;
    for (size_t i = 0; i < errors.size(); ++i) {
      if (i > 0) {
        msg += "; ";
      }
      msg += errors[i];
    }
    return msg;
  }

  void AddError(std::string msg) { errors.emplace_back(std::move(msg)); }
};

// Floating-point contraction policy for JIT-generated code.
//
// kStrict
//   Disables implicit multiply-add fusion that changes rounding. Ordinary
//   floating-point operations use LLVM's default floating-point environment;
//   this is not dynamic-rounding-mode or exception-tracking support.
//
// kFast
//   Allows implicit multiply-add fusion where the target finds it profitable.
//   Fused operations round once instead of twice and can change results.
//   This is not -ffast-math: it does not enable reciprocal approximation,
//   reassociation, or assumptions that ignore NaN / Inf / signed zero.
//
// kStrict is the default. Neither mode changes precompiled C functions or
// list kernels, and neither guarantees bitwise agreement across platforms,
// math libraries, or offline implementations. Explicit FMA intrinsics retain
// fused semantics in both modes. Custom codegen controls its own IR flags.
//
// On-wire stability: kStrict and kFast are pinned to numeric values 0 and
// 1 respectively. The serialization format (compiled_artifact) writes
// the enum value as a single byte; reordering or renumbering members
// would silently break previously-saved artifacts. A static_assert pair
// in compiled_artifact.cc guards this.
enum class FPMathMode : std::uint8_t {
  kStrict = 0,
  kFast = 1,
};

struct ExecEngineOption {
  int64_t exec_ctx_arena_alloc_min_chunk_size{4096};
  // If true, the fully optimized LLVM IR text will be captured during
  // Compile and made available via GetIRCode(). Mainly for debugging:
  // serializing a large Module to text is expensive (can be hundreds of
  // KB and requires a full Module walk), so it is disabled by default in
  // production.
  bool dump_ir{false};
  // See FPMathMode above. Set kFast explicitly to retain the previous
  // default's allowance for implicit multiply-add fusion.
  FPMathMode fp_math_mode{FPMathMode::kStrict};
  // If true, the raw compiled object bytes are captured during
  // Compile() and retained in the engine so that SaveCompiled() can
  // serialize them afterwards. Defaults to false because capturing
  // costs one memcpy and ~KBs-to-MBs of extra resident memory per
  // engine — pure waste for users who never persist compiled artifacts.
  //
  // Note on lifecycle: the captured bytes are released by the next
  // Compile() or when the engine is destroyed. There is deliberately
  // no "release now" API: SaveCompiled may legitimately be called
  // multiple times, so the engine keeps the bytes as long as the
  // compilation is live.
  //
  // Must be set before Compile(); flipping it after the fact does NOT
  // retroactively materialize bytes for an already-compiled engine —
  // you would need to re-Compile().
  bool enable_save_compiled{false};
};

// Policy knobs controlling which host-compatibility checks
// ExecEngine::LoadCompiled / BatchExecEngine::LoadCompiled apply to the
// incoming artifact header before handing the bytes to the JIT.
//
// DEFAULTS ARE CONSERVATIVE — every check is on. Flipping any of them
// to false is a *load-at-your-own-risk* decision: the JIT does not do
// any of these checks itself, and an artifact produced on an
// incompatible host can surface as SIGILL (illegal instruction) or
// silently wrong results the first time a divergent code path runs.
// Only disable a check when you control both the producer and the
// consumer, and you are deliberately relaxing the matching rule
// (e.g. ignoring cpu_name when you know the CPU families are
// binary-compatible for the feature set your codegen uses).
//
// The `mode` check is intentionally NOT exposed as an option: a
// single-mode blob loaded into BatchExecEngine (or vice versa) fails
// at symbol lookup regardless, so relaxing it buys nothing and loses
// the good error message.
struct LoadCompiledOptions {
  // Compare LLVM_VERSION_STRING baked into the artifact against the
  // runtime's. Differing major versions can quietly change IR / object
  // semantics (intrinsics, runtime helpers, debug info, ...). Keeping
  // this on is strongly recommended.
  bool check_llvm_version{true};

  // Compare the target triple (OS / vendor / ABI) baked into the
  // artifact against llvm::sys::getProcessTriple(). Disabling lets a
  // linux-gnu blob load into a linux-musl process (or similar); only
  // safe if the libc / syscall surfaces your registered C functions
  // touch are actually compatible.
  bool check_target_triple{true};

  // Compare the host CPU name baked into the artifact against
  // llvm::sys::getHostCPUName(). The CPU name governs which
  // instruction-set extensions the codegen was allowed to emit
  // (AVX-512, SVE, ...). Disabling lets the same blob run across
  // different CPU SKUs in the same family, but an instruction that is
  // not supported on the consumer CPU will fault as SIGILL the first
  // time it executes.
  bool check_cpu_name{true};
};

}  // namespace jitfusion
