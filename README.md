# jitfusion
A high-performance execution engine based on LLVM JIT.

## Start Here

| Input / output | API | Example |
| --- | --- | --- |
| One AST root, one returned value | `jitfusion::ExecEngine` | [AST example](examples/exec_engine.cc) |
| Several independent AST roots sharing one JIT module | `jitfusion::BatchExecEngine` | [Batch example](examples/batch_exec_engine.cc) |
| DSL statement sequence, final value returned through `RetType` | `athena::AthenaExpression` | [Expression quick start](athena/README.md#expression-quick-start) |
| DSL programs writing through custom store callbacks | `athena::AthenaPipeline` | [Pipeline quick start](athena/README.md#pipeline-quick-start) |

Compile once, check the compilation status, then execute repeatedly with new
inputs. The registry factory registers the built-in functions; add application
callbacks before compilation. A registry entry describes a C function or LLVM
codegen callback, not a DSL function body.

## Contents

* [Build and install](#build)
* [Platform support](#platform-support)
* [AST usage](#how-to-use)
* [Function registration and type matching](#function-registration-and-type-matching)
* [Custom LLVM codegen](#custom-llvm-codegen)
* [Composite types](#composite-types)
* [Errors and execution lifecycle](#errors-and-execution-lifecycle)
* [Input / output memory contract](#input--output-memory-contract)
* [Numeric operation preconditions](#numeric-operation-preconditions)
* [String-to-integer casts](#string-to-integer-casts)
* [String/list lengths and ABI](#stringlist-lengths)
* [Batch compilation](#batch-compilation)
* [Store callbacks and context reuse](#optimize)
* [Engine options](#engine-options)
* [Compiled artifacts](#compiled-artifacts)
* [Arena allocation](#arena-allocation)
* [Thread safety](#thread-safety)
* [Athena DSL guide](athena/README.md)
* [Built-in function reference](doc/function.md)

# Build
Environment

  * C++17 compiler
  * CMake 3.20 or newer for the CMake commands below
  * llvm 19.1.7
  * googletest (required only when `BUILD_TEST=ON`, the default)
  * xsimd-13.2.0 (optional)

LLVM 19.1.7 is the supported version. Put its `llvm-config` on `PATH`, or
select it explicitly with `-DLLVM_CONFIG=/path/to/llvm-config`. Other LLVM
versions are not supported without adapting and validating the integration.

You can use the following command to check your version.
```bash
llvm-config --version
```

## Platform Support

Platform coverage with LLVM 19.1.7 is as follows. The validated targets use
64-bit pointers and little-endian data.

| Platform | Validation / support status |
| --- | --- |
| Linux x86-64 (SysV ABI) | Supported; Release build and tests run in CI |
| Linux AArch64 | Supported; Release build and tests run in CI |
| macOS AArch64 (Apple Silicon) | Locally validated; not covered by CI |
| macOS x86-64 | ABI handling exists, but this target is not covered by CI or the current local validation; compatibility is not guaranteed |
| Windows x64 (Win64 ABI) | Not supported; string/list aggregate argument and return lowering is not implemented for this ABI |
| RISC-V, PPC64, MIPS64, SystemZ, 32-bit targets, and other OS/ABI combinations | Not supported; native-call ABI handling has not been fully implemented and validated |

LLVM supporting a target does not imply that JitFusion supports its C/C++
ABI. Calls to built-in and registered C functions must agree with the host
compiler's scalar and aggregate calling conventions. String/list callbacks
use the fixed `{data, len}` structures from `type.h`; handling these values
is target-specific, not just a matter of matching their memory layout.
Unsupported targets are not necessarily rejected at compilation time;
successful compilation alone does not establish ABI compatibility.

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

To build just the libraries without GoogleTest:

```bash
cmake -B cmake-build -DBUILD_TEST=OFF
cmake --build cmake-build -j
```

To run the repository tests after building with `BUILD_TEST=ON`:

```bash
./cmake-build/jitfusion_test
./cmake-build/athena_test
```

The repository test binaries are run directly, not registered with CTest.
The standalone examples below do register CTest tests. Optional benchmarks
require Google Benchmark and `-DBUILD_BENCHMARK=ON`; use a Release build.
Generated Athena parser/lexer sources are checked in, so ordinary builds
do not require Flex or Bison.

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
└── share/doc/jitfusion/           # README, Athena guide, function reference, examples
```

Downstream `CMakeLists.txt`:

```cmake
cmake_minimum_required(VERSION 3.20)
project(my_app LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(jitfusion CONFIG REQUIRED)
find_program(LLVM_CONFIG llvm-config)
if(NOT LLVM_CONFIG)
    message(FATAL_ERROR "Put the matching LLVM installation's llvm-config on PATH")
endif()
execute_process(COMMAND ${LLVM_CONFIG} --libdir
    OUTPUT_VARIABLE LLVM_LIBRARY_DIR OUTPUT_STRIP_TRAILING_WHITESPACE)
link_directories("${LLVM_LIBRARY_DIR}")
add_executable(my_app main.cc)
target_link_libraries(my_app PRIVATE jitfusion::jitfusion jitfusion::athena)
# Source: #include "exec_engine.h" or "athena.h"
```

Configure the downstream project with
`cmake -B out -DCMAKE_PREFIX_PATH=/path/to/install`. Installed targets provide
the public header paths, the C++17 requirement, and the LLVM header path used
at build time. The matching LLVM installation must remain available; the
package does not bundle LLVM. Source-tree consumers using `add_subdirectory`
link `jitfusion` / `athena` and use the same `"exec_engine.h"` / `"athena.h"`
includes.

All complete examples can be built as a separate downstream project:

```bash
cmake -S examples -B examples-out -DCMAKE_PREFIX_PATH=/path/to/install
cmake --build examples-out -j
ctest --test-dir examples-out --output-on-failure
```

Each test requires a zero exit status and checks the complete stdout output,
ignoring only final line endings. The `ctest --test-dir` option requires
CMake 3.20 or newer.

Expected example outputs are `200` (AST), `10 20 1.5` (batch AST), `42` (Athena expression), `20 0`
(Athena pipeline), `Ada! 2 3 4` (owned string/list outputs), and `42`
(save/load); the arena-allocation example prints `1 2 3 4`.
[examples/CMakeLists.txt](examples/CMakeLists.txt) is the
complete build configuration. The installed documentation also includes
these sources under `share/doc/jitfusion/examples`.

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

Build and test all seven examples directly from the source tree; no CMake
build or installation is required:

```bash
bazel build //examples/...
bazel test //examples/... --test_output=errors
```

Run an individual example or test:

```bash
bazel run //examples:athena_expression_example
bazel test //examples:athena_expression_test --test_output=all
```

Each test checks the executable's exit status and expected output.
[examples/BUILD.bazel](examples/BUILD.bazel) defines the example targets,
using the same source files as the CMake examples.

# How to use
For DSL input, start with the [Athena quick starts](athena/README.md#quick-start).
The AST API exposes the following node types:

    EntryArgumentNode: A node used to obtain the entry argument variables of a function.

    ExecContextNode: A node used to obtain the context variables of the execution engine. (Legacy — kept for backward compatibility; new code does not need to construct it explicitly because codegen auto-injects exec_ctx for functions registered via `RegisterReadOnlyCFuncWithExecCtx`.)

    ConstantValueNode: Scalar constant node.

    ConstantListValueNode: List constant node.

    UnaryOPNode: Unary operation node.

    BinaryOPNode: Binary operation node.

    FunctionNode: Function node.

    IfNode: If condition node.

    SwitchNode: Switch condition node.

    NoOPNode: Ordered statement sequence. Discards results by default; kLastValue returns the final child's value without changing scope behavior.

    IfBlockNode: Block-level if node. Unlike IfNode (which is an expression returning a value), IfBlockNode is a statement-level control flow node that can modify outer-scope variables within its branches. Athena uses if/elif/else syntax in pipeline mode.

    RefNode: Reference node. Used in expression and pipeline modes to reference a named variable bound in an earlier statement, avoiding redundant subtree cloning and reducing IR bloat.

    OutputNode: Used for optimizing complex scenarios. Data is not returned via a return value but is instead written using a custom store function.

`IfNode`/`SwitchNode` select expression results; they do not support variable
definitions or assignments. `Compile` rejects `NoOPNode` anywhere in their
argument subtrees, including conditions and the default branch. The same rule
applies to both operand subtrees of short-circuit `and`/`or`, even when nested
inside another expression. Bind values outside these expressions and use
`RefNode` to reference them. Use `IfBlockNode`/Athena conditional blocks for
branch-local variables and conditional assignments to outer variables.
Their condition subtrees also reject `NoOPNode`.



In jitfusion, there are the following data types: u8, u16, u32, u64, i8, i16, i32, i64, f32, f64, string, u8list, u16list, u32list, u64list, i8list, i16list, i32list, i64list, f32list, f64list, stringlist. The type u8 corresponds to uint8_t in C, f32 corresponds to float, f64 corresponds to double, and so on. The C structures corresponding to all types can be found in the include/type.h file.


For example, generally speaking, the process of an execution flow graph might look like this.


<div align=center><img src="doc/exec_pipeline_example.png" width="50%" height="50%"></div>
<br/>

Typically, the initial node is a data loading node. After a series of operations in the middle to obtain the desired value, the process is completed with a data storing node at the end.

Data can be read by combining an `EntryArgumentNode` with a custom `FunctionNode`. Writing back is typically done via an `OutputNode` paired with a store function registered through `RegisterStoreCFunc` (see the *Optimize* section below). You can refer to `test/entry_argument_node_test.cc` for more details. For example:

```c++
#include "exec_engine.h"
#include <cstdint>
#include <iostream>
#include <memory>
#include <utility>
#include <vector>

using namespace jitfusion;

int32_t LoadValue(void* data, int32_t index) {
  return static_cast<int32_t*>(data)[index];
}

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
```

Output: `200`. This complete program is also in
[examples/exec_engine.cc](examples/exec_engine.cc), built by the example
CMake project above. `RetType` is a `std::variant`; select the alternative
matching the expression's return type, or use `std::get_if` / `std::visit`
when the type is not known in advance. A mismatched `std::get<T>` throws
`std::bad_variant_access`.

The EntryArgumentNode always returns a pointer value, which is the input parameter passed to the execution engine's `Execute` function. By forwarding this pointer to a custom function, you can read the input under the memory-access contract below. If you want to achieve maximum performance, you can implement the codegen function. You can refer to the implementations in the `src/function` directory for guidance.

The intermediate processes can all be converted into corresponding op nodes, function nodes, condition nodes, etc. Additionally, there are usually multiple execution flows within a single task, and these flows may use the same variables. To achieve maximum optimization, you can have all the store nodes ultimately point to a NoOP node, allowing LLVM to perform the optimization for you.

## Function Registration and Type Matching

Function lookup uses the exact function name and parameter types; the return
type is obtained from the matching registry entry. There is no C++-style
implicit argument conversion or overload ranking. Arithmetic promotion is
separate from function-call matching. For example, Athena
`GetAt([10, 20], 0)` has an `i32` index and does not match the `u32` / `u64`
overloads; use `0u64` or `CastU64(index)`. A list's element type must also
match: `1u8 in [1, 2]` is not an `in(u8, u8list)` call.

`FunctionSignature` must match the C callback's actual parameter types,
parameter order, and return type. Use the fixed-width C++ integer types,
`float` / `double`, and the `StringStruct` / `*ListStruct` types from
`type.h`. Strings and lists cross this boundary by value as `{data, len}`,
not as `std::string` / `std::vector`. Casting the function address to `void*`
does not validate the signature. Overloads differing only by return type
cannot be registered separately.

| Registration | Use |
| --- | --- |
| `RegisterReadOnlyCFunc` | Input-loading or value-computing callback |
| `RegisterReadOnlyCFuncWithExecCtx` | Callback with a trailing physical `void*` context parameter, omitted from the registered DSL signature |
| `RegisterStoreCFunc` | Output-writing callback; `output_arg_position` is 1-based |
| `RegisterCommutativeCFunc` / `WithExecCtx` | Read-only computation where swapping the operands is valid |
| `RegisterLLVMIntrinicFunc` | Custom LLVM IR generation; include `ir_codegen_context.h` for the context |

Check every registration status. An existing name/parameter signature is
rejected unless `allow_override=true` is passed deliberately. An override
can replace the callback, attributes, and implementation kind (C or LLVM
intrinsic), but must keep the return type unchanged. C-to-C overrides also
preserve the implicit execution-context requirement. Use `WithExecCtx` to
override both the natural and explicit-context signatures together. A conflict
on either signature leaves both unchanged. Overrides apply to future
compilations, not existing compiled code; saved artifacts retain their compiled
calls and require compatible linkable dependencies. Each signature is overridden
independently, including explicit-context aliases. Internal-only functions cannot
be called through a `FunctionNode` or overridden. Callbacks must remain callable
for the compiled engine's lifetime; keep any library providing their addresses
loaded. Do not let C++ exceptions escape callbacks.
See [callback and data examples](athena/README.md#callbacks-and-data-lifetime).

### Custom LLVM Codegen

`RegisterLLVMIntrinicFunc` registers a callback that emits LLVM IR during
compilation. Include `ir_codegen_context.h` to access its `IRCodeGenContext`.
For ordinary native callbacks, prefer C-function registration and invocation
through `FunctionNode`; this uses JitFusion's ABI handling on the
[validated platforms](#platform-support).

If a custom codegen callback directly emits a native C/C++ call with
`ctx.builder.CreateCall(...)`, it bypasses JitFusion's internal function-call
emission. The callback author must supply the target ABI's LLVM signature,
calling convention, and parameter/return attributes, including:

* Integer argument and return extension where required by the target ABI,
  especially for `i8`/`u8` and `i16`/`u16`. Do not assume every target has the
  same extension rules or that arguments and returns have identical rules.
* String/list aggregate coercion, register/stack passing, `byval` and alignment
  attributes, and hidden `sret` return pointers where required.
* Consistent ABI attributes on the function declaration and each call site.
  Execution-context arguments must also be supplied explicitly when emitting
  a raw call; `WithExecCtx` registration does not inject them into `CreateCall`.

LLVM lowers the LLVM calling convention to machine code, but does not infer
the missing C/C++ frontend ABI information from a `{ptr, i64}` value or a
function address. ABI mismatches can cause incorrect results or crashes even
when the module passes LLVM verification.

`CodeGen::EmitFunctionCall` is an internal helper in `src/codegen/codegen.h`,
not a public API. Installed headers do not expose it; do not depend on private
headers as a stable extension interface.

### Composite Types

`ValueType` also describes composite types, which nest without limit:
`ValueType::List(t)`, `Set(t)`, `Map(k, v)`, `Struct({t, ...})`, and
`Opaque(name, {t, ...})`. They are interned, so equal structures produce equal
values with equal hashes, and comparing never walks the structure. A list of a
builtin number or string is the builtin list type:
`ValueType::List(ValueType::kI32) == ValueType::kI32List`. Struct fields are
unnamed and identified by position, so `struct<i64, string>` and
`struct<string, i64>` are different types. An opaque type stands for a
structure that other code defines, such as
`ValueType::Opaque("hash_map", {k, v})`, spelled `hash_map<k, v>`; its name and
parameters make up its identity. The name must be an identifier, and not a
builtin type name, `list`, `set`, `map`, or `struct`. The factories return
`ValueType::kUnknown` for an unknown or void element, field, or parameter
type, a struct without fields, or an invalid opaque type name. `ToString()`
gives the canonical spelling, such as `map<string, list<f32list>>`.

`switch (type)` sees the kind. Builtin types keep their `ValueType::k...`
labels; composite types switch as `TypeKind::kList`, `kSet`, `kMap`, `kStruct`,
or `kOpaque`. Inspect the structure with `GetElementType()`, `GetKeyType()`,
`GetMappedType()`, and the field accessors. Types have no ordering, and `<`
does not compile; `std::hash<ValueType>` is provided for hash containers.

C functions and LLVM intrinsics can both take and return composite types. A C
function receives a list that is not a builtin list as a `ListStruct`
(`{void* data, uint64_t len}`), passed by value like the builtin lists, with
`data` pointing to the elements in their own C forms. Sets, maps, structs, and
opaque types have no fixed layout: their values are plain pointers (`void*`) to
whatever the functions that create and read them define. A new structure
therefore needs only an opaque type and the functions that use it. Allocate the
values with the execution context's `arena.Create<T>()`, which runs `~T()` when
the execution ends:

```cpp
// bag<i64>: a std::vector<int64_t> behind a pointer.
void* MakeBag(I64ListStruct values, void* exec_ctx) {
  return static_cast<ExecContext*>(exec_ctx)->arena.Create<std::vector<int64_t>>(values.data,
                                                                                 values.data + values.len);
}
int64_t BagSum(const void* bag) {
  const auto& values = *static_cast<const std::vector<int64_t>*>(bag);
  return std::accumulate(values.begin(), values.end(), int64_t{0});
}

const auto bag = ValueType::Opaque("bag", {ValueType::kI64});
registry->RegisterReadOnlyCFuncWithExecCtx({"MakeBag", {ValueType::kI64List}, bag}, reinterpret_cast<void*>(MakeBag));
registry->RegisterReadOnlyCFunc({"BagSum", {bag}, ValueType::kI64}, reinterpret_cast<void*>(BagSum));
```

In LLVM IR, builtin lists keep their named `{ptr, i64}` types, and other lists
use `ctx.complex_type.list_type`, the same `{ptr data, i64 len}` shape.
Sets, maps, structs, and opaque values are pointers. An entry function must
return void, a number, a string, or a builtin list, so composite values stay
inside the expression.

## Errors and Execution Lifecycle

| Stage | Handling |
| --- | --- |
| Registry creation / function registration | Check `Status::ok()` before compiling |
| Athena parsing / AST validation | Invalid syntax, unknown variables/functions, and type errors return a non-OK `Status`; Athena diagnostics include source line/column |
| JIT compilation / artifact loading | Check the returned status before calling any `Execute*` method |
| Execution with a recorded callback/kernel error | `Execute*` returns `RuntimeError` after the current entry returns |
| Violated unchecked precondition | Undefined or unsupported behavior; no guaranteed error status |

Always inspect `Status::ok()` and use `ToString()` for diagnostics. Do not
execute an engine before a successful `Compile` or `LoadCompiled`. If either
operation fails, the last successfully installed code remains usable; a
fresh engine still has no executable code. Do not consume a failed
execution's result: a scalar or list may contain a placeholder rather than
a valid value. Errors recorded
with `ExecContext::AddError` do not stop the current entry immediately;
later operations and stores may still run. There is no rollback. Batch
`ExecuteAll` continues through the remaining entries and aggregates their
errors; output can be partially written even when the final status is non-OK.

The caller owns input and raw output buffers and keeps them valid throughout
execution. Arena-backed intermediate data expires at the end of the current
execution. `RetType` owns its returned strings/lists; store callbacks must
copy any data they preserve before returning. Contexts are cleared by the
engine after execution, including recorded errors; use the returned status
rather than inspecting `context.errors` afterward.

For efficient repeated execution:

```c++
ExecContext context(4096);
RetType result;
for (auto& input : inputs) {
  auto status = engine.Execute(context, input.data(), &result);
  if (!status.ok()) {
    std::cerr << status.ToString() << '\n';
    return 1;
  }
  // Consume the successful result; no manual context.Clear() is needed.
}
```

This is a usage fragment; the [pipeline example](examples/athena_pipeline.cc)
includes a complete context construction and execution call. Give each
concurrent worker its own context and independent mutable output buffers.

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
| `ListAdd` / `ListSub` / `ListMul` on `i32list` / `i64list` | Every mathematical element result must fit in the signed element type. This applies to both list-scalar and list-list overloads; results are not automatically widened. |
| Signed-integer `Sum` / `GroupSum` | Accumulation uses `i64`. Every partial sum, in input order and separately for each group, must fit in `INT64_MIN..INT64_MAX`; a representable final sum alone is not sufficient. |
| Integer division / modulo | The divisor must be nonzero. Signed operations also exclude the signed minimum divided by `-1`, using the operation's promoted integer type. Literal-zero validation does not check arbitrary runtime divisors. |
| Integer `lhs << count` / `lhs >> count` | `0 <= count < N`, where `N` is the bit width of the left operand after integer promotion. `i8`, `u8`, `i16`, and `u16` promote to `i32`, so their counts must be in `0..31`, as for `i32`/`u32`; `i64`/`u64` allow `0..63`. |
| Floating-point to integer conversion (scalar and list) | Each input value must be finite, and its value after truncation toward zero must be representable in the destination integer type. `NaN`, infinities, and out-of-range truncated values are excluded. |

`abs(i8)` and `abs(i16)` return `i32`, so all values of those input types are
valid, including their signed minima.

For example, `Sum([INT64_MAX, 1, -1])` violates the partial-sum requirement
even though its mathematical final sum fits in `i64`. Signed overflow does
not guarantee wraparound or a `RuntimeError`. Unsigned-integer `Sum` and
`GroupSum` instead accumulate in `u64` with defined modulo `2^64` wraparound.

For example, `ListAdd([2147483647], 1)` and
`ListMul([9223372036854775807i64], 2i64)` violate the signed element-result
requirement. Overflow is unchecked undefined behavior, with no guaranteed
wraparound or `RuntimeError`. This precondition applies with or without SIMD;
observed wraparound in a SIMD batch does not establish a supported behavior
for the operation or its scalar tail.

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
scalar `FindSorted` return `u64`; batch `FindSorted` returns `u64list`.
`FindMiss()` returns `UINT64_MAX`.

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
Position indices also use `u64`: `ListLookupIndex`, batch `FindSorted`,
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

`BatchExecEngine` is declared in `"batch_exec_engine.h"` and is a sibling of
`ExecEngine`; use the plain `ExecEngine` for one expression and
`BatchExecEngine` for N >= 1 expressions sharing one JIT.

```c++
BatchExecEngine engine;
JF_RETURN_NOT_OK(engine.Compile(roots, registry));
ExecContext context(4096);
RetType first;
JF_RETURN_NOT_OK(engine.ExecuteAt(0, context, input.data(), &first));
std::vector<RetType> results;
JF_RETURN_NOT_OK(engine.ExecuteAll(context, input.data(), &results));
```

This fragment belongs inside a `Status`-returning function after constructing
the AST roots, registry, and input. The complete
[examples/batch_exec_engine.cc](examples/batch_exec_engine.cc) builds three
roots with `i32`, `i32`, and `f64` results and prints `10 20 1.5`.
`results` is resized automatically. For void-returning roots that use store
callbacks, select the overload taking a raw `void*` output pointer instead.

Each expression may have its own return type; use `GetReturnType(index)` to introspect, and `GetFunctionCount()` to query how many entries were compiled.

Each root has an independent variable scope; sharing one JIT module does not
make one root's `RefNode` bindings visible to another. `ExecuteAll` invokes
entries in root-vector order. Athena Pipeline grouping is a separate layer
and does [not preserve its input code-string order](athena/README.md#execution-order).

# Optimize
Use the raw-output interface when results should be written through store
callbacks rather than returned and boxed in `RetType`.
```c++
  // For a void-returning root that writes through an OutputNode + store callback.
  Status Execute(void* entry_arguments, void* result);
```
This overload is for a void-returning root, typically a `NoOPNode` in its
default `kDiscard` mode containing store calls. `OutputNode` obtains the
caller-provided output pointer. It is not interchangeable with the `RetType*`
overload for value-returning roots. See the complete
[pipeline example](examples/athena_pipeline.cc).

It is recommended to divide custom functions into two categories: read-only functions and store functions. Read-only functions can either be data loading functions or computation functions that generate an intermediate variable. It is not recommended for computation functions to directly modify parameter variables; instead, they should return the computation result by generating a new variable. In this case, you can set a read-only attribute for your function, as shown in the code below.

```c++
uint32_t LoadU32(void* entry_arguments, int32_t index) {
  auto* args = reinterpret_cast<uint32_t*>(entry_arguments);
  return args[index];
}

FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kU32);
auto status = func_registry->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadU32));
if (!status.ok()) { /* report status.ToString() and stop */ }
```

When registering a store function, specify which parameter receives the `OutputNode` pointer.
The third parameter of `RegisterStoreCFunc`, `output_arg_position`, is a **1-based** position in the registered C function's signature, not in the JIT entry function's signature. Valid positions range from `1` to the number of parameters; `0` is invalid.
The selected parameter must have type `ValueType::kPtr`; invalid positions or non-pointer parameters return `InvalidArgument` during registration.
In the example below, `1` selects the first parameter, `output`, of `StoreF32`.

```c++

void StoreF32(void* output, int32_t index, float value) {
  reinterpret_cast<float*>(output)[index] = value;
}

FunctionSignature sign("store", {ValueType::kPtr, ValueType::kI32, ValueType::kF32}, ValueType::kVoid);
auto status = func_registry->RegisterStoreCFunc(sign, reinterpret_cast<void*>(StoreF32), 1);
if (!status.ok()) { /* report status.ToString() and stop */ }
```

If you find that you have significant overhead in memory allocation, you can perform pooling operations on ExecContext and pass it in using the function below during execution. This way, you can avoid repeatedly allocating memory.

```c++
  Status Execute(ExecContext& exec_ctx, void* entry_arguments, RetType* result);

  Status Execute(ExecContext& exec_ctx, void* entry_arguments, void* result);
```

When you reuse the same `ExecContext` across multiple `Execute(ExecContext&, ...)` calls, you do **not** need to call `exec_ctx.Clear()` yourself: the engine resets the arena and clears any accumulated errors at the end of each call. Overloads without an explicit context destroy their local context at the end of each execution. In batch execution, cleanup happens after **each `ExecuteAt`**, not only after the whole `ExecuteAll` call.

Arena-backed string / list payloads are valid only during the current execution. Store callbacks that need to preserve these values must **deep-copy them into caller-owned storage inside the callback**; merely saving a `StringStruct` / `*ListStruct` or its data pointer is insufficient. Do not wait until `Execute` returns to copy the payload. Although `Arena::Reset()` retains the first chunk for reuse, its old contents must not be relied on after cleanup.

This restriction does **not** apply to string / list results returned through `RetType`: the engine copies them into owning `std::string` / `std::vector` values before cleanup, so they remain valid after `Execute` returns and across context reuse.

## Engine options

`ExecEngine` accepts an `ExecEngineOption` struct at construction time. All fields have sensible defaults; tweak them if the defaults don't fit your workload.

| Field | Default | Purpose |
| --- | --- | --- |
| `exec_ctx_arena_alloc_min_chunk_size` | `4096` | Minimum chunk size for the per-execution arena created when you call an `Execute*` overload that does **not** take an explicit `ExecContext`. Ignored for the `ExecContext&` overloads (the caller owns the arena). |
| `dump_ir` | `false` | When `true`, the fully optimized LLVM IR text is captured during `Compile` and made available via `GetIRCode()`. Useful for debugging; avoid enabling in production because serializing a large Module to text is expensive. |
| `fp_math_mode` | `FPMathMode::kStrict` | Floating-point contraction policy for JIT-generated code. `kStrict` disables implicit multiply-add fusion that changes rounding; `kFast` allows fusion where profitable. Neither mode changes precompiled C functions or list kernels. |
| `enable_save_compiled` | `false` | Capture and retain compiled object bytes so `SaveCompiled` can serialize them. Set before compilation; incurs extra memory/copying cost. |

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

`ListExp` evaluates every element with `std::exp`; it does not use xsimd.

`ListLog`, `ListLog2`, and `ListLog10` do not add compatibility
handling for subnormal inputs or results. Their behavior follows the underlying
math implementation; SIMD batches and the scalar tail may produce different
results for these values, even in `kStrict` mode.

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

## Compiled Artifacts

`ExecEngine` and `BatchExecEngine` can save compiled machine code and reload
it without repeating AST compilation and optimization. Athena's public
wrappers do not expose `SaveCompiled` / `LoadCompiled`.

The complete [save/load example](examples/save_load.cc) prints `42`. It
destroys the producer engine, creates a new registry with the same custom
function signature, loads the saved bytes, and executes the consumer.
The essential API sequence is:

```c++
ExecEngineOption option;
option.enable_save_compiled = true;
ExecEngine producer(option);
JF_RETURN_NOT_OK(producer.Compile(root, registry));
std::string bytes;
JF_RETURN_NOT_OK(producer.SaveCompiled(&bytes));

ExecEngine consumer;
JF_RETURN_NOT_OK(consumer.LoadCompiled(bytes, new_registry));
RetType result;
JF_RETURN_NOT_OK(consumer.Execute(nullptr, &result));
```

This fragment belongs inside a `Status`-returning function. `bytes` is binary
data, not text; preserve its exact size when storing it. `new_registry` must
register all referenced C callbacks with the original names, parameter and
return types, context injection, and ABI; their addresses may differ. Custom
IR-generation callbacks are not rerun when loading machine code.

On success, `SaveCompiled(&bytes)` replaces the string with exactly one
artifact, even when it already contains data. Repeated saves do not append
artifacts. On a non-OK status, the output string is unchanged.

`Compile` and `LoadCompiled` build or link the replacement in a temporary JIT
and install it only on success. A non-OK status leaves the previous code,
batch entries and return types, IR, options, and captured object bytes
unchanged. `SaveCompiled` still saves the last successful compilation if
its object bytes were captured and it is still installed. Replacement
temporarily requires memory for both JITs, but adds no checks to the
execution path.

Artifacts use format version 3 and the 64-bit string/list/index ABI. The
engine mode, LLVM version, target triple, and CPU are checked on load.
Single and batch artifacts are not interchangeable. Leave
`LoadCompiledOptions` compatibility checks enabled unless you have validated
the hosts' compatibility; disabling a check can lead to illegal instructions
or silent wrong results. Never load artifacts from an untrusted source: they
contain executable machine code.

`GetIRCode()` is available only after compiling with `dump_ir=true`; it is
empty after a successful load. Its `std::string_view` borrows engine-owned
storage. Copy it to `std::string` if the text must outlive a successful
compile, successful load, or engine destruction. A failed compile or load
preserves the old IR and its view. An engine loaded through `LoadCompiled`
cannot resave the object bytes. Compilation capture is disabled by default,
and changing options afterward cannot retroactively capture an existing
compilation. The loaded code retains its saved floating-point policy.

# Thread safety

The library is designed around a "compile once, execute from many threads" pattern.

* `Compile()` and `LoadCompiled()` are **not** thread-safe. Neither may run concurrently with any other method on the same engine. Finish compilation or loading before starting execution, and stop all users before replacing the code. This applies to both engine classes; Athena exposes only `Compile`.
* After a successful compile or load, the `Execute*` / `ExecuteAt*` / `ExecuteAll*` overloads are safe to invoke concurrently from multiple threads on the same engine instance, as long as each thread supplies its own `ExecContext`.
* A single `ExecContext` must **never** be shared across threads.
* The `Execute*` overloads that do not take an explicit `ExecContext` internally construct a fresh one on every call. They remain thread-safe but pay per-call allocation cost; prefer the `ExecContext&` overloads on hot paths.

Recommended pattern for parallel execution: one shared `ExecEngine` plus one `ExecContext` per worker thread.
Keep mutable output buffers independent, or synchronize their access.
Application callbacks are also responsible for their own shared state.
Do not destroy the engine or unload callback libraries during execution.

## Arena Allocation

Use `RegisterReadOnlyCFuncWithExecCtx` for value-producing callbacks that
need temporary storage. The registered signature omits the final context
argument, but the physical C callback accepts `void* context` as its last
parameter. Codegen injects the current `ExecContext`; no `ExecContextNode`
is needed in the AST or DSL call.

[examples/arena_list.cc](examples/arena_list.cc) is a complete program that
allocates four `uint32_t` values in the execution arena, registers a zero-arg
`create_list` function, and returns an owning vector through `RetType`.
It prints `1 2 3 4` after execution and arena cleanup. Its callback is:

```c++
U32ListStruct CreateU32List(void* context) {
  auto* exec_context = static_cast<ExecContext*>(context);
  auto* data = reinterpret_cast<uint32_t*>(exec_context->arena.Allocate(sizeof(uint32_t) * 4));
  if (data == nullptr) {
    exec_context->AddError("failed to allocate example list");
    return {nullptr, 0};
  }
  for (uint32_t i = 0; i < 4; ++i) {
    data[i] = i + 1;
  }
  return {data, 4};
}
```

The example's null check does not establish general allocation-failure
recovery for built-in kernels; their size and allocation preconditions
still apply. `Arena::Allocate(0)` returns nullptr for an empty buffer.
Store callbacks must copy arena-backed data before returning, as shown in
[the string/list example](examples/string_list.cc).

# Supported functions

Currently supported function documentation: [function.md](doc/function.md)

# Tools

* athena: An execution engine utilizing DSL in combination with jitfusion. You can find more details in the [athena](athena) directory.
