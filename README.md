# jitfusion
A high-performance execution engine based on LLVM JIT.

# Build
Environment

  * llvm 19.1.7
  * googletest
  * xsimd-13.2.0 (optional)

First, you need to have <span style="color:red">LLVM 19.1.7</span>; other versions will not work. However, if you can only use other versions, you can modify the `src/jit_core.cc` file (where the LLVM ORC integration lives) to adapt it, and it shouldn't require too many changes.

You can use the following command to check your version.
```bash
llvm-config --version
```

## CMake Build

> Note: the repository root contains a Bazel `BUILD` file, so on
> case-insensitive filesystems (default APFS on macOS, NTFS on Windows)
> a build tree literally named `build` collides with it. Use a
> differently-cased directory such as `cmake-build` (used below) or `out`.

```bash
cmake -B cmake-build
cmake --build cmake-build -j
```

The build defaults to `Release` (`-O3 -DNDEBUG`) when `CMAKE_BUILD_TYPE` is
not specified. Override with `-DCMAKE_BUILD_TYPE=Debug` / `RelWithDebInfo` /
`MinSizeRel` as needed.

### xsimd

xsimd acceleration is optional. The `HAS_XSIMD` option accepts three values:

* `AUTO` *(default)* — detect xsimd during configure; use it if found,
  silently fall back to the scalar code path otherwise. This lets a fresh
  clone build on machines without xsimd installed.
* `ON` — require xsimd; configure fails with a clear error if the headers
  are not found. Recommended for CI and release builds.
* `OFF` — disable xsimd entirely and always use the scalar code path.

Example:

```bash
cmake -B cmake-build -DHAS_XSIMD=ON      # require xsimd
cmake -B cmake-build -DHAS_XSIMD=OFF     # disable xsimd
cmake -B cmake-build                     # AUTO (default)
```

### Install

After configuring and building, you can install the libraries, public
headers and a CMake package config so that downstream projects can consume
jitfusion via `find_package`.

```bash
cmake -B cmake-build
cmake --build cmake-build -j
cmake --install cmake-build --prefix /path/to/install
```

Layout of the install tree:

```
<prefix>/
├── include/
│   ├── jitfusion/   # jitfusion public headers
│   └── athena/      # athena public headers
├── lib/
│   ├── libjitfusion.{a,so}
│   ├── libathena.{a,so}
│   └── cmake/jitfusion/
│       ├── jitfusionConfig.cmake
│       ├── jitfusionConfigVersion.cmake
│       └── jitfusionTargets.cmake
└── share/doc/jitfusion/           # LICENSE, README.md
```

Downstream `CMakeLists.txt`:

```cmake
find_package(jitfusion 1.2 REQUIRED)
add_executable(my_app main.cc)
target_link_libraries(my_app PRIVATE jitfusion::jitfusion jitfusion::athena)
# Downstream source uses: #include <jitfusion/exec_engine.h> etc.
```

Notes:

* The installed package records the LLVM libraries reported by
  `llvm-config --libs` at build time as its link interface. Consumers
  must therefore have the matching LLVM installation discoverable by the
  linker (e.g. via `-L<llvm-prefix>/lib`).
* Pass `-DJITFUSION_INSTALL=OFF` if you embed jitfusion via
  `add_subdirectory()` from a larger project and do not want install rules.

## Bazel Build
If you are using <span style="color:red">Bazel 8</span> or above, you will need to use the --enable_workspace=true option.

You can build the library with the following command.
```bash
bazel build //:jitfusion
```
You can build the unit test binary with the following command.
```bash
bazel build //:jitfusion_test
```

You can build athena with the following command.
```bash
bazel build //:athena
```

You can build the athena unit test binary with the following command.
```bash
bazel build //:athena_test
```

# How to use
I considered how many types of nodes are needed to represent a function in the execution engine, and I ultimately abstracted it into 13 types of nodes:

    EntryArgumentNode: A node used to obtain the entry argument variables of a function.

    ExecContextNode: A node used to obtain the context variables of the execution engine. (Legacy — kept for backward compatibility; new code does not need to construct it explicitly because codegen auto-injects exec_ctx for functions registered via `RegisterReadOnlyCFuncWithExecCtx`.)

    ConstValueNode: Scalar constant node.

    ConstListValueNode: List constant node.

    UnaryOPNode: Unary operation node.

    BinaryOPNode: Binary operation node.

    FunctionNode: Function node.

    IfNode: If condition node.

    SwitchNode: Switch condition node.

    NoOPNode: Ordered statement sequence. Discards results by default; kLastValue returns the final child's value without changing scope behavior.

    IfBlockNode: Block-level if node. Unlike IfNode (which is an expression returning a value), IfBlockNode is a statement-level control flow node that can modify outer-scope variables within its branches. It supports when/elif/else semantics and is used in pipeline mode.

    RefNode: Reference node. Used in expression and pipeline modes to reference a named variable bound in an earlier statement, avoiding redundant subtree cloning and reducing IR bloat.

    OutputNode: Used for optimizing complex scenarios. Data is not returned via a return value but is instead written using a custom store function.



In jitfusion, there are the following data types: u8, u16, u32, u64, i8, i16, i32, i64, f32, f64, string, u8list, u16list, u32list, u64list, i8list, i16list, i32list, i64list, f32list, f64list, stringlist. The type u8 corresponds to uint8_t in C, f32 corresponds to float, f64 corresponds to double, and so on. The C structures corresponding to all types can be found in the include/type.h file.


For example, generally speaking, the process of an execution flow graph might look like this.


<div align=center><img src="doc/exec_pipeline_example.png" width="50%" height="50%"></div>
<br/>

Typically, the initial node is a data loading node. After a series of operations in the middle to obtain the desired value, the process is completed with a data storing node at the end.

Data can be read by combining an `EntryArgumentNode` with a custom `FunctionNode`. Writing back is typically done via an `OutputNode` paired with a store function registered through `RegisterStoreCFunc` (see the *Optimize* section below). You can refer to `test/entry_argument_node_test.cc` for more details. For example:

```c++
using namespace jitfusion;
int32_t LoadValue(void* data, uint32_t i) { return reinterpret_cast<int32_t*>(data)[i]; }

int main() {
  std::unique_ptr<FunctionRegistry> func_registry;
  FunctionRegistryFactory::CreateFunctionRegistry(&func_registry);
  FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kI32);
  func_registry->RegisterReadOnlyCFunc(sign,  reinterpret_cast<void*>(LoadValue));

  auto args_node = std::unique_ptr<ExecNode>(new EntryArgumentNode);
  auto index_node = std::unique_ptr<ExecNode>(new ConstantValueNode(1));
  std::vector<std::unique_ptr<ExecNode>> load_func_args;
  load_func_args.emplace_back(std::move(args_node));
  load_func_args.emplace_back(std::move(index_node));
  auto load_func_node = std::unique_ptr<ExecNode>(new FunctionNode("load", std::move(load_func_args)));

  ExecEngine exec_engine;
  auto st = exec_engine.Compile(load_func_node, func_registry);
  if (!st.ok()) {
    std::cerr << st.ToString() << std::endl;
    return 1;
  }
  RetType result;
  std::vector<int32_t> data_list = {100, 200, 300, 400};
  st = exec_engine.Execute(data_list.data(), &result);
  if (!st.ok()) {
    std::cerr << st.ToString() << std::endl;
    return 1;
  }
}
```

The EntryArgumentNode always returns a pointer value, which is the input parameter passed to the execution engine's `Execute` function. By forwarding this pointer to a custom function, you can read the input under the memory-access contract below. If you want to achieve maximum performance, you can implement the codegen function. You can refer to the implementations in the `src/function` directory for guidance.

The intermediate processes can all be converted into corresponding op nodes, function nodes, condition nodes, etc. Additionally, there are usually multiple execution flows within a single task, and these flows may use the same variables. To achieve maximum optimization, you can have all the store nodes ultimately point to a NoOP node, allowing LLVM to perform the optimization for you.

## Input / Output Memory Contract

Compiled entry functions mark the input parameter as `readonly` and the input,
execution context, and raw output parameters as `noalias`. These are caller
preconditions used by LLVM optimization, not runtime pointer checks. The
contract applies to `ExecEngine`, `BatchExecEngine`, `AthenaExpression`, and
`AthenaPipeline`, including entries loaded through `LoadCompiled`.

* Input-side callbacks and custom codegen must not modify input memory. Memory
  read through the input must remain unchanged during the compiled entry call;
  output stores or other aliases must not modify it, even after its last read.
* For the `void*` output overloads, memory written through `result` / `OutputNode`
  must not overlap memory read through `entry_arguments` / `EntryArgumentNode`.
  This includes buffers accessed indirectly through struct fields or string /
  list data pointers, not just the top-level argument objects.
* The execution context's mutable bookkeeping must be kept separate from user
  input and output; do not expose that state as an input or output buffer.

The constraint is on the actual bytes accessed, not pointer equality or the
whole allocation. The same allocation, or even the same base pointer, may be
used when input reads and output writes access disjoint regions. For example,
reading only `a[0]` through the input and writing only `a[1]` through the output
is allowed. Reading and writing `a[0]` in the same compiled entry call is not,
even if the read happens first. Different argument pointers do not make an
overlap safe. Shared reads of memory that is not modified are allowed.

The `RetType*` overloads do not forward the result pointer to the compiled
entry; they copy or box the returned value afterward. The input-readonly and
execution-context requirements still apply. In batch execution, the contract
must hold for each entry invoked by `ExecuteAt` or `ExecuteAll`.

Violating this contract is undefined behavior and can produce silent wrong
results because LLVM may reuse or reorder loads. There is no alias check or
guaranteed `RuntimeError`; `Execute` may return `OK`. In-place execution that
reads and writes overlapping input/output regions is not supported. Use a
separate output buffer and copy back after execution when needed.

## Numeric Operation Preconditions

The following numeric operations retain C++-style undefined behavior outside
their valid input ranges. JitFusion does not insert runtime checks for these
preconditions; callers must validate or constrain inputs before execution.
This applies both to directly constructed execution nodes and to Athena DSL
expressions.

| Operation | Required input range |
| --- | --- |
| Integer `abs(x)` | The absolute value must be representable in the return type. `abs(i32)` excludes `INT32_MIN` (`-2147483648`), and `abs(i64)` excludes `INT64_MIN` (`-9223372036854775808`). |
| Signed-integer `Sum` / `GroupSum` | Accumulation uses `i64`. Every partial sum, in input order and separately for each group, must fit in `INT64_MIN..INT64_MAX`; a representable final sum alone is not sufficient. |
| Integer `lhs << count` / `lhs >> count` | `0 <= count < N`, where `N` is the bit width of the left operand after integer promotion. `i8`, `u8`, `i16`, and `u16` promote to `i32`, so their counts must be in `0..31`, as for `i32`/`u32`; `i64`/`u64` allow `0..63`. |
| Floating-point to integer conversion (scalar and list) | Each input value must be finite, and its value after truncation toward zero must be representable in the destination integer type. `NaN`, infinities, and out-of-range truncated values are excluded. |

`abs(i8)` and `abs(i16)` return `i32`, so all values of those input types are
valid, including their signed minima.

For example, `Sum([INT64_MAX, 1, -1])` violates the partial-sum requirement
even though its mathematical final sum fits in `i64`. Signed overflow does
not guarantee wraparound or a `RuntimeError`. Unsigned-integer `Sum` and
`GroupSum` instead accumulate in `u64` with defined modulo `2^64` wraparound.

The shift-count constraint applies to the original count value, before any
narrowing to the left operand's type. Do not rely on truncation or hardware
masking to make an invalid count valid; for example, `1 << 4294967296u64`
violates the precondition.

For a floating-point input `x`, let `t = trunc(x)`. Conversion to a signed
`N`-bit integer requires `-2^(N-1) <= t < 2^(N-1)`; conversion to an unsigned
`N`-bit integer requires `0 <= t < 2^N`. This applies to scalar
`CastI8`/`CastU8` through `CastI64`/`CastU64` with floating-point input, and
to every element of `f32list`/`f64list` passed to `CastI8List`/`CastU8List`
through `CastI64List`/`CastU64List`.
For example, `CastI8(127.9)`, `CastI8(-128.9)`, and `CastU8(-0.9)` are valid
and return `127`, `-128`, and `0`; `CastI8(128.0)`, `CastI8(-129.0)`, and
`CastU8(-1.0)` violate the precondition. These conversions do not promise
saturation or wraparound for invalid inputs.

List cast kernels may be auto-vectorized by the C++ compiler. For invalid
inputs, SIMD and scalar tail paths are not guaranteed to return the same
result; the observed result may depend on the element's position, list
length, compiler options, or target architecture. Disabling vectorization
does not make an invalid conversion defined. These floating-point conversion
preconditions do not apply to string parsing or integer-to-integer casts.

Violating these preconditions is not guaranteed to produce a compilation
error or `RuntimeError`; `Compile` and `Execute` may return `OK`. Undefined
behavior is not limited to an incorrect numeric result: it can also affect
comparisons, control flow, and subsequent execution, and can vary with
optimization, LLVM version, or target architecture. The engine is not a
safety boundary for untrusted expressions or inputs. These operation
preconditions are separate from compile-time literal range and type checks.

## String-to-Integer Casts

String overloads of `CastI8` / `CastU8` through `CastI64` / `CastU64` parse
the entire string as a decimal integer and check the destination type's
range. The corresponding `CastI8List` / `CastU8List` through `CastI64List` /
`CastU64List` overloads apply the same rule to every string element.
Parsing is independent of the host locale. A leading `-` is accepted only
for signed destinations; leading `+`, whitespace, base prefixes such as
`0x`, decimal points, and trailing characters are rejected. Leading zeros
are accepted and do not select octal parsing.

When executed, casts record errors for empty strings, malformed strings,
and out-of-range values. `Execute` returns `RuntimeError` if an error was
recorded. List errors identify the first invalid element using a zero-based
index; an empty list is valid. For example, `CastU8("255")`
succeeds, while `CastU8("300")` and `CastI32("123abc")` fail.

Errors are recorded in the execution context and checked after the JIT
entry returns. A failed scalar cast returns a zero placeholder internally;
a failed list cast returns an empty list internally. These are not valid
results: callers must check the execution status. Subsequent operations or
store callbacks may still run; failure does not guarantee immediate
termination or rollback of side effects.

Upgrade note: string-to-integer casts previously ignored parse errors and
accepted numeric prefixes. Scalar string casts now take a hidden execution
context argument, without changing their DSL signature. Old `SaveCompiled`
artifacts referencing the former scalar string-cast symbols must be
recompiled before loading with the updated registry. List-cast symbols are
unchanged, but saved code uses the updated parsing behavior when loaded.

## String/List Lengths

`StringStruct` and every `*ListStruct` use `uint64_t len`; LLVM represents
these values as `{ptr, i64}`. `Len`, `StringLen`, `CountDistinct`,
`CountBits`, and `GroupCount` return `u64`. `Truncate` and `GetAt` accept
`u64` arguments and retain their `u32` overloads. Scalar `Find` and
`FindSorted` return `u64`; `FindMiss()` returns `UINT64_MAX`.

Caller-provided lengths must describe valid buffers. All intermediate and
result lengths must fit in `uint64_t`, and allocation byte sizes must fit in
`size_t`, including the arena's alignment overhead. `CountBits` requires a
bitmap byte length no greater than `UINT64_MAX / 8`.

Extreme size violations are unsupported. There are no dedicated checks for
length or allocation-byte-size overflow, nor a guaranteed `RuntimeError`.
Violations can cause crashes or memory corruption rather than a clean failure.
There is no allocation-failure recovery or guarantee that an enormous
allocation will succeed.

Group IDs use `u64`: `GroupIndex` returns `u64list`, and `GroupCount`,
`GroupKeys`, `GroupSum`, `GroupMax`, `GroupMin`, and `GroupAvg` consume it.
Existing explicit `u32list` group IDs must be converted to `u64list`.
Position indices also use `u64`: `ListLookupIndex`,
`ListCompactPositions`, `ListCompactIndex`, and `Bucketize` return
`u64list`; the compact functions and `ListGather` consume `u64list` positions.
Existing explicit `u32list` positions must be converted to `u64list`.
Lookup-list and scalar lookup misses share `FindMiss()` (`UINT64_MAX`);
`UINT32_MAX` is no longer a miss sentinel.

This is a C ABI change even on 64-bit targets where the native structures
remain 16 bytes. Rebuild all code and registered callbacks using these
structures. Compiled artifacts now use format version 3; artifacts saved
with the old 32-bit length, group-ID, or position-index ABI are rejected and must be recompiled.

## Batch compilation

If you have many small expressions that all operate on the same inputs, you can compile them together into a single LLVM module with `BatchExecEngine`. All functions share the same JIT engine, so they use fewer memory pages and are slightly faster to initialize overall than compiling each expression in its own `ExecEngine`.

`BatchExecEngine` is declared in `<jitfusion/batch_exec_engine.h>` and is a sibling of `ExecEngine` — use the plain `ExecEngine` for one expression, `BatchExecEngine` for N >= 1 expressions sharing one JIT.

```c++
#include <jitfusion/batch_exec_engine.h>

std::vector<std::unique_ptr<ExecNode>> nodes;
nodes.emplace_back(MakeExpr1());
nodes.emplace_back(MakeExpr2());
nodes.emplace_back(MakeExpr3());

BatchExecEngine exec_engine;
auto st = exec_engine.Compile(nodes, func_registry);

// Execute a single one by index:
RetType r0, r1, r2;
exec_engine.ExecuteAt(0, entry_args, &r0);
exec_engine.ExecuteAt(1, entry_args, &r1);
exec_engine.ExecuteAt(2, entry_args, &r2);

// Or execute all of them in one call (results vector is resized automatically):
std::vector<RetType> results;
exec_engine.ExecuteAll(entry_args, &results);

// For batch-compiled functions with a void return type,
// use the overloads that take a `void*` result pointer instead.
```

Each expression may have its own return type; use `GetReturnType(index)` to introspect, and `GetFunctionCount()` to query how many entries were compiled.

# Optimize
It is more recommended to use this interface.
```c++
  // Applicable to more complex scenarios, users need to use an output node and a custom store function to write data,
  // and it will not return data from the root node. and root node must be the NoOpNode.
  Status Execute(void* entry_arguments, void* result);
```
This function does not return data through the root node; instead, the user provides a pointer for writing, which can be obtained through the OutputNode. This function requires that the root node be the NoOpNode.

It is recommended to divide custom functions into two categories: read-only functions and store functions. Read-only functions can either be data loading functions or computation functions that generate an intermediate variable. It is not recommended for computation functions to directly modify parameter variables; instead, they should return the computation result by generating a new variable. In this case, you can set a read-only attribute for your function, as shown in the code below.

```c++
uint32_t LoadU32(void* entry_arguments, int32_t index) {
  auto* args = reinterpret_cast<uint32_t*>(entry_arguments);
  return args[index];
}

FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kU32);
EXPECT_TRUE(func_registry->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadU32)).ok());
```

When registering a store function, specify which parameter receives the `OutputNode` pointer.
The third parameter of `RegisterStoreCFunc`, `output_arg_position`, is a **1-based** position in the registered C function's signature, not in the JIT entry function's signature. Valid positions range from `1` to the number of parameters; `0` is invalid.
In the example below, `1` selects the first parameter, `output`, of `StoreF32`.

```c++

int32_t StoreF32(void* output, int32_t index, float value) {
  reinterpret_cast<float*>(output)[index] = value;
  return 0;
}

FunctionSignature sign("store", {ValueType::kPtr, ValueType::kI32, ValueType::kF32}, ValueType::kI32);
EXPECT_TRUE(func_registry->RegisterStoreCFunc(sign, reinterpret_cast<void*>(StoreF32), 1).ok());
```

If you find that you have significant overhead in memory allocation, you can perform pooling operations on ExecContext and pass it in using the function below during execution. This way, you can avoid repeatedly allocating memory.

```c++
  Status Execute(ExecContext& exec_ctx, void* entry_arguments, RetType* result);

  Status Execute(ExecContext& exec_ctx, void* entry_arguments, void* result);
```

When you reuse the same `ExecContext` across multiple `Execute(ExecContext&, ...)` calls, you do **not** need to call `exec_ctx.Clear()` yourself: the engine resets the arena and clears any accumulated errors at the end of each call. Overloads without an explicit context destroy their local context at the end of each execution. In batch execution, cleanup happens after **each `ExecuteAt`**, not only after the whole `ExecuteAll` call.

Arena-backed string / list payloads are valid only during the current execution. Store callbacks that need to preserve these values must **deep-copy them into caller-owned storage inside the callback**; merely saving a `StringStruct` / `ListStruct` or its data pointer is insufficient. Do not wait until `Execute` returns to copy the payload. Although `Arena::Reset()` retains the first chunk for reuse, its old contents must not be relied on after cleanup.

This restriction does **not** apply to string / list results returned through `RetType`: the engine copies them into owning `std::string` / `std::vector` values before cleanup, so they remain valid after `Execute` returns and across context reuse.

## Engine options

`ExecEngine` accepts an `ExecEngineOption` struct at construction time. All fields have sensible defaults; tweak them if the defaults don't fit your workload.

| Field | Default | Purpose |
| --- | --- | --- |
| `exec_ctx_arena_alloc_min_chunk_size` | `4096` | Minimum chunk size for the per-execution arena created when you call an `Execute*` overload that does **not** take an explicit `ExecContext`. Ignored for the `ExecContext&` overloads (the caller owns the arena). |
| `dump_ir` | `false` | When `true`, the fully optimized LLVM IR text is captured during `Compile` and made available via `GetIRCode()`. Useful for debugging; avoid enabling in production because serializing a large Module to text is expensive. |
| `fp_math_mode` | `FPMathMode::kStrict` | Floating-point contraction policy for JIT-generated code. `kStrict` disables implicit multiply-add fusion that changes rounding; `kFast` allows fusion where profitable. Neither mode changes precompiled C functions or list kernels. |

Example:

```c++
ExecEngineOption opt;
opt.fp_math_mode = FPMathMode::kStrict;
opt.dump_ir      = true;
ExecEngine exec_engine(opt);
```

### Floating-Point Modes

The default `kStrict` avoids implicit multiply-add fusion that changes the
rounding of an expression such as `a * b + c`. Explicit FMA intrinsics retain
their fused semantics in either mode.

`kFast` allows the JIT backend to fuse multiply-add operations when supported
and profitable. A fused operation rounds once instead of rounding both the
product and the sum, so results can differ, including turning zero into a
small nonzero value. `kFast` is **not** equivalent to `-ffast-math`: it does
not enable approximate reciprocal replacement, reassociation, or assumptions
that ignore NaN, infinities, or signed zero. Custom codegen functions remain
responsible for any floating-point IR flags they explicitly emit.

This option is shared by `ExecEngine`, `BatchExecEngine`, `AthenaExpression`,
and `AthenaPipeline`. It affects JIT-generated code, not the already compiled
bodies of registered C functions or list kernels. Those bodies follow their
own build flags and scalar/SIMD implementations. Performance depends on the
expression and target; there is no guaranteed speedup or list-kernel speedup
from changing this option.

`kStrict` is not a guarantee of bit-for-bit online/offline or cross-platform
agreement. Matching results also requires matching input types, evaluation
and reduction order, contraction policy, math libraries, SIMD implementations,
and floating-point environment. Ordinary generated LLVM floating-point
operations assume the default environment (round-to-nearest, no observable
exception flags); this option does not add support for dynamic rounding modes
or floating-point exception tracking.

**Upgrade note:** the default has changed from `kFast` to `kStrict`. New
compilations may therefore produce different floating-point results. Set
`opt.fp_math_mode = FPMathMode::kFast` explicitly to retain the previous
default's allowance for fusion. The enum values are unchanged; the separate
64-bit length, group-ID, and position-index upgrades require artifact format version 3. `LoadCompiled`
executes the saved machine code and restores
its recorded mode; a constructor option or the new default does not alter
that code. Recompile and save the expression again to apply a different mode.

# Thread safety

The library is designed around a "compile once, execute from many threads" pattern.

* `Compile()` is **not** thread-safe. Call it from exactly one thread and finish it before any `Execute*` call. The same applies to `BatchExecEngine::Compile()`.
* After a successful compile, the `Execute*` / `ExecuteAt*` / `ExecuteAll*` overloads are safe to invoke concurrently from multiple threads on the same engine instance — as long as each thread supplies its own `ExecContext`.
* A single `ExecContext` must **never** be shared across threads.
* The `Execute*` overloads that do not take an explicit `ExecContext` internally construct a fresh one on every call. They remain thread-safe but pay per-call allocation cost; prefer the `ExecContext&` overloads on hot paths.

Recommended pattern for parallel execution: one shared `ExecEngine` plus one `ExecContext` per worker thread.

# Attention
1. If you need to allocate memory that you cannot manage yourself and require the execution engine to manage it for you, register your C function with `RegisterReadOnlyCFuncWithExecCtx`. The function should accept a trailing `void* ctx` parameter (which is the `ExecContext` pointer); the AST does **not** pass it explicitly — codegen automatically forwards the per-execution context. The `ExecContext` carries an arena, so memory allocated through `exec_ctx->arena` is freed automatically when execution ends.

For example:

```c++
using namespace jitfusion;
U32ListStruct CreateU32List(void* ctx) {
  auto* exec_ctx = reinterpret_cast<ExecContext*>(ctx);
  U32ListStruct u32_list;
  u32_list.data = reinterpret_cast<uint32_t*>(exec_ctx->arena.Allocate(sizeof(uint32_t) * 4));
  u32_list.data[0] = 1;
  u32_list.data[1] = 2;
  u32_list.data[2] = 3;
  u32_list.data[3] = 4;
  u32_list.len = 4;
  return u32_list;
}

int main() {
  std::unique_ptr<FunctionRegistry> func_registry;
  FunctionRegistryFactory::CreateFunctionRegistry(&func_registry);
  // User-visible signature has no trailing kPtr; the trailing exec_ctx is
  // injected by codegen at every call site.
  FunctionSignature sign("create_u32_list", {}, ValueType::kU32List);
  func_registry->RegisterReadOnlyCFuncWithExecCtx(sign, reinterpret_cast<void*>(CreateU32List));

  // No ExecContextNode in the AST — codegen wires exec_ctx through.
  auto create_func_node = std::unique_ptr<ExecNode>(
      new FunctionNode("create_u32_list", std::vector<std::unique_ptr<ExecNode>>{}));

  ExecEngine exec_engine;
  auto st = exec_engine.Compile(create_func_node, func_registry);
  if (!st.ok()) {
    std::cerr << st.ToString() << std::endl;
    return 1;
  }
  RetType result;
  st = exec_engine.Execute(nullptr, &result);
  if (!st.ok()) {
    std::cerr << st.ToString() << std::endl;
    return 1;
  }
}
```

# Supported functions

Currently supported function documentation: [function.md](doc/function.md)

# Tools

* athena: An execution engine utilizing DSL in combination with jitfusion. You can find more details in the [athena](athena) directory.
