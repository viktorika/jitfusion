# athena

An execution engine utilizing DSL in combination with jitfusion.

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

## DSL Rule

* 1.Each pipeline code string contains a sequence of statements, with each statement ending with a semicolon ";". Statements within one pipeline follow DSL statement order and control-flow semantics; execution order between pipeline code strings is not guaranteed (see [Execution order](#execution-order)).

* 2.The format of a statement must be constructed as follows: {ID} = {Expression}, where ID is understood as a variable name and Expression is an expression. Of course, you can also use just an expression without an ID, and it is still valid. You can also use `let` to declare a constant variable: `let {ID} = {Expression}`. A `let`-declared variable cannot be reassigned later (including inside `when` branches). Attempting to reassign a `let` variable or redeclare an existing variable with `let` will result in a compile-time error.

* 3.In addition to supporting various operations, expressions also support several types of special syntax. Function syntax: {function_name}({arg1}, {arg2}, ...). It also supports switch statements and if statements. Following the principle of simplicity, the syntax for switch and if statements is similar to function syntax: if({condition}, {true_expression}, {false_expression}), switch({case1}, {value1}, {case2}, {value2}..., {default_value}).

* 4.Block-level conditional statements are supported using the `when`/`elif`/`else` syntax (only available in pipeline mode, not in expression mode). Unlike the expression-level `if()`, `when` blocks can modify outer-scope variables within their branches. The syntax is:

```
when condition1 {
  // statements
} elif condition2 {
  // statements
} else {
  // statements
}
```

Note: Variables modified inside `when` branches must maintain the same type as their original declaration. Nested `when` blocks are also supported.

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

## Execute Funtion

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

`AthenaExpression` returns a value through the last statement and requires that no write operations occur during the process; otherwise, it results in undefined behavior. `AthenaPipeline` accepts multiple sets of code; each statement requires the user to define a custom store function to write data. The engine performs merge and optimization processing on all the code.

### Expression Variables

Expression mode evaluates statements in source order and returns the value of
the final statement, whether it is an assignment or a standalone expression.
The program must be nonempty and end with a non-void expression. `when` blocks
remain available only in pipeline mode.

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

The `Execute` overloads that accept an `ExecContext&` parameter allow you to reuse a pre-allocated ExecContext, avoiding repeated memory allocation overhead. This is useful for high-performance scenarios where the execution engine is called frequently.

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


For more details, please refer to the test files in the `athena/test/` directory.

# Supported functions

Currently supported function documentation：[function.md](../doc/function.md)
