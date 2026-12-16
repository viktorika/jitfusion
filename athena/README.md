# athena

An execution engine utilizing DSL in combination with jitfusion.

## Contents

* [Quick start](#quick-start)
* [DSL rules](#dsl-rule)
* [Operators and precedence](#logical-operator-precedence)
* [Control flow and truth values](#control-flow-and-truth-values)
* [Variables and scopes](#variables-and-scopes)
* [String literals](#string-literals)
* [Integer types and list literals](#integer-types)
* [Floating-point literals](#floating-point-literals)
* [Function calls and type matching](#function-calls-and-type-matching)
* [Execution APIs](#execution-api)
* [Expression variables](#expression-variables)
* [Pipeline execution order](#execution-order)
* [Callbacks and data lifetime](#callbacks-and-data-lifetime)
* [Errors and diagnostics](#errors-and-diagnostics)
* [Built-in functions](../doc/function.md)

# How to use
Athena ships two sibling classes, picked by the shape of your DSL code:

* `AthenaExpression` — "one expression, one return value".
  `#include "athena.h"`, construct `AthenaExpression athena;`,
  call `athena.Compile(code, registry)` with a single `std::string`.
* `AthenaPipeline` — "multiple pipeline statements, writing through custom
  store functions".
  `#include "athena.h"`, construct `AthenaPipeline athena;`,
  call `athena.Compile(codes, registry)` with a `std::vector<std::string>`.

Both classes live in `namespace athena`, are declared in the same header
`athena/athena.h`, and depend on the <span style="color:red">athena target</span>.

## Quick Start

Build and install JitFusion as described in the
[main README](../README.md#install), with matching LLVM 19.1.7 available.
The programs below include `"athena.h"`, supported by both the installed
CMake targets and the source-tree targets. When embedding the source tree
with `add_subdirectory`, link the `athena` target.

### Expression Quick Start

[examples/athena_expression.cc](../examples/athena_expression.cc) is a
complete program that loads one input value and returns twice that value:

```c++
#include "athena.h"
#include <cstdint>
#include <iostream>
#include <memory>

using namespace athena;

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
```

Output: `42`. The final DSL statement has type `i32`, so the matching
`RetType` alternative is `int32_t`. Use `std::get_if` or `std::visit` when
the result type is not known in advance. Strings and lists returned through
`RetType` are owning `std::string` / `std::vector` values.

### Pipeline Quick Start

[examples/athena_pipeline.cc](../examples/athena_pipeline.cc) registers a
store callback and compiles two independent programs. Both programs may
use a variable named `x`; their scopes are independent. They write separate
output elements and do not depend on execution order.

```c++
#include "athena.h"
#include <array>
#include <cstdint>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

using namespace athena;

int32_t LoadValue(void* data, int32_t index) {
  return static_cast<int32_t*>(data)[index];
}

void StoreValue(void* output, int32_t index, int32_t value) {
  static_cast<int32_t*>(output)[index] = value;
}

int main() {
  std::unique_ptr<FunctionRegistry> registry;
  auto status = FunctionRegistryFactory::CreateFunctionRegistry(&registry);
  if (!status.ok()) {
    std::cerr << status.ToString() << '\n';
    return 1;
  }
  status = registry->RegisterReadOnlyCFunc(
      FunctionSignature("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kI32),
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
         if (x > 0) { y = x * 2; }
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
```

Output: `20 0`. Keep input and output memory separate where their accessed
bytes would overlap. Reuse `context` for subsequent calls on the same
thread; the engine clears it automatically after execution. The
`exec_ctx_arena_alloc_min_chunk_size` option does not size an explicitly
constructed context; choose its constructor argument yourself.

### Build the Examples

The standalone [example CMake project](../examples/CMakeLists.txt) uses
`find_package(jitfusion CONFIG REQUIRED)` and links the exported
`jitfusion::athena` target. From the repository root:

```bash
cmake -S examples -B examples-out -DCMAKE_PREFIX_PATH=/path/to/install
cmake --build examples-out -j
ctest --test-dir examples-out --output-on-failure
./examples-out/athena_expression_example
./examples-out/athena_pipeline_example
```

The matching `llvm-config` must be on `PATH`; it selects the LLVM library
directory for the example executables. The project also tests AST usage,
string/list ownership, and compiled-artifact save/load.

## DSL Rule

* 1.Each pipeline code string contains a sequence of statements. Assignment and expression statements end with a semicolon ";"; block-level conditionals do not. Statements within one pipeline follow DSL statement order and control-flow semantics; execution order between pipeline code strings is not guaranteed (see [Execution order](#execution-order)).

* 2.The format of a statement must be constructed as follows: {ID} = {Expression}, where ID is understood as a variable name and Expression is an expression. Of course, you can also use just an expression without an ID, and it is still valid. You can also use `let` to declare a constant variable: `let {ID} = {Expression}`. A `let`-declared variable cannot be reassigned later (including inside conditional branches). Attempting to reassign a `let` variable or redeclare an existing variable with `let` will result in a compile-time error.

* 3.Expressions support function calls `{function_name}({arg1}, {arg2}, ...)` and conditional expressions `if({condition}, {true_expression}, {false_expression})` and `switch({case1}, {value1}, {case2}, {value2}, ..., {default_value})`. These conditional expressions select a value; they are distinct from the block-level conditional statements below.

* 4.Block-level conditional statements use `if`/`elif`/`else` (only available in pipeline mode, not in expression mode). Unlike the expression-level `if(condition, then_value, else_value)`, these blocks can modify outer-scope variables within their branches. The recommended syntax is:

```
x = 1;
result = 0;
if (x > 0) {
  result = 1;
} elif (x < 0) {
  result = -1;
} else {
  result = 0;
}
```

Variables modified inside branches must maintain the same type as their
original declaration. Nested conditional blocks are also supported.
Parentheses around block conditions are optional, but braces are required.
Use `elif` for additional conditions; `else if` is not supported.
For compatibility with existing programs, `when condition { ... }` remains
accepted as an alias for block-level `if`. New code should use `if`.
Additional conditional branches are optional; at most one final `else` is
allowed. A completed chain has no trailing semicolon.
Every branch body must contain at least one statement. Empty blocks and
blocks containing only comments are syntax errors; a standalone `;` is not
a valid statement. The expression form `if()` requires exactly three
arguments; other argument counts are syntax errors.

* 5.You can obtain the input parameter pointer through the `entry_arg` name and the output parameter pointer through the `output` name. (The `exec_ctx` identifier is also still recognised as a legacy keyword that materialises the `ExecContext` pointer; new code does not need to pass it because functions registered via `RegisterReadOnlyCFuncWithExecCtx` get it injected by codegen.)

* 6.Comments are supported in two C/C++ styles:
  * Line comments start with `//` and extend to the end of the line.
  * Block comments are wrapped in `/* ... */` and may span multiple lines.

  Comments are stripped during lexing and have no effect on AST, type checking
  or codegen. They are also ignored inside string literals (i.e., `//` and
  `/*` appearing inside `"..."` / `'...'` are treated as plain characters).

  Example:

  ```
  // a leading comment
  a = 1 /* inline */ + 2;   // trailing comment
  /* a multi-
     line comment */
  r = a;
  ```

### Logical Operator Precedence

The following table lists operator groups from highest to lowest precedence.
Binary operators in the same row associate left-to-right; unary operators
nest right-to-left. Parentheses override precedence.

| Operators | Meaning |
| --- | --- |
| `(expression)`, function calls | Grouping and calls |
| Unary `+`, `-`, `~`, `not` / `!` | Unary numeric, bitwise, and logical operations |
| `*`, `/`, `%` | Multiplication, division, remainder |
| Binary `+`, `-` | Addition/subtraction; `+` also concatenates strings or same-type lists |
| `<<`, `>>` | Shifts |
| `<`, `<=`, `>`, `>=` | Ordering comparisons |
| `==`, `!=` / `<>` | Equality comparisons |
| `&` | Bitwise AND |
| `^` | Bitwise XOR |
| `\|` | Bitwise OR |
| `in` | Membership |
| `and` / `&&` | Short-circuit logical AND |
| `or` / `\|\|` | Short-circuit logical OR |

Assignment is statement syntax, not an expression operator. Comparison
chains do not have Python semantics: `a < b < c` means `(a < b) < c`.
Use `a < b and b < c` to test an interval.

`not` and `!` are equivalent unary operators, following C++ logical-negation
precedence. They bind more tightly than binary arithmetic, comparison, membership
(`in`), `and`, and `or` operators. In particular:

```text
not a == b       // parsed as (not a) == b
not a in values  // parsed as (not a) in values
```

To negate an entire comparison or membership test, use parentheses:

```text
not (a == b)
not (a in values)
```

The same rules apply to `!`. Unlike Python, Athena does not give keyword
`not` a lower precedence than comparisons or membership tests. For example,
with `a = 2u8; b = 3u8;`, `not a == b` returns 0, whereas `not (a == b)`
returns 1. Membership is a DSL operator, not a built-in C++ operator.

### Control Flow and Truth Values

Conditions must be numeric. Zero, including `-0.0`, is false; nonzero
numbers, infinities, and NaN are true. Strings, lists, and pointers are not
implicitly truthy. Logical and comparison results are `u8` values 0 or 1,
not a separate `bool` type; the literals `true` and `false` also have type
`u8`.

`and` / `&&` evaluates its right operand only when its left operand is true.
`or` / `||` evaluates its right operand only when its left operand is false.
Both return a truth value, not one of their operands.

`if(condition, then_value, else_value)` evaluates the condition and only
the selected value expression. `switch(condition1, value1, condition2,
value2, ..., default_value)` tests conditions in order and evaluates only
the first matching value, or the default. It is not C++'s selector/case
switch syntax. All branches are type-checked even when a condition is a
constant. Branch result types must be identical or compatible numeric types.

Block-level `if` / `elif` evaluates
conditions in order and executes at most one body;
an optional `else` runs if none match. With no match and no `else`, outer
variables retain their previous values. Ordinary function calls do not
provide conditional argument evaluation; put expensive or fallible work
inside an `if()` / `switch()` branch or a conditional block body when it
must be conditional.

### Variables and Scopes

Identifiers match `[a-zA-Z][a-zA-Z_0-9]*` and are case-sensitive. A leading
underscore is not accepted. Keywords and `entry_arg`, `output`, and
`exec_ctx` cannot be used as variable names.

Names become visible after their assignment; referring to a missing name
is a compile error. Reassigning an existing name must preserve its type.
`let` makes a binding immutable, including in nested branches, and cannot
redeclare a visible name. A plain assignment to an existing outer name
updates that name rather than declaring a new shadowing variable.

A variable first defined in a conditional block body is local to that body
and its nested blocks. It is not visible in sibling branches or
after the chain. Initialize a variable before the chain if it must survive:

```text
r = 0;
if (true) { local = 2; r = local; }
// r is visible here; local is not.
```

Each code string passed to `AthenaPipeline::Compile` has an independent
scope, even if grouping places multiple strings in one compiled entry.
One string cannot reference another string's variables. Put dependent
statements in a single string.

### String Literals

Double-quoted strings decode C++ narrow-string escapes. Athena single-quoted
strings use the same rules. Supported escapes are
`\\`, `\"`, `\'`, `\?`, `\a`, `\b`, `\f`, `\n`, `\r`, `\t`, and `\v`.
Octal escapes use up to three digits, and hexadecimal escapes (`\x` followed by
hexadecimal digits) consume all consecutive hexadecimal digits. Both encode a
single byte, including `\0`. Unicode escapes use `\u` with four hex digits or
`\U` with eight and are encoded as UTF-8. Invalid escapes are parse errors.
Ordinary quoted strings cannot contain literal line breaks.

Raw strings use C++ spelling, such as `R"(text)"` or `R"tag(text)tag"`. They
preserve backslashes, quotes and line breaks. A custom delimiter can contain
up to 16 characters. Use one when the text contains the default closing
sequence `)"`.

Previously, ordinary quotes preserved backslashes. For existing values that
need those bytes, switch to a raw literal, or escape each literal backslash
as `\\` in an ordinary literal. For example, `StringLen("\n")` now returns
1, and `StringLen(R"(\n)")` returns 2.

### Integer Types

An integer literal without a suffix uses `i32` if its value fits, otherwise
`i64`. Values above `INT64_MAX` are rejected. The literal's type is determined
before unary minus is applied, so `-2147483648` has type `i64`.

The DSL's fixed-width suffixes (`i8`, `i16`, `i32`, `i64`, `u8`, `u16`, `u32`,
`u64`) specify the literal's exact type. Its positive value must fit that type,
even when preceded by `-`: `-128i8` and `-2147483648i32` are rejected. A signed
minimum can instead be expressed using `CastI8(-128)`, `CastI32(-2147483648)`,
or `-9223372036854775807i64 - 1i64`.

Scalar arithmetic follows C++ integer promotion with a 32-bit `int`: `i8`,
`u8`, `i16`, and `u16` promote to `i32` under unary `+`, `-`, `~` and integer
binary arithmetic and bitwise operations. Mixed numeric operands use the
usual arithmetic conversions. Shift results use the promoted left operand's
type, independently of the right operand's type. For example, `255u8 + 1u8`
and `255u8 << 1i64` both return `i32`, while `-1i32 + 1u32` returns `u32`.

`if()` and `switch()` preserve identical branch types; differing numeric
branch types use the common arithmetic type. Logical and comparison results
remain `u8` in the DSL rather than C++ `bool`.

All supported integer literals remain decimal, including those with leading
zeros; C++ octal/hexadecimal syntax and standard suffixes are not introduced.
List literals accept numbers with unary `+` or `-` and parentheses, as well
as strings. Element types follow C++ `std::array` deduction: every element's
result type must be identical, without automatic common-type conversion.
For example, `[-1, 2]` is an `i32list`, `[1i8, 2i8]` is an `i8list`, and
`[-1i8, +2i8]` is an `i32list` because unary signs promote small integers.
`[-1i8, 2i8]` is rejected because the element types differ. Use
`CastI8List([-128, 127])` for a narrow signed list, and
`[1i64, 3000000000]` rather than `[1, 3000000000]` for wide integers.
Variables, function calls and binary expressions are not list elements.
An empty list literal `[]` is not accepted because it has no element type.
Use, for example, `Truncate([0i32], 0u64)` for an empty `i32list`, or return a
typed empty list from a registered callback.

### Floating-Point Literals

Decimal floating-point literals support a fractional part, an exponent, or
both: `1.5`, `.5`, `5.`, `1e20`, `1E+20`, and `1.5e-3`. The default type is
`f64`; suffixes `f32` and `f64` select the corresponding type, including
`1e20f32` and `42f64`. A leading sign is a unary operator, while the sign
after `e` or `E` belongs to the exponent. These forms also work in lists,
such as `[-1e-3, +2E2]`. Out-of-range values are parse errors.

Parsing always uses `.` as the decimal point, independent of the host locale.
Values are rounded directly to the selected `f32` or `f64` precision using
round-to-nearest, ties-to-even. Nonzero subnormal results are supported,
including `5e-324` and `1e-40f32`. Overflow and nonzero literals that round
to zero are parse errors; zero literals such as `0e-400` remain valid.

`AthenaExpression` and `AthenaPipeline` use `ExecEngineOption::fp_math_mode`,
which now defaults to `kStrict`. `kFast` explicitly allows implicit multiply-add
fusion in JIT-generated code; it does not change precompiled list kernels or
guarantee online/offline agreement. See
[Floating-Point Modes](../README.md#floating-point-modes) for the contract and
upgrade notes.

### Numeric Operation Preconditions

Scalar integer `abs`, shifts (`<<` / `>>`), and floating-point to integer
casts have unchecked input constraints, documented in
[Numeric Operation Preconditions](../README.md#numeric-operation-preconditions).
The absolute value must fit the return type, shift counts must be nonnegative
and less than the promoted left operand's bit width, and floating-point casts
require a finite input whose truncated value fits the target integer type.

Violations have undefined behavior, as in C++, and are not guaranteed to
produce a compile-time error or `RuntimeError`. Validate or constrain inputs
upstream; do not rely on wraparound, saturation, or a particular result for
invalid inputs. Literal range checks during parsing do not establish that
subsequent operations satisfy these constraints.

### String-to-Integer Casts

String overloads of integer `Cast*` and `Cast*List` functions require a
complete decimal integer within the destination type's range. Executed casts
record errors for empty strings, overflow, whitespace, leading `+`, base
prefixes, and trailing characters; a leading `-` is accepted for signed
destinations. `Execute` returns `RuntimeError` when an error was recorded.
List errors include a zero-based element index, and empty lists are valid.
See [String-to-Integer Casts](../README.md#string-to-integer-casts) for error
propagation and compiled-artifact upgrade notes. Numeric literal parsing
is separate and continues to report invalid literals during compilation.

### Function Calls and Type Matching

Built-ins are registered by `FunctionRegistryFactory`; custom functions must
be registered before `Compile`. Names are case-sensitive. Calls match the
function name and exact parameter types, not C++ implicit-conversion rules.
The arithmetic promotions described above do not convert function arguments
to fit a signature.

```text
GetAt([10, 20], 0u64);       // accepted: GetAt(i32list, u64)
GetAt([10, 20], CastU64(0)); // accepted: explicit conversion
// GetAt([10, 20], 0);      // rejected: no GetAt(i32list, i32)
// 1u8 in [1, 2];           // rejected: u8 versus i32list
1u8 in [1u8, 2u8];         // accepted
```

Use literal suffixes or `Cast*` / `Cast*List` explicitly. C callbacks must
use the matching physical C++ types, including `{data, uint64_t len}` string
and list structs. Overloads cannot differ only by return type. See the
[registration contract](../README.md#function-registration-and-type-matching)
and [function reference](../doc/function.md) for supported signatures.

## Execution API

`AthenaExpression` — expression mode:
```c++
  // Applicable to simple scenarios, the program will not actually use a custom store function to write data. Instead,
  // the result will be returned, similar to expression scenarios.
  Status Compile(const std::string& code, const std::unique_ptr<FunctionRegistry>& func_registry);
  Status Execute(void* entry_arguments, RetType* result);
  Status Execute(ExecContext& exec_ctx, void* entry_arguments, RetType* result);
```

`AthenaPipeline` — pipeline mode:
```c++
  // Applicable to complex scenarios where multiple pipelines are computed simultaneously. Each pipeline writes data
  // using a custom function, and results are not returned. This is similar to feature processing scenarios.
  Status Compile(const std::vector<std::string>& code, const std::unique_ptr<FunctionRegistry>& func_registry);
  Status Execute(void* entry_arguments, void* result);
  Status Execute(ExecContext& exec_ctx, void* entry_arguments, void* result);
```

`AthenaExpression` returns the final statement's non-void value through
`RetType` and is intended for read-only computations. Use `AthenaPipeline`
for output-writing programs. Pipeline assignments and intermediate
computations do not need store functions; call a registered store only at
the points where data should be written to `output`. The engine groups and
optimizes the programs but does not return their final values through
`RetType`.

### Expression Variables

Expression mode evaluates statements in source order and returns the value of
the final statement, whether it is an assignment or a standalone expression.
The program must be nonempty and end with a non-void expression. Conditional
blocks remain available only in pipeline mode; expression-level
`if(condition, then_value, else_value)` is supported in both modes.

An assignment evaluates its right-hand side before binding its name. A variable
reference uses that binding instead of cloning and reevaluating the defining
expression. For example, `a = 1; b = a; a = a + 1; b;` returns 1, while ending
the same program with `a;` returns 2. Reassignments must preserve the variable's
type, and `let` bindings cannot be reassigned. Every statement is type-checked,
including statements whose values are unused.

Previously, expression mode expanded variable references into copies of their
defining expressions and compiled only the final expression. Assignments are
now eager: `x = Len(ListAdd([1], [1, 2])); if(false, x, 7u64);` reports a runtime
error from the earlier assignment. To make that computation conditional, keep
it inside the branch: `if(false, Len(ListAdd([1], [1, 2])), 7u64);`. Inline
`if()`, `switch()`, `and`, and `or` keep their existing conditional evaluation
semantics. LLVM may eliminate unused computations when doing so is valid.

### Execution order

`AthenaPipeline::Compile(codes, registry)` treats each element of `codes` as
an independent pipeline. The engine groups pipelines before execution, and
**does not guarantee execution in the order of the input vector**. Do not
assume that `codes[0]` runs before `codes[1]`, even if that order happens to
hold for a particular input or build.

This applies to ordering between pipeline code strings, not to the DSL
statement order and control-flow semantics within a single pipeline.
Pipelines must not depend on other pipelines' side effects in the same
`Execute` call. In particular, do not rely on one pipeline reading data
written by another, or on a particular final writer when multiple pipelines
store to the same output location. Use independent output locations. For
order-dependent calculations, put them in one pipeline and express data
dependencies through variables, or execute dependent stages in separate
calls in the required order.

### Callbacks and Data Lifetime

The [main memory contract](../README.md#input--output-memory-contract)
applies to both Athena classes. Input bytes that are read must not be
modified during execution; output writes must not overlap those reads.
These are unchecked optimization preconditions, not pointer checks.

The `ExecContext&` overloads allow reuse of an arena: construct
`ExecContext context(4096)` and pass it to repeated executions on one thread.
The engine resets it after each compiled entry, also on recorded runtime
errors. Do not manually clear it between calls or share it between workers.
Compile once before starting concurrent execution; do not compile or destroy
the engine while another thread is executing it. Mutable application output
and callback state also require appropriate ownership or synchronization.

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


The registration snippets above are fragments; the quick starts contain
complete programs. For string/list callbacks, use `StringStruct` /
`*ListStruct`, not `std::string` / `std::vector` in the registered ABI.
Lengths count bytes for strings and elements for lists. Strings need not
be NUL-terminated and may contain embedded NUL bytes; use `len`, not
`strlen`. A zero length permits `data == nullptr`; do not dereference it
or pass it to routines requiring a valid pointer. `StringLen` counts bytes,
not Unicode characters.

Input callbacks may borrow storage from caller-owned strings/vectors that
remain valid throughout execution. Computed payloads may use the context
arena via `RegisterReadOnlyCFuncWithExecCtx`; the C callback has a final
`void* context` parameter, omitted from the DSL signature. Never return
pointers into callback-local strings, vectors, or stack buffers.

Arena-backed results expire when the current execution ends. A store that
preserves a string/list must deep-copy it inside the callback, rather than
save its struct or pointer. For example:

```c++
void StoreName(void* output, StringStruct value) {
  auto& name = static_cast<Output*>(output)->name;
  if (value.len == 0) {
    name.clear();
  } else {
    name.assign(value.data, static_cast<size_t>(value.len));
  }
}
```

Here `Output` is a caller-owned struct containing `std::string name`.
[examples/string_list.cc](../examples/string_list.cc) provides the complete
input struct, load callbacks, string/list deep-copy stores, registration,
and execution. Its output is `Ada! 2 3 4`, read safely after execution.
Results returned through `RetType` are copied into owning C++ values before
arena cleanup and need no store callback.

### Errors and Diagnostics

Check every registry, compilation, and execution status. Parsing, unknown
variables/functions, and type mismatches fail compilation; `ToString()`
includes source line/column information for DSL diagnostics. Runtime errors
recorded by kernels or context-aware callbacks are reported after the
current entry returns, not at the exact failing operation. Stores may still
run; Pipeline execution continues through other entries and aggregates
errors. A failure is not a transaction rollback.

Do not consume returned values or treat raw outputs as complete when the
execution status is non-OK. Do not execute before successful compilation.
A failed recompilation leaves the last successfully compiled program usable.
Unchecked numeric, buffer, allocation, and aliasing preconditions do not
guarantee a clean error or `RuntimeError`;
the engine is not a safety boundary for untrusted DSL or input. See
[errors and lifecycle](../README.md#errors-and-execution-lifecycle) and
[numeric preconditions](../README.md#numeric-operation-preconditions).

For IR inspection, set `ExecEngineOption::dump_ir=true` before constructing
Athena and compiling, then call `GetIRCode()`. It is empty by default. Both
Athena classes accept the engine options, including floating-point mode,
but do not expose the engine's save/load API.

`GetIRCode()` returns a borrowed `std::string_view` owned by Athena's engine.
Copy it to `std::string` if the text must outlive a successful recompilation
or engine destruction. Do not inspect IR while another thread is compiling.

For more details, refer to the tests in `athena/test/` and the
[thread-safety contract](../README.md#thread-safety).

# Supported functions

Currently supported function documentation：[function.md](../doc/function.md)
