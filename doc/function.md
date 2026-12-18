# function

The following are the currently supported functions:

## Using This Reference

See the [Athena quick starts](../athena/README.md#quick-start) for complete
programs and the [AST example](../examples/exec_engine.cc) for direct node
construction. Signatures below use DSL names; for example, `i32` is
`int32_t`, `f64` is `double`, and `i32list` crosses the callback boundary as
`I32ListStruct`, not `std::vector<int32_t>`.

Function calls match exact parameter types. Use suffixes or explicit casts,
for example `GetAt([10, 20], 0u64)`, rather than assuming a default `i32`
literal is converted to a `u64` parameter. Operator arithmetic promotion is
separate. The registry factory installs the built-ins before custom callback
registration. Check compilation and execution statuses; runtime errors do
not imply immediate termination or rollback. See
[registration](../README.md#function-registration-and-type-matching),
[errors](../README.md#errors-and-execution-lifecycle), and
[data lifetime](../athena/README.md#callbacks-and-data-lifetime).

These signatures assume a [validated platform ABI](../README.md#platform-support).
Custom LLVM codegen that emits native calls directly is responsible for the
target ABI's integer extensions and aggregate passing/return conventions;
see [Custom LLVM Codegen](../README.md#custom-llvm-codegen).

## Contents

* [Basic numeric functions](#basic-type-functions)
* [String functions](#string-functions)
* [Lists and reductions](#list-type-functions)
* [List slices](#listslice)
* [Grouping](#grouping)
* [Element access](#getat), [unique values](#unique), and [sorting](#sortasc)
* [Sorting indices](#argsortasc) and [multiple sort keys](#multiple-sort-keys)
* [List arithmetic](#listadd)
* [Bitmaps and filtering](#bitmap-format)
* [List casts](#listcast)
* [Lookups and gathering](#listlookupindex)
* [Bucketization](#bucketize)

String/list `len` fields and length/count results use `u64`. `GetAt`,
`Truncate`, and `ListSlice` accept `u64` positions/lengths and also support `u32`.
`Group*` kernels and `FilterByBitmap` also retain `u32` count overloads.
Group IDs use `u64`: `GroupIndex` returns `u64list`, and all other `Group*`
functions accept `u64list` group IDs. Explicit `u32list` group IDs must be
converted to `u64list`.
Position-index lists (`ListLookupIndex`, batch `FindSorted`, `ListCompactPositions`,
`ListCompactIndex`, `ListGather`, `Bucketize`, `ArgSortAsc`, `ArgSortDesc`) use `u64` elements.
Explicit `u32list` positions must be converted with `CastU64List`.
Scalar `Find`/`FindSorted` return `u64`; they and `ListLookupIndex` share
`FindMiss()` (`UINT64_MAX`) as their miss sentinel. `UINT32_MAX` is a
valid position value, not a miss sentinel.

Lengths must describe valid buffers, and intermediate/result lengths and
allocation byte sizes must fit their integer types, including arena alignment
overhead. Extreme size violations are unsupported, with no dedicated overflow
checks or guarantee of a `RuntimeError` or clean failure.
See [String/List Lengths](../README.md#stringlist-lengths).

# Basic Type Functions

## exp
Computes e (Euler's number, 2.7182818...) raised to the given power num. 

    f64 exp(i32)
    f64 exp(i64)
    f64 exp(u32)
    f64 exp(u64)
    f32 exp(f32)
    f64 exp(f64)

## log
Computes the natural (base-e) logarithm of num.

    f64 log(i32)
    f64 log(i64)
    f64 log(u32)
    f64 log(u64)
    f32 log(f32)
    f64 log(f64)

## log2
Computes the binary (base-2) logarithm of num.

    f64 log2(i32)
    f64 log2(i64)
    f64 log2(u32)
    f64 log2(u64)
    f32 log2(f32)
    f64 log2(f64)

## log10
Computes the common (base-10) logarithm of num. 

    f64 log10(i32)
    f64 log10(i64)
    f64 log10(u32)
    f64 log10(u64)
    f32 log10(f32)
    f64 log10(f64)

## frac
Computes the fractional portion as `num - trunc(num)`, with truncation
toward zero. For example, `frac(-2.5)` returns `-0.5`.

* NaN and either positive or negative infinity produce NaN.
* Zero inputs (including `-0`) and finite integer inputs (including negative
  integers) return positive zero (`+0`).

This subtraction-based definition does not preserve signed zero and does
not use `std::modf` semantics for infinite inputs.

    f32 frac(f32)
    f64 frac(f64)

## trunc
Computes the nearest integer not greater in magnitude than num.

    f32 trunc(f32)
    f64 trunc(f64)

## pow
Computes the value of base raised to the power exp.

Overloads with an `i32` exponent convert both operands to `f64`, return
`f64`, and use `llvm.pow`, not `llvm.powi`. This matches the calculation
and return types of the corresponding C++17 `std::pow` calls, including
`std::pow(float, int)`. Every `i32` exponent is exactly representable in
`f64`, preserving whether large exponents are odd or even. Converting
integer bases to `f64` can round large `i64` values.

Floating-exponent overloads compute in their declared floating-point type.
LLVM may fold constants or simplify special exponents; other calls use
the target's math implementation. This does not guarantee bitwise-identical
results across platforms or math libraries.

    f64 pow(f32 base, i32 exp)
    f64 pow(f64 base, i32 exp)
    f64 pow(i32 base, i32 exp)
    f64 pow(i64 base, i32 exp)
    f32 pow(f32 base, f32 exp)
    f64 pow(f64 base, f64 exp)

## sin
Computes the sine of num (measured in radians).

    f32 sin(f32)
    f64 sin(f64)

## cos
Computes the cosine of num (measured in radians).

    f32 cos(f32)
    f64 cos(f64)

## tan
Computes the tangent of num (measured in radians). 

    f32 tan(f32)
    f64 tan(f64)

## sqrt
Computes the square root of num. 

    f32 sqrt(f32)
    f64 sqrt(f64)

## abs
Computes the absolute value of the num.

For integer input, the absolute value must fit the return type.
`abs(i32)` with `INT32_MIN` and `abs(i64)` with `INT64_MIN` have undefined
behavior, as in C++; there is no runtime range check or guaranteed
`RuntimeError`. The `i8` and `i16` overloads return `i32`, so their signed
minima are valid. See
[Numeric Operation Preconditions](../README.md#numeric-operation-preconditions).

    i32 abs(i8)
    i32 abs(i16)
    i32 abs(i32)
    i64 abs(i64)
    f32 abs(f32)
    f64 abs(f64)

## ceil
Computes the least integer value not less than num. 

    f32 ceil(f32)
    f64 ceil(f64)

## floor
Computes the largest integer value not greater than num. 

    f32 floor(f32)
    f64 floor(f64)

## round
Computes the nearest integer value to num (in floating-point format), rounding halfway cases away from zero, regardless of the current rounding mode.

    f32 round(f32)
    f64 round(f64)

## min
Returns the smaller of the given values.

For floating-point inputs, the result is `b < a ? b : a`, matching
`ListMin` and the operand-order behavior of `std::min`. If either operand
is NaN, or the values compare equal, the first operand is retained,
including its NaN value or the sign of zero. Thus `min(NaN, 1.0)` is NaN,
while `min(1.0, NaN)` is `1.0`. This is not an ignore-NaN `fmin` operation;
here `NaN` denotes an input value, not a built-in DSL literal.

    u8  min(u8, u8)
    u16 min(u16, u16)
    u32 min(u32, u32)
    u64 min(u64, u64)
    i8  min(i8, i8)
    i16 min(i16, i16)
    i32 min(i32, i32)
    i64 min(i64, i64)
    f32 min(f32, f32)
    f64 min(f64, f64)

## max
Returns the greater of the given values.

For floating-point inputs, the result is `a < b ? b : a`, matching
`ListMax` and the operand-order behavior of `std::max`. If either operand
is NaN, or the values compare equal, the first operand is retained,
including its NaN value or the sign of zero. Thus `max(NaN, 1.0)` is NaN,
while `max(1.0, NaN)` is `1.0`. This is not an ignore-NaN `fmax` operation;
here `NaN` denotes an input value, not a built-in DSL literal.

    u8  max(u8, u8)
    u16 max(u16, u16)
    u32 max(u32, u32)
    u64 max(u64, u64)
    i8  max(i8, i8)
    i16 max(i16, i16)
    i32 max(i32, i32)
    i64 max(i64, i64)
    f32 max(f32, f32)
    f64 max(f64, f64)

## Cast

Type Conversion Functions

String-to-integer overloads parse a complete decimal integer and check the
destination type's range. Empty strings, overflow, whitespace, leading `+`,
base prefixes, and trailing characters are rejected. Recorded errors produce
`RuntimeError`. A leading `-` is accepted only for signed destinations. See
[String-to-Integer Casts](../README.md#string-to-integer-casts) for details.

Scalar floating-point to integer casts truncate toward zero. The input must
be finite, and the truncated value must fit the destination integer type.
For example, `CastI8(127.9)` returns `127`, `CastI8(-128.9)` returns `-128`,
and `CastU8(-0.9)` returns `0`. `NaN`, infinities, or an out-of-range
truncated value have undefined behavior, as in C++, without runtime range
checks or a guaranteed `RuntimeError`; no saturation or wraparound result
is promised. See
[Numeric Operation Preconditions](../README.md#numeric-operation-preconditions).
This constraint concerns floating-point input, not string parsing or
integer-to-integer conversion.

    u8  CastU8(u8)
    u8  CastU8(i8)
    u8  CastU8(u16)
    u8  CastU8(i16)
    u8  CastU8(u32)
    u8  CastU8(i32)
    u8  CastU8(u64)
    u8  CastU8(i64)
    u8  CastU8(f32)
    u8  CastU8(f64)
    u8  CastU8(string)

    i8  CastI8(u8)
    i8  CastI8(i8)
    i8  CastI8(u16)
    i8  CastI8(i16)
    i8  CastI8(u32)
    i8  CastI8(i32)
    i8  CastI8(u64)
    i8  CastI8(i64)
    i8  CastI8(f32)
    i8  CastI8(f64)
    i8  CastI8(string)

    u16 CastU16(u8)
    u16 CastU16(i8)
    u16 CastU16(u16)
    u16 CastU16(i16)
    u16 CastU16(u32)
    u16 CastU16(i32)
    u16 CastU16(u64)
    u16 CastU16(i64)
    u16 CastU16(f32)
    u16 CastU16(f64)
    u16 CastU16(string)

    i16 CastI16(u8)
    i16 CastI16(i8)
    i16 CastI16(u16)
    i16 CastI16(i16)
    i16 CastI16(u32)
    i16 CastI16(i32)
    i16 CastI16(u64)
    i16 CastI16(i64)
    i16 CastI16(f32)
    i16 CastI16(f64)
    i16 CastI16(string)

    u32 CastU32(u8)
    u32 CastU32(i8)
    u32 CastU32(u16)
    u32 CastU32(i16)
    u32 CastU32(u32)
    u32 CastU32(i32)
    u32 CastU32(u64)
    u32 CastU32(i64)
    u32 CastU32(f32)
    u32 CastU32(f64)
    u32 CastU32(string)

    i32 CastI32(u8)
    i32 CastI32(i8)
    i32 CastI32(u16)
    i32 CastI32(i16)
    i32 CastI32(u32)
    i32 CastI32(i32)
    i32 CastI32(u64)
    i32 CastI32(i64)
    i32 CastI32(f32)
    i32 CastI32(f64)
    i32 CastI32(string)

    u64 CastU64(u8)
    u64 CastU64(i8)
    u64 CastU64(u16)
    u64 CastU64(i16)
    u64 CastU64(u32)
    u64 CastU64(i32)
    u64 CastU64(u64)
    u64 CastU64(i64)
    u64 CastU64(f32)
    u64 CastU64(f64)
    u64 CastU64(string)

    i64 CastI64(u8)
    i64 CastI64(i8)
    i64 CastI64(u16)
    i64 CastI64(i16)
    i64 CastI64(u32)
    i64 CastI64(i32)
    i64 CastI64(u64)
    i64 CastI64(i64)
    i64 CastI64(f32)
    i64 CastI64(f64)
    i64 CastI64(string)

    f32 CastF32(u8)
    f32 CastF32(i8)
    f32 CastF32(u16)
    f32 CastF32(i16)
    f32 CastF32(u32)
    f32 CastF32(i32)
    f32 CastF32(u64)
    f32 CastF32(i64)
    f32 CastF32(f32)
    f32 CastF32(f64)

    f64 CastF64(u8)
    f64 CastF64(i8)
    f64 CastF64(u16)
    f64 CastF64(i16)
    f64 CastF64(u32)
    f64 CastF64(i32)
    f64 CastF64(u64)
    f64 CastF64(i64)
    f64 CastF64(f32)
    f64 CastF64(f64)

# String Functions

## StringConcat
Concatenating two strings returns a new string.

    string StringConcat(string lhs, string rhs)

## StringCmp
Compares two strings lexicographically. The sign of the result is the sign of the difference between the values of the first pair of characters (both interpreted as unsigned char) that differ in the strings being compared.

    i32 StringCmp(string lhs, string rhs)

## StringLen
Return the length of string.

    u64 StringLen(string)

## StringContains
Check if the string contains the specified substring. Returns 1 if found, 0 otherwise.

    u8 StringContains(string haystack, string needle)

## CastString
Convert numeric value to string.

    string CastString(u8)
    string CastString(i8)
    string CastString(u16)
    string CastString(i16)
    string CastString(u32)
    string CastString(i32)
    string CastString(u64)
    string CastString(i64)
    string CastString(f32)
    string CastString(f64)

# List Type Functions

## ListConcat
Concatenating two lists returns a new list.

    u8list     ListConcat(u8list lhs, u8list rhs)
    u16list    ListConcat(u16list lhs, u16list rhs)
    u32list    ListConcat(u32list lhs, u32list rhs)
    u64list    ListConcat(u64list lhs, u64list rhs)
    i8list     ListConcat(i8list lhs, i8list rhs)
    i16list    ListConcat(i16list lhs, i16list rhs)
    i32list    ListConcat(i32list lhs, i32list rhs)
    i64list    ListConcat(i64list lhs, i64list rhs)
    f32list    ListConcat(f32list lhs, f32list rhs)
    f64list    ListConcat(f64list lhs, f64list rhs)
    stringlist ListConcat(stringlist lhs, stringlist rhs)

## CrossJoin
Cartesian-product string concatenation. Given an outer list `a`, an inner list `b`
and a separator `sep`, produces a string list of length `len(a) * len(b)` where
`result[i * len(b) + j] == a[i] + sep + b[j]`. The outer list iterates slower,
the inner list iterates faster (row-major order).

Example: `CrossJoin(["1","2","3"], ["a","b","c"], "_") ==
["1_a","1_b","1_c","2_a","2_b","2_c","3_a","3_b","3_c"]`.

If either input list is empty, the result is empty. Numeric lists are not
accepted directly — convert them to `stringlist` first via `CastStringList`.

    stringlist CrossJoin(stringlist a, stringlist b, string sep)

## ZipConcat
Per-position string concatenation. Pairs up `a[i]` with `b[i]` and produces a
string list of the same length where `result[i] == a[i] + sep + b[i]`. This is
the "zip" pattern from Python / Rust / Haskell.

Example: `ZipConcat(["a","b","c"], ["6","7","8"], ":") == ["a:6","b:7","c:8"]`.

The two input lists must have equal length; a length mismatch is reported via
`ExecContext::AddError` and surfaces as a non-OK Status from `Execute`.
Numeric lists are not accepted directly — convert them to `stringlist` first
via `CastStringList`.

    stringlist ZipConcat(stringlist a, stringlist b, string sep)

## in
Check if it is in the list.

    u8 in(u8, u8list)
    u8 in(u16, u16list)
    u8 in(u32, u32list)
    u8 in(u64, u64list)
    u8 in(i8, i8list)
    u8 in(i16, i16list)
    u8 in(i32, i32list)
    u8 in(i64, i64list)
    u8 in(f32, f32list)
    u8 in(f64, f64list)
    u8 in(string, stringlist)

## Len
Return the length of list.

    u64 Len(u8list)
    u64 Len(u16list)
    u64 Len(u32list)
    u64 Len(u64list)
    u64 Len(i8list)
    u64 Len(i16list)
    u64 Len(i32list)
    u64 Len(i64list)
    u64 Len(f32list)
    u64 Len(f64list)
    u64 Len(stringlist)

## Sum
Calculate the sum of all the numbers.

Signed-integer lists accumulate in `i64`, in input order. Every partial sum
must fit in `INT64_MIN..INT64_MAX`, even when the final mathematical sum is
representable. Violating this requirement is undefined behavior: there is
no overflow check, guaranteed wraparound, or guaranteed `RuntimeError`.
Unsigned-integer lists accumulate in `u64` with defined modulo `2^64`
wraparound. An empty list returns zero.

    u64 Sum(u8list)
    i64 Sum(i8list)
    u64 Sum(u16list)
    i64 Sum(i16list)
    u64 Sum(u32list)
    i64 Sum(i32list)
    u64 Sum(u64list)
    i64 Sum(i64list)
    f64 Sum(f32list)
    f64 Sum(f64list)

## Max
Find the maximum value of all the numbers, without element-type promotion.
An empty list returns zero.

For floating-point inputs, the first element initializes the result. If it
is NaN, the result stays NaN; otherwise later NaNs are ignored. Infinities
participate normally, and equal values retain the first occurrence, including
the sign of zero. This differs from `GroupMax`, which propagates any NaN.

    u8  Max(u8list)
    i8  Max(i8list)
    u16 Max(u16list)
    i16 Max(i16list)
    u32 Max(u32list)
    i32 Max(i32list)
    u64 Max(u64list)
    i64 Max(i64list)
    f32 Max(f32list)
    f64 Max(f64list)

## Min
Find the minimum value of all the numbers, without element-type promotion.
An empty list returns zero.

Floating-point NaNs and ties follow the same first-element rule as `Max`.
For example, `Min([NaN, 1.0])` is NaN, while `Min([1.0, NaN])` is 1.0.
Here `NaN` denotes an input value, not a built-in DSL literal. Infinities
participate normally, and a tied zero retains the first zero's sign.

    u8  Min(u8list)
    i8  Min(i8list)
    u16 Min(u16list)
    i16 Min(i16list)
    u32 Min(u32list)
    i32 Min(i32list)
    u64 Min(u64list)
    i64 Min(i64list)
    f32 Min(f32list)
    f64 Min(f64list)

### Reduction Edge Cases

The table summarizes the existing behavior; these functions do not share a
single NaN policy. `Group*` empty-input entries assume the documented
two-argument form and IDs produced by `GroupIndex`.

| Function | Empty input | Floating-point NaN behavior |
| --- | --- | --- |
| `Sum`, `Avg` | Zero | Ordinary floating-point accumulation propagates NaN |
| `Min`, `Max` | Zero in the element type | First NaN stays NaN; later NaNs are ignored when the first element is numeric |
| `Median`, `SortedMedian` | `0.0` | Any NaN produces NaN; `SortedMedian` requires ascending order with NaNs last |
| `GroupSum`, `GroupAvg` | Empty list | Accumulation propagates NaN within its group |
| `GroupMin`, `GroupMax` | Empty list | Any NaN in a group produces NaN, independent of position |

Infinities are not clamped. Arithmetic involving opposite infinities, or
averaging the middle values `-inf` and `+inf`, may itself produce NaN.
Element-wise `ListMin` / `ListMax` have separate operand-order rules
documented in their own sections.

## CountDistinct
Find the count of unique elements in the list.

For floating-point lists, all NaNs count as one distinct value, regardless of sign or payload. Positive and negative zero also count as one value. This key equivalence does not change scalar `==` or `!=`.

    u64 CountDistinct(u8list)
    u64 CountDistinct(i8list)
    u64 CountDistinct(u16list)
    u64 CountDistinct(i16list)
    u64 CountDistinct(u32list)
    u64 CountDistinct(i32list)
    u64 CountDistinct(u64list)
    u64 CountDistinct(i64list)
    u64 CountDistinct(f32list)
    u64 CountDistinct(f64list)

## Avg
Calculate the average of all the numbers. Returns 0.0 for empty lists.

    f64 Avg(u8list)
    f64 Avg(i8list)
    f64 Avg(u16list)
    f64 Avg(i16list)
    f64 Avg(u32list)
    f64 Avg(i32list)
    f64 Avg(u64list)
    f64 Avg(i64list)
    f64 Avg(f32list)
    f64 Avg(f64list)

## Median
Calculate the median of all the numbers. For even-length lists, returns the average of the two middle values. Uses nth_element internally, average O(n) time complexity.

The result uses `f64` precision. For even-length lists, the two middle
values are converted to `f64` separately and averaged without overflowing
the intermediate sum of two finite values. Large `i64`/`u64` values may be
rounded, so the result need not equal the exact mathematical median. For
example, with default floating-point rounding, `[INT64_MIN, INT64_MAX]`
returns `0.0` rather than the exact `-0.5`.

For floating-point lists, returns NaN if any input element is NaN; NaNs are not ignored. An empty list returns 0.0.

    f64 Median(u8list)
    f64 Median(i8list)
    f64 Median(u16list)
    f64 Median(i16list)
    f64 Median(u32list)
    f64 Median(i32list)
    f64 Median(u64list)
    f64 Median(i64list)
    f64 Median(f32list)
    f64 Median(f64list)

## SortedMedian
Calculate the median of a pre-sorted list. For even-length lists, returns the average of the two middle values. O(1) time complexity. The input list must be sorted in ascending order, with all NaNs at the end, as produced by SortAsc.

Uses the same overflow-safe `f64` averaging as `Median`. Large `i64`/`u64`
values may be rounded during conversion, so the result is not guaranteed
to equal the exact mathematical median.

For floating-point lists satisfying this input requirement, returns NaN if any input element is NaN. Only the last element needs to be checked, preserving O(1) complexity; the function does not validate that the entire list is sorted. An empty list returns 0.0.

    f64 SortedMedian(u8list)
    f64 SortedMedian(i8list)
    f64 SortedMedian(u16list)
    f64 SortedMedian(i16list)
    f64 SortedMedian(u32list)
    f64 SortedMedian(i32list)
    f64 SortedMedian(u64list)
    f64 SortedMedian(i64list)
    f64 SortedMedian(f32list)
    f64 SortedMedian(f64list)

## Grouping

Use `GroupIndex(keys)` to convert keys, including numeric business IDs, into
dense group IDs in first-appearance order. Reuse those IDs with `GroupKeys`
and the aggregations, keeping the values aligned with the original keys:

```text
keys = ["a", "b", "a"];
values = [10, 20, 30];
ids = GroupIndex(keys);          // u64list [0, 1, 0]
unique_keys = GroupKeys(keys, ids); // stringlist ["a", "b"]
totals = GroupSum(values, ids);  // i64list [40, 20]
totals;
```

The built-in two-argument forms calculate the result size using the same
internal count operation as the default `GroupCount(ids)`,
which is `max(ids) + 1`, not the count of unique values in arbitrary IDs.
This required size must not exceed the number of input values (or keys for
`GroupKeys`). Caller-provided sparse IDs are not remapped and are accepted
only within this size limit: IDs `[0, 2, 0]` require three result slots and
are accepted for three values, whereas `[0, 2]` is rejected for two values.
Prefer `GroupIndex` over passing business IDs directly.
`UINT64_MAX` is invalid because adding one would overflow.

Unused aggregation positions are not removed: `GroupSum` leaves zero,
`GroupAvg` divides zero by zero and returns NaN, and `GroupMin` / `GroupMax`
leave their seeds (`+inf` / `-inf` for floats, `max()` / `lowest()` for
integers). These empty groups do not occur with unmodified `GroupIndex`
output.

`GroupKeys` additionally relies on first-appearance IDs numbered 0, 1, 2,
and so on; arbitrary IDs do not guarantee the documented distinct keys.
The recommended `GroupIndex(keys)` pairing ensures this ordering and that
every output group has at least one element.

The registry also exposes three-argument `GroupKeys` / `GroupSum` /
`GroupMin` / `GroupMax` / `GroupAvg` forms with an explicit `u64` count
(and retained `u32` count overloads). The count must exactly equal the
required size (`max(ids) + 1`, or zero for empty IDs); extra slots are not
accepted. Every ID must be less than that count.
The built-in forms check this before calling the aggregation kernel;
`UINT64_MAX` IDs, mismatched counts, and required sizes exceeding the input length
skip the aggregation kernel and silently return an empty list (`{nullptr, 0}`).
These checks do not record an error; `Execute` returns OK unless another
operation reports an error. Argument expressions are still evaluated, and
other computations and dependent callbacks continue. Dependent callbacks
must tolerate empty lists, which cannot be distinguished from valid empty
results. When these checks pass, list length mismatches still record a
runtime error in the kernel. The size limit does not verify that IDs are
contiguous and is not a byte-based memory quota.
Allocation failures are not handled as recoverable runtime errors and may
terminate the process.

Counting remains a separate read-only call, with no per-element bounds
checks in the aggregation loops. LLVM can share identical count calls for
unchanged IDs across aggregates, including explicit `n = GroupCount(ids)`
and inferred counts. Each public overload can be overridden independently;
overriding `GroupCount` does not replace the built-in safety check or the
inferred sizing operation. Custom aggregation overrides are responsible
for their own validation. Internal count and kernel symbols cannot be
called through `FunctionNode` or overridden. Previously saved artifacts
that use the old Group kernel symbols must be recompiled.

## GroupIndex
Assign each element in `keys` a dense 64-bit group id in first-appearance order, starting from 0. Duplicate keys get the same id, so the resulting `u64list` has the same length as `keys` and is the shared input of every other `Group*` function below.

For floating-point keys, all NaNs belong to one group, regardless of sign or payload. Positive and negative zero also share a group. This key equivalence does not change scalar `==` or `!=`.

    u64list GroupIndex(u8list keys)
    u64list GroupIndex(i8list keys)
    u64list GroupIndex(u16list keys)
    u64list GroupIndex(i16list keys)
    u64list GroupIndex(u32list keys)
    u64list GroupIndex(i32list keys)
    u64list GroupIndex(u64list keys)
    u64list GroupIndex(i64list keys)
    u64list GroupIndex(f32list keys)
    u64list GroupIndex(f64list keys)
    u64list GroupIndex(stringlist keys)

## GroupCount
Return the number of distinct groups encoded in a `group_index` produced by `GroupIndex`. Returns 0 for empty input.

The implementation returns `max(group_index) + 1`. For caller-provided IDs,
this result must fit in `u64`; `UINT64_MAX` is not a valid group ID.

    u64 GroupCount(u64list group_index)

## GroupKeys
Return the distinct keys in first-appearance order, one per group. The output length equals the number of distinct groups. `keys` and `group_index` must have the same length; use `GroupIndex(keys)` for the required first-appearance group numbering. See the [grouping contract](#grouping) for manual IDs and explicit counts.

When paired with `GroupIndex(keys)`, the first key in each group is preserved, including the first NaN's payload and the sign of the first zero.

    u8list     GroupKeys(u8list keys, u64list group_index)
    i8list     GroupKeys(i8list keys, u64list group_index)
    u16list    GroupKeys(u16list keys, u64list group_index)
    i16list    GroupKeys(i16list keys, u64list group_index)
    u32list    GroupKeys(u32list keys, u64list group_index)
    i32list    GroupKeys(i32list keys, u64list group_index)
    u64list    GroupKeys(u64list keys, u64list group_index)
    i64list    GroupKeys(i64list keys, u64list group_index)
    f32list    GroupKeys(f32list keys, u64list group_index)
    f64list    GroupKeys(f64list keys, u64list group_index)
    stringlist GroupKeys(stringlist keys, u64list group_index)

## GroupSum
Per-group sum of `values`. The output has one entry per distinct group, in the same order as `GroupKeys`. Signed integers promote to `i64`, unsigned to `u64`, floats to `f64` — matching the ungrouped `Sum`. `values.len` must equal `group_index.len`.

The accumulation rules of `Sum` apply independently to each group, in
input order. For signed-integer values, every per-group partial sum must
fit in `INT64_MIN..INT64_MAX`; overflow is unchecked undefined behavior,
not guaranteed wraparound or a `RuntimeError`. Unsigned-integer values
accumulate modulo `2^64`.

    i64list GroupSum(i8list values, u64list group_index)
    i64list GroupSum(i16list values, u64list group_index)
    i64list GroupSum(i32list values, u64list group_index)
    i64list GroupSum(i64list values, u64list group_index)
    u64list GroupSum(u8list values, u64list group_index)
    u64list GroupSum(u16list values, u64list group_index)
    u64list GroupSum(u32list values, u64list group_index)
    u64list GroupSum(u64list values, u64list group_index)
    f64list GroupSum(f32list values, u64list group_index)
    f64list GroupSum(f64list values, u64list group_index)

## GroupMax
Per-group maximum of `values`. Output type matches the input element type (no promotion, same rule as the ungrouped `Max`). `values.len` must equal `group_index.len`.

For floating-point values, a group returns NaN if any of its elements is NaN, regardless of element order. Infinities participate in comparisons normally and are not clamped to finite values. An empty input returns an empty list.

    u8list  GroupMax(u8list values, u64list group_index)
    i8list  GroupMax(i8list values, u64list group_index)
    u16list GroupMax(u16list values, u64list group_index)
    i16list GroupMax(i16list values, u64list group_index)
    u32list GroupMax(u32list values, u64list group_index)
    i32list GroupMax(i32list values, u64list group_index)
    u64list GroupMax(u64list values, u64list group_index)
    i64list GroupMax(i64list values, u64list group_index)
    f32list GroupMax(f32list values, u64list group_index)
    f64list GroupMax(f64list values, u64list group_index)

## GroupMin
Per-group minimum of `values`. Output type matches the input element type (no promotion, same rule as the ungrouped `Min`). `values.len` must equal `group_index.len`.

For floating-point values, a group returns NaN if any of its elements is NaN, regardless of element order. Infinities participate in comparisons normally and are not clamped to finite values. An empty input returns an empty list.

    u8list  GroupMin(u8list values, u64list group_index)
    i8list  GroupMin(i8list values, u64list group_index)
    u16list GroupMin(u16list values, u64list group_index)
    i16list GroupMin(i16list values, u64list group_index)
    u32list GroupMin(u32list values, u64list group_index)
    i32list GroupMin(i32list values, u64list group_index)
    u64list GroupMin(u64list values, u64list group_index)
    i64list GroupMin(i64list values, u64list group_index)
    f32list GroupMin(f32list values, u64list group_index)
    f64list GroupMin(f64list values, u64list group_index)

## GroupAvg
Per-group average of `values`. Output is always `f64list` with one entry per distinct group, matching the ungrouped `Avg`. `values.len` must equal `group_index.len`.

    f64list GroupAvg(u8list values, u64list group_index)
    f64list GroupAvg(i8list values, u64list group_index)
    f64list GroupAvg(u16list values, u64list group_index)
    f64list GroupAvg(i16list values, u64list group_index)
    f64list GroupAvg(u32list values, u64list group_index)
    f64list GroupAvg(i32list values, u64list group_index)
    f64list GroupAvg(u64list values, u64list group_index)
    f64list GroupAvg(i64list values, u64list group_index)
    f64list GroupAvg(f32list values, u64list group_index)
    f64list GroupAvg(f64list values, u64list group_index)

## GetAt
Get the element at the specified index from the list. Returns the default value (0 for numeric types) if the index is out of bounds.

    u8  GetAt(u8list, u64 index)
    i8  GetAt(i8list, u64 index)
    u16 GetAt(u16list, u64 index)
    i16 GetAt(i16list, u64 index)
    u32 GetAt(u32list, u64 index)
    i32 GetAt(i32list, u64 index)
    u64 GetAt(u64list, u64 index)
    i64 GetAt(i64list, u64 index)
    f32 GetAt(f32list, u64 index)
    f64 GetAt(f64list, u64 index)

## Unique
Remove duplicate elements from the list while preserving the original order. Returns a new list containing only the first occurrence of each element.

For floating-point lists, all NaNs are one key, regardless of sign or payload; only the first NaN is retained. Positive and negative zero are also one key, and the sign of the first zero is preserved. This key equivalence does not change scalar `==` or `!=`.

    u8list     Unique(u8list src)
    u16list    Unique(u16list src)
    u32list    Unique(u32list src)
    u64list    Unique(u64list src)
    i8list     Unique(i8list src)
    i16list    Unique(i16list src)
    i32list    Unique(i32list src)
    i64list    Unique(i64list src)
    f32list    Unique(f32list src)
    f64list    Unique(f64list src)
    stringlist Unique(stringlist src)

## SortAsc
Return the sorted list in ascending order.

For floating-point lists, non-NaN values are sorted in ascending order and all NaNs are placed at the end. No elements are removed. The sort is not stable, so the relative order of NaNs and other equivalent values (including +0 and -0) is not guaranteed.

Strings use case-sensitive lexicographic byte order, matching `StringCmp`
and `FindSorted`. Empty strings come first, and embedded zero bytes participate
in comparisons; strings do not need to be zero-terminated. This is not locale
collation or natural-number ordering. The result copies the string descriptors
and borrows their character data for the current execution. `RetType` results
own their strings as usual. The input list is not modified.

    u8list  SortAsc(u8list unsorted)
    u16list SortAsc(u16list unsorted)
    u32list SortAsc(u32list unsorted)
    u64list SortAsc(u64list unsorted)
    i8list  SortAsc(i8list unsorted)
    i16list SortAsc(i16list unsorted)
    i32list SortAsc(i32list unsorted)
    i64list SortAsc(i64list unsorted)
    f32list SortAsc(f32list unsorted)
    f64list SortAsc(f64list unsorted)
    stringlist SortAsc(stringlist unsorted)

## SortDesc
Return the sorted list in descending order.

For floating-point lists, non-NaN values are sorted in descending order and all NaNs are placed at the end, just as in SortAsc. No elements are removed. The sort is not stable, so the relative order of NaNs and other equivalent values (including +0 and -0) is not guaranteed.

Strings use the reverse of `SortAsc`'s byte order, with empty strings last.
String ownership and input immutability follow `SortAsc`.

    u8list  SortDesc(u8list unsorted)
    u16list SortDesc(u16list unsorted)
    u32list SortDesc(u32list unsorted)
    u64list SortDesc(u64list unsorted)
    i8list  SortDesc(i8list unsorted)
    i16list SortDesc(i16list unsorted)
    i32list SortDesc(i32list unsorted)
    i64list SortDesc(i64list unsorted)
    f32list SortDesc(f32list unsorted)
    f64list SortDesc(f64list unsorted)
    stringlist SortDesc(stringlist unsorted)

## ArgSortAsc

Return the original zero-based row indices in ascending key order. For example,
`ArgSortAsc([20, 10, 20])` returns `[1u64, 0u64, 2u64]`. This is a sorted
sequence of row positions, not a rank per input row. Use `ListGather` with the
same indices to reorder any number of associated columns.

    u64list ArgSortAsc(TList keys)
    u64list ArgSortAsc(TList keys, u64list order)

Both signatures support `TList` = `u8list`, `u16list`, `u32list`, `u64list`,
`i8list`, `i16list`, `i32list`, `i64list`, `f32list`, `f64list`, or `stringlist`.
Keys are compared in their original type, preserving the full precision of
64-bit integers. Strings follow `SortAsc`'s byte order. Floating-point NaNs
always come last; all NaNs are equivalent keys, and +0 / -0 are equivalent.

The one-argument form returns `keys.len` indices. Equal keys retain their
original row order. Empty keys produce an empty list.

The two-argument form sorts a copy of `order` by `keys[order[i]]`. Equal keys
retain their order in the supplied index list, allowing earlier sorts to be
preserved as secondary keys. Returned indices still refer to original rows.
The result length is `order.len`; subsets and repeated indices are allowed,
and an empty `order` produces an empty list. `keys` and `order` are not modified.
Every supplied index must be less than `keys.len`, including when `order`
contains only one element. An invalid index records an execution error and
returns an empty list; `Execute` reports a `RuntimeError`. Position lists must
be `u64list`, with no implicit conversion from `u32list`.

For example:

```text
scores = [0.8, 0.9, 0.8];
ids = [101, 102, 103];
order = ArgSortDesc(scores);                 // [1u64, 0u64, 2u64]
ListGather(ids, order, -1);                  // [102, 101, 103]
```

## ArgSortDesc

Return the original row indices in descending key order. Supports the same
list types and index-list rules as `ArgSortAsc`:

    u64list ArgSortDesc(TList keys)
    u64list ArgSortDesc(TList keys, u64list order)

Equal keys retain original row order in the one-argument form and supplied
index order in the two-argument form. NaNs remain last in descending order
as well. For example, `ArgSortDesc([20, 10, 20])` returns
`[0u64, 2u64, 1u64]`.

### Multiple sort keys

Sort the least significant key first, then apply the two-argument forms in
increasing priority. The final pass sorts the primary key, preserving all
previously established secondary-key ordering within primary-key ties.
Each key can have a different type and direction:

```text
category = ["b", "a", "a", "a", "b", "a"];
score = [9.0, 8.0, 9.0, 9.0, 9.0, 9.0];
name = ["z", "m", "z", "a", "a", "a"];
ids = [100, 101, 102, 103, 104, 105];

// Primary: category ascending; secondary: score descending; tertiary: name ascending.
order = ArgSortAsc(name);
order = ArgSortDesc(score, order);
order = ArgSortAsc(category, order);          // [3u64, 5u64, 2u64, 1u64, 4u64, 0u64]
ListGather(ids, order, -1);                   // [103, 105, 102, 101, 104, 100]
```

Columns must describe the same original rows. Start with a full key list for
a full-row sort, or supply a subset of original row indices when sorting a
subset. All-key ties retain original row order (or the initial subset order).
Each key causes a separate sorting pass and allocates a new `u64list` in the
execution arena. The two-argument form uses stable sorting, which may also
allocate temporary memory. It does not combine multiple keys into one pass.

## Truncate
Return the truncated list.

    u8list     Truncate(u8list src, u64 trunc_num)
    u16list    Truncate(u16list src, u64 trunc_num)
    u32list    Truncate(u32list src, u64 trunc_num)
    u64list    Truncate(u64list src, u64 trunc_num)
    i8list     Truncate(i8list src, u64 trunc_num)
    i16list    Truncate(i16list src, u64 trunc_num)
    i32list    Truncate(i32list src, u64 trunc_num)
    i64list    Truncate(i64list src, u64 trunc_num)
    f32list    Truncate(f32list src, u64 trunc_num)
    f64list    Truncate(f64list src, u64 trunc_num)
    stringlist Truncate(stringlist src, u64 trunc_num)

## ListSlice

Return a contiguous portion of a list, starting at zero-based `offset` and
containing up to `length` elements. The third argument is a count, not an end
index. The result has the same list type as the input.

    TList ListSlice(TList src, u64 offset, u64 length)

Supports `TList` = `u8list`, `u16list`, `u32list`, `u64list`, `i8list`, `i16list`,
`i32list`, `i64list`, `f32list`, `f64list`, or `stringlist`. Each of `offset`
and `length` independently accepts `u32` or `u64`; use explicit unsigned
literals or casts because signed integers are not implicitly converted.

An empty input, zero `length`, or `offset >= src.len` produces an empty list.
If `length` exceeds the number of remaining elements, the result ends at the
input's end. Oversized unsigned arguments, including `u64max`, are clamped
without overflow or an execution error. Negative offsets and lengths are
not supported.

```text
values = [10, 20, 30, 40, 50];
ListSlice(values, 1u64, 3u64); // [20, 30, 40]
ListSlice(values, 3u64, 9u64); // [40, 50]
ListSlice(values, 5u64, 1u64); // empty i32list
ListSlice(["a", "b", "c"], 1u32, 2u64); // ["b", "c"]
```

Slicing is an O(1) view operation: the registered C++ function adjusts the data
pointer and length, with no allocation or copying of elements.
Inputs are not modified. Intermediate slices borrow the input buffer and,
for strings, its character data for the current execution. A boxed `RetType`
result owns its elements and strings as usual.

## ListAdd
Return a new list after adding a number to all elements in the list.

For both `i32list` and `i64list` overloads (list-scalar and list-list), every
mathematical element result must fit in the signed element type; results are
not automatically widened. Overflow is unchecked undefined behavior, with
no guaranteed wraparound or `RuntimeError`. This precondition applies to SIMD
batches as well as scalar loops/tails. See
[Numeric Operation Preconditions](../README.md#numeric-operation-preconditions).

    u8list  ListAdd(u8list src, u8 add)
    u16list ListAdd(u16list src, u16 add)
    u32list ListAdd(u32list src, u32 add)
    u64list ListAdd(u64list src, u64 add)
    i8list  ListAdd(i8list src, i8 add)
    i16list ListAdd(i16list src, i16 add)
    i32list ListAdd(i32list src, i32 add)
    i64list ListAdd(i64list src, i64 add)
    f32list ListAdd(f32list src, f32 add)
    f64list ListAdd(f64list src, f64 add)

Add two lists element-wise and return a new list. Both lists must have equal length.

    u8list  ListAdd(u8list lhs, u8list rhs)
    u16list ListAdd(u16list lhs, u16list rhs)
    u32list ListAdd(u32list lhs, u32list rhs)
    u64list ListAdd(u64list lhs, u64list rhs)
    i8list  ListAdd(i8list lhs, i8list rhs)
    i16list ListAdd(i16list lhs, i16list rhs)
    i32list ListAdd(i32list lhs, i32list rhs)
    i64list ListAdd(i64list lhs, i64list rhs)
    f32list ListAdd(f32list lhs, f32list rhs)
    f64list ListAdd(f64list lhs, f64list rhs)

## ListSub
Return a new list after subtracting a number to all elements in the list.

For `i32list` and `i64list`, both list-scalar and list-list overloads have the
same [signed-overflow preconditions as `ListAdd`](#listadd): every element
result must fit in its signed element type, without automatic widening or
guaranteed wraparound or `RuntimeError` on overflow.

    u8list  ListSub(u8list lhs, u8 rhs)
    u16list ListSub(u16list lhs, u16 rhs)
    u32list ListSub(u32list lhs, u32 rhs)
    u64list ListSub(u64list lhs, u64 rhs)
    i8list  ListSub(i8list lhs, i8 rhs)
    i16list ListSub(i16list lhs, i16 rhs)
    i32list ListSub(i32list lhs, i32 rhs)
    i64list ListSub(i64list lhs, i64 rhs)
    f32list ListSub(f32list lhs, f32 rhs)
    f64list ListSub(f64list lhs, f64 rhs)

Subtract two lists element-wise and return a new list. Both lists must have equal length.

    u8list  ListSub(u8list lhs, u8list rhs)
    u16list ListSub(u16list lhs, u16list rhs)
    u32list ListSub(u32list lhs, u32list rhs)
    u64list ListSub(u64list lhs, u64list rhs)
    i8list  ListSub(i8list lhs, i8list rhs)
    i16list ListSub(i16list lhs, i16list rhs)
    i32list ListSub(i32list lhs, i32list rhs)
    i64list ListSub(i64list lhs, i64list rhs)
    f32list ListSub(f32list lhs, f32list rhs)
    f64list ListSub(f64list lhs, f64list rhs)

## ListMul
Return a new list after multiplying all elements in the list by a number.
For both overloads, `u16` products wrap modulo 65536.

For `i32list` and `i64list`, both list-scalar and list-list overloads have the
same [signed-overflow preconditions as `ListAdd`](#listadd): every element
result must fit in its signed element type, without automatic widening or
guaranteed wraparound or `RuntimeError` on overflow.

    u8list  ListMul(u8list lhs, u8 rhs)
    u16list ListMul(u16list lhs, u16 rhs)
    u32list ListMul(u32list lhs, u32 rhs)
    u64list ListMul(u64list lhs, u64 rhs)
    i8list  ListMul(i8list lhs, i8 rhs)
    i16list ListMul(i16list lhs, i16 rhs)
    i32list ListMul(i32list lhs, i32 rhs)
    i64list ListMul(i64list lhs, i64 rhs)
    f32list ListMul(f32list lhs, f32 rhs)
    f64list ListMul(f64list lhs, f64 rhs)

Multiply two lists element-wise and return a new list. Both lists must have equal length.

    u8list  ListMul(u8list lhs, u8list rhs)
    u16list ListMul(u16list lhs, u16list rhs)
    u32list ListMul(u32list lhs, u32list rhs)
    u64list ListMul(u64list lhs, u64list rhs)
    i8list  ListMul(i8list lhs, i8list rhs)
    i16list ListMul(i16list lhs, i16list rhs)
    i32list ListMul(i32list lhs, i32list rhs)
    i64list ListMul(i64list lhs, i64list rhs)
    f32list ListMul(f32list lhs, f32list rhs)
    f64list ListMul(f64list lhs, f64list rhs)

## ListDiv
Return a new list after dividing all elements in the list by a given number.

    u8list  ListDiv(u8list lhs, u8 rhs)
    u16list ListDiv(u16list lhs, u16 rhs)
    u32list ListDiv(u32list lhs, u32 rhs)
    u64list ListDiv(u64list lhs, u64 rhs)
    i8list  ListDiv(i8list lhs, i8 rhs)
    i16list ListDiv(i16list lhs, i16 rhs)
    i32list ListDiv(i32list lhs, i32 rhs)
    i64list ListDiv(i64list lhs, i64 rhs)
    f32list ListDiv(f32list lhs, f32 rhs)
    f64list ListDiv(f64list lhs, f64 rhs)

Divide two lists element-wise and return a new list. Both lists must have equal length.

    u8list  ListDiv(u8list lhs, u8list rhs)
    u16list ListDiv(u16list lhs, u16list rhs)
    u32list ListDiv(u32list lhs, u32list rhs)
    u64list ListDiv(u64list lhs, u64list rhs)
    i8list  ListDiv(i8list lhs, i8list rhs)
    i16list ListDiv(i16list lhs, i16list rhs)
    i32list ListDiv(i32list lhs, i32list rhs)
    i64list ListDiv(i64list lhs, i64list rhs)
    f32list ListDiv(f32list lhs, f32list rhs)
    f64list ListDiv(f64list lhs, f64list rhs)

## ListMod
Return a new list after applying the modulus operation to all elements in the list with a given number.

    u8list  ListMod(u8list lhs, u8 rhs)
    u16list ListMod(u16list lhs, u16 rhs)
    u32list ListMod(u32list lhs, u32 rhs)
    u64list ListMod(u64list lhs, u64 rhs)
    i8list  ListMod(i8list lhs, i8 rhs)
    i16list ListMod(i16list lhs, i16 rhs)
    i32list ListMod(i32list lhs, i32 rhs)
    i64list ListMod(i64list lhs, i64 rhs)

Apply the modulus operation element-wise on two lists and return a new list. Both lists must have equal length.

    u8list  ListMod(u8list lhs, u8list rhs)
    u16list ListMod(u16list lhs, u16list rhs)
    u32list ListMod(u32list lhs, u32list rhs)
    u64list ListMod(u64list lhs, u64list rhs)
    i8list  ListMod(i8list lhs, i8list rhs)
    i16list ListMod(i16list lhs, i16list rhs)
    i32list ListMod(i32list lhs, i32list rhs)
    i64list ListMod(i64list lhs, i64list rhs)

## ListBitwiseAnd
Return a new list after performing a bitwise AND operation between all elements in the list and a given number.

    u8list  ListBitwiseAnd(u8list lhs, u8 rhs)
    u16list ListBitwiseAnd(u16list lhs, u16 rhs)
    u32list ListBitwiseAnd(u32list lhs, u32 rhs)
    u64list ListBitwiseAnd(u64list lhs, u64 rhs)
    i8list  ListBitwiseAnd(i8list lhs, i8 rhs)
    i16list ListBitwiseAnd(i16list lhs, i16 rhs)
    i32list ListBitwiseAnd(i32list lhs, i32 rhs)
    i64list ListBitwiseAnd(i64list lhs, i64 rhs)

Perform a bitwise AND operation element-wise on two lists and return a new list. Both lists must have equal length.

    u8list  ListBitwiseAnd(u8list lhs, u8list rhs)
    u16list ListBitwiseAnd(u16list lhs, u16list rhs)
    u32list ListBitwiseAnd(u32list lhs, u32list rhs)
    u64list ListBitwiseAnd(u64list lhs, u64list rhs)
    i8list  ListBitwiseAnd(i8list lhs, i8list rhs)
    i16list ListBitwiseAnd(i16list lhs, i16list rhs)
    i32list ListBitwiseAnd(i32list lhs, i32list rhs)
    i64list ListBitwiseAnd(i64list lhs, i64list rhs)

## ListBitwiseOr
Return a new list after performing a bitwise OR operation between all elements in the list and a given number.

    u8list  ListBitwiseOr(u8list lhs, u8 rhs)
    u16list ListBitwiseOr(u16list lhs, u16 rhs)
    u32list ListBitwiseOr(u32list lhs, u32 rhs)
    u64list ListBitwiseOr(u64list lhs, u64 rhs)
    i8list  ListBitwiseOr(i8list lhs, i8 rhs)
    i16list ListBitwiseOr(i16list lhs, i16 rhs)
    i32list ListBitwiseOr(i32list lhs, i32 rhs)
    i64list ListBitwiseOr(i64list lhs, i64 rhs)

Perform a bitwise OR operation element-wise on two lists and return a new list. Both lists must have equal length.

    u8list  ListBitwiseOr(u8list lhs, u8list rhs)
    u16list ListBitwiseOr(u16list lhs, u16list rhs)
    u32list ListBitwiseOr(u32list lhs, u32list rhs)
    u64list ListBitwiseOr(u64list lhs, u64list rhs)
    i8list  ListBitwiseOr(i8list lhs, i8list rhs)
    i16list ListBitwiseOr(i16list lhs, i16list rhs)
    i32list ListBitwiseOr(i32list lhs, i32list rhs)
    i64list ListBitwiseOr(i64list lhs, i64list rhs)

## ListBitwiseXor
Return a new list after performing a bitwise XOR operation between all elements in the list and a given number.

    u8list  ListBitwiseXor(u8list lhs, u8 rhs)
    u16list ListBitwiseXor(u16list lhs, u16 rhs)
    u32list ListBitwiseXor(u32list lhs, u32 rhs)
    u64list ListBitwiseXor(u64list lhs, u64 rhs)
    i8list  ListBitwiseXor(i8list lhs, i8 rhs)
    i16list ListBitwiseXor(i16list lhs, i16 rhs)
    i32list ListBitwiseXor(i32list lhs, i32 rhs)
    i64list ListBitwiseXor(i64list lhs, i64 rhs)

Perform a bitwise XOR operation element-wise on two lists and return a new list. Both lists must have equal length.

    u8list  ListBitwiseXor(u8list lhs, u8list rhs)
    u16list ListBitwiseXor(u16list lhs, u16list rhs)
    u32list ListBitwiseXor(u32list lhs, u32list rhs)
    u64list ListBitwiseXor(u64list lhs, u64list rhs)
    i8list  ListBitwiseXor(i8list lhs, i8list rhs)
    i16list ListBitwiseXor(i16list lhs, i16list rhs)
    i32list ListBitwiseXor(i32list lhs, i32list rhs)
    i64list ListBitwiseXor(i64list lhs, i64list rhs)

## ListExp
Return a new list after performing the exp operation on all elements in the list.

    f64list ListExp(u8list src)
    f64list ListExp(u16list src)
    f64list ListExp(u32list src)
    f64list ListExp(u64list src)
    f64list ListExp(i8list src)
    f64list ListExp(i16list src)
    f64list ListExp(i32list src)
    f64list ListExp(i64list src)
    f32list ListExp(f32list src)
    f64list ListExp(f64list src)

## ListLog
Return a new list after performing the log operation on all elements in the list.

    f64list ListLog(u8list src)
    f64list ListLog(u16list src)
    f64list ListLog(u32list src)
    f64list ListLog(u64list src)
    f64list ListLog(i8list src)
    f64list ListLog(i16list src)
    f64list ListLog(i32list src)
    f64list ListLog(i64list src)
    f32list ListLog(f32list src)
    f64list ListLog(f64list src)

## ListLog2
Return a new list after performing the log2 operation on all elements in the list.

    f64list ListLog2(u8list src)
    f64list ListLog2(u16list src)
    f64list ListLog2(u32list src)
    f64list ListLog2(u64list src)
    f64list ListLog2(i8list src)
    f64list ListLog2(i16list src)
    f64list ListLog2(i32list src)
    f64list ListLog2(i64list src)
    f32list ListLog2(f32list src)
    f64list ListLog2(f64list src)

## ListLog10
Return a new list after performing the log10 operation on all elements in the list.

    f64list ListLog10(u8list src)
    f64list ListLog10(u16list src)
    f64list ListLog10(u32list src)
    f64list ListLog10(u64list src)
    f64list ListLog10(i8list src)
    f64list ListLog10(i16list src)
    f64list ListLog10(i32list src)
    f64list ListLog10(i64list src)
    f32list ListLog10(f32list src)
    f64list ListLog10(f64list src)

## ListCeil
Return a new list after performing the ceil operation on all elements in the list.

    f32list ListCeil(f32list src)
    f64list ListCeil(f64list src)

## ListFloor
Return a new list after performing the floor operation on all elements in the list.

    f32list ListFloor(f32list src)
    f64list ListFloor(f64list src)

## ListRound
Return a new list after performing the round operation on all elements in the list.

    f32list ListRound(f32list src)
    f64list ListRound(f64list src)

## ListMin
Return a new list after performing the min operation between each element in the list and a given number.

Each result is `rhs < lhs[i] ? rhs : lhs[i]`, in both SIMD and scalar paths.
For floating-point input, if either operand is NaN the comparison is false
and `lhs[i]` is retained. Thus a NaN in the list propagates, while a NaN
`rhs` leaves a non-NaN list element unchanged. Equal values also retain
`lhs[i]`, including the sign of zero. This is operand-order-sensitive
`std::min` behavior, not an ignore-NaN `fmin` operation.

    u8list  ListMin(u8list lhs, u8 rhs)
    u16list ListMin(u16list lhs, u16 rhs)
    u32list ListMin(u32list lhs, u32 rhs)
    u64list ListMin(u64list lhs, u64 rhs)
    i8list  ListMin(i8list lhs, i8 rhs)
    i16list ListMin(i16list lhs, i16 rhs)
    i32list ListMin(i32list lhs, i32 rhs)
    i64list ListMin(i64list lhs, i64 rhs)
    f32list ListMin(f32list lhs, f32 rhs)
    f64list ListMin(f64list lhs, f64 rhs)

## ListMax
Return a new list after performing the max operation between each element in the list and a given number.

Each result is `lhs[i] < rhs ? rhs : lhs[i]`, in both SIMD and scalar paths.
If either floating-point operand is NaN, or the values compare equal,
`lhs[i]` is retained, including a list NaN or the sign of zero. A NaN
`rhs` leaves a non-NaN list element unchanged. This is `std::max`
operand-order behavior, not an ignore-NaN `fmax` operation.

    u8list  ListMax(u8list lhs, u8 rhs)
    u16list ListMax(u16list lhs, u16 rhs)
    u32list ListMax(u32list lhs, u32 rhs)
    u64list ListMax(u64list lhs, u64 rhs)
    i8list  ListMax(i8list lhs, i8 rhs)
    i16list ListMax(i16list lhs, i16 rhs)
    i32list ListMax(i32list lhs, i32 rhs)
    i64list ListMax(i64list lhs, i64 rhs)
    f32list ListMax(f32list lhs, f32 rhs)
    f64list ListMax(f64list lhs, f64 rhs)

## Bitmap Format

Bitmaps are packed `u8list` values, not lists with one byte per element.
Element `i` corresponds to bit `i % 8` of `bitmap.data[i / 8]`; the first
element uses the least significant bit of the first byte. For example,
`[5u8]` has bits 0 and 2 set.

For `n` elements, the required byte length is `n / 8 + (n % 8 != 0)`.
`Gen*Bitmap` returns exactly this many bytes and clears unused high bits
of the final byte. Empty input produces an empty bitmap. Comparison between
two lists requires equal element counts.

`FilterByBitmap` retains set-bit elements in source order. It requires the
exact byte length and zero unused high bits. `IfByBitmap` uses a set bit to
select `lhs` and a clear bit to select `rhs`, broadcasting a scalar operand;
it accepts at least the required byte length and ignores bits beyond the
result length. Two list operands must have equal lengths. Length mismatches
are reported as runtime errors.

```text
values = [10, 20, 30];
bitmap = GenLargeBitmap(values, 15); // [6u8]: bits 1 and 2 set
selected = FilterByBitmap(values, bitmap); // [20, 30]
IfByBitmap(bitmap, values, 0);      // [0, 20, 30]
```

`CountBits` counts every set bit in every byte; it has no separate element
count and does not mask padding. Clear unused bits when building a bitmap
manually. See [FilterByBitmap](#filterbybitmap) for explicit count forms.

## GenLargeBitmap
Return a bitmap representation after performing a greater-than comparison on all elements in the list.

    u8list GenLargeBitmap(u8list, u8)
    u8list GenLargeBitmap(u16list, u16)
    u8list GenLargeBitmap(u32list, u32)
    u8list GenLargeBitmap(u64list, u64)
    u8list GenLargeBitmap(i8list, i8)
    u8list GenLargeBitmap(i16list, i16)
    u8list GenLargeBitmap(i32list, i32)
    u8list GenLargeBitmap(i64list, i64)
    u8list GenLargeBitmap(f32list, f32)
    u8list GenLargeBitmap(f64list, f64)

Return a bitmap representing the results of greater-than comparisons for each element in the two lists. Both lists must have equal length.

    u8list GenLargeBitmap(u8list, u8list)
    u8list GenLargeBitmap(u16list, u16list)
    u8list GenLargeBitmap(u32list, u32list)
    u8list GenLargeBitmap(u64list, u64list)
    u8list GenLargeBitmap(i8list, i8list)
    u8list GenLargeBitmap(i16list, i16list)
    u8list GenLargeBitmap(i32list, i32list)
    u8list GenLargeBitmap(i64list, i64list)
    u8list GenLargeBitmap(f32list, f32list)
    u8list GenLargeBitmap(f64list, f64list)

## GenLargeEqualBitmap
Return a bitmap representation after performing a greater-than or equal comparison on all elements in the list.

    u8list GenLargeEqualBitmap(u8list, u8)
    u8list GenLargeEqualBitmap(u16list, u16)
    u8list GenLargeEqualBitmap(u32list, u32)
    u8list GenLargeEqualBitmap(u64list, u64)
    u8list GenLargeEqualBitmap(i8list, i8)
    u8list GenLargeEqualBitmap(i16list, i16)
    u8list GenLargeEqualBitmap(i32list, i32)
    u8list GenLargeEqualBitmap(i64list, i64)
    u8list GenLargeEqualBitmap(f32list, f32)
    u8list GenLargeEqualBitmap(f64list, f64)

Return a bitmap representing the results of greater-than or equal comparisons for each element in the two lists. Both lists must have equal length.

    u8list GenLargeEqualBitmap(u8list, u8list)
    u8list GenLargeEqualBitmap(u16list, u16list)
    u8list GenLargeEqualBitmap(u32list, u32list)
    u8list GenLargeEqualBitmap(u64list, u64list)
    u8list GenLargeEqualBitmap(i8list, i8list)
    u8list GenLargeEqualBitmap(i16list, i16list)
    u8list GenLargeEqualBitmap(i32list, i32list)
    u8list GenLargeEqualBitmap(i64list, i64list)
    u8list GenLargeEqualBitmap(f32list, f32list)
    u8list GenLargeEqualBitmap(f64list, f64list)

## GenEqualBitmap
Return a bitmap representation after performing a equal comparison on all elements in the list.

    u8list GenEqualBitmap(u8list, u8)
    u8list GenEqualBitmap(u16list, u16)
    u8list GenEqualBitmap(u32list, u32)
    u8list GenEqualBitmap(u64list, u64)
    u8list GenEqualBitmap(i8list, i8)
    u8list GenEqualBitmap(i16list, i16)
    u8list GenEqualBitmap(i32list, i32)
    u8list GenEqualBitmap(i64list, i64)
    u8list GenEqualBitmap(f32list, f32)
    u8list GenEqualBitmap(f64list, f64)

Return a bitmap representing the results of equal comparisons for each element in the two lists. Both lists must have equal length.

    u8list GenEqualBitmap(u8list, u8list)
    u8list GenEqualBitmap(u16list, u16list)
    u8list GenEqualBitmap(u32list, u32list)
    u8list GenEqualBitmap(u64list, u64list)
    u8list GenEqualBitmap(i8list, i8list)
    u8list GenEqualBitmap(i16list, i16list)
    u8list GenEqualBitmap(i32list, i32list)
    u8list GenEqualBitmap(i64list, i64list)
    u8list GenEqualBitmap(f32list, f32list)
    u8list GenEqualBitmap(f64list, f64list)

## GenLessBitmap
Return a bitmap representation after performing a less-than comparison on all elements in the list.

    u8list GenLessBitmap(u8list, u8)
    u8list GenLessBitmap(u16list, u16)
    u8list GenLessBitmap(u32list, u32)
    u8list GenLessBitmap(u64list, u64)
    u8list GenLessBitmap(i8list, i8)
    u8list GenLessBitmap(i16list, i16)
    u8list GenLessBitmap(i32list, i32)
    u8list GenLessBitmap(i64list, i64)
    u8list GenLessBitmap(f32list, f32)
    u8list GenLessBitmap(f64list, f64)

Return a bitmap representing the results of less-than comparisons for each element in the two lists. Both lists must have equal length.

    u8list GenLessBitmap(u8list, u8list)
    u8list GenLessBitmap(u16list, u16list)
    u8list GenLessBitmap(u32list, u32list)
    u8list GenLessBitmap(u64list, u64list)
    u8list GenLessBitmap(i8list, i8list)
    u8list GenLessBitmap(i16list, i16list)
    u8list GenLessBitmap(i32list, i32list)
    u8list GenLessBitmap(i64list, i64list)
    u8list GenLessBitmap(f32list, f32list)
    u8list GenLessBitmap(f64list, f64list)

## GenLessEqualBitmap
Return a bitmap representation after performing a less-than or equal comparison on all elements in the list.

    u8list GenLessEqualBitmap(u8list, u8)
    u8list GenLessEqualBitmap(u16list, u16)
    u8list GenLessEqualBitmap(u32list, u32)
    u8list GenLessEqualBitmap(u64list, u64)
    u8list GenLessEqualBitmap(i8list, i8)
    u8list GenLessEqualBitmap(i16list, i16)
    u8list GenLessEqualBitmap(i32list, i32)
    u8list GenLessEqualBitmap(i64list, i64)
    u8list GenLessEqualBitmap(f32list, f32)
    u8list GenLessEqualBitmap(f64list, f64)

Return a bitmap representing the results of less-than or equal comparisons for each element in the two lists. Both lists must have equal length.

    u8list GenLessEqualBitmap(u8list, u8list)
    u8list GenLessEqualBitmap(u16list, u16list)
    u8list GenLessEqualBitmap(u32list, u32list)
    u8list GenLessEqualBitmap(u64list, u64list)
    u8list GenLessEqualBitmap(i8list, i8list)
    u8list GenLessEqualBitmap(i16list, i16list)
    u8list GenLessEqualBitmap(i32list, i32list)
    u8list GenLessEqualBitmap(i64list, i64list)
    u8list GenLessEqualBitmap(f32list, f32list)
    u8list GenLessEqualBitmap(f64list, f64list)

## GenNotEqualBitmap
Return a bitmap representation after performing a not equal comparison on all elements in the list.

    u8list GenNotEqualBitmap(u8list, u8)
    u8list GenNotEqualBitmap(u16list, u16)
    u8list GenNotEqualBitmap(u32list, u32)
    u8list GenNotEqualBitmap(u64list, u64)
    u8list GenNotEqualBitmap(i8list, i8)
    u8list GenNotEqualBitmap(i16list, i16)
    u8list GenNotEqualBitmap(i32list, i32)
    u8list GenNotEqualBitmap(i64list, i64)
    u8list GenNotEqualBitmap(f32list, f32)
    u8list GenNotEqualBitmap(f64list, f64)

Return a bitmap representing the results of not equal comparisons for each element in the two lists. Both lists must have equal length.

    u8list GenNotEqualBitmap(u8list, u8list)
    u8list GenNotEqualBitmap(u16list, u16list)
    u8list GenNotEqualBitmap(u32list, u32list)
    u8list GenNotEqualBitmap(u64list, u64list)
    u8list GenNotEqualBitmap(i8list, i8list)
    u8list GenNotEqualBitmap(i16list, i16list)
    u8list GenNotEqualBitmap(i32list, i32list)
    u8list GenNotEqualBitmap(i64list, i64list)
    u8list GenNotEqualBitmap(f32list, f32list)
    u8list GenNotEqualBitmap(f64list, f64list)

## FilterByBitmap
Return a new list containing the source elements whose bits are 1, preserving
source order. See [Bitmap Format](#bitmap-format) for layout, byte length,
and padding requirements. The two-argument form obtains the selected count
using the same internal operation as the default `CountBits(bitmap)`.

The registry also exposes three-argument forms with a final `u64` selected
count and retained `u32` count overloads. Prefer the two-argument form.
The explicit count must equal the actual number of set bits in the bitmap.
The built-in forms count bits before calling the filtering kernel. A mismatched
count skips the kernel and silently returns an empty list (`{nullptr, 0}`),
without recording an error; `Execute` returns OK unless another operation
reports an error. Arguments are still evaluated, and other computations and
dependent callbacks continue. Dependent callbacks must tolerate empty lists.
When the count check passes, bitmap byte length and padding violations still
record a runtime error in the kernel.

The count and filtering kernels are protected internal functions. Overriding
public `CountBits` does not replace the count used by built-in filtering.
By default, `CountBits` and the filtering checks emit the same read-only count
call, so LLVM can share identical calls; the two-argument form has no explicit
count comparison. Overriding a public `FilterByBitmap` signature affects only
that exact signature, not the other count widths or argument counts. For C
overrides requiring a context, use `RegisterReadOnlyCFuncWithExecCtx` to register
both the natural signature and its explicit-context alias.
Previously saved artifacts must be recompiled to use this validation; loading
does not rewrite their calls.

    u8list  FilterByBitmap(u8list src, u8list bitmap)
    u16list FilterByBitmap(u16list src, u8list bitmap)
    u32list FilterByBitmap(u32list src, u8list bitmap)
    u64list FilterByBitmap(u64list src, u8list bitmap)
    i8list  FilterByBitmap(i8list src, u8list bitmap)
    i16list FilterByBitmap(i16list src, u8list bitmap)
    i32list FilterByBitmap(i32list src, u8list bitmap)
    i64list FilterByBitmap(i64list src, u8list bitmap)
    f32list FilterByBitmap(f32list src, u8list bitmap)
    f64list FilterByBitmap(f64list src, u8list bitmap)

## CountBits
Count the number of 1s in all bytes of the bitmap, including any set padding
bits. It does not know the corresponding list length. Generated bitmaps have
zero padding; manually constructed ones must clear unused high bits before
filtering.

    u64 CountBits(u8list)

## IfLarge
Traverse the list to find all values that meet the condition of being greater than the specified value, modify them to the target value, and return a new list.

    u8list  IfLarge(u8list src, u8 cmp_value, u8 target_value)
    u16list IfLarge(u16list src, u16 cmp_value, u16 target_value)
    u32list IfLarge(u32list src, u32 cmp_value, u32 target_value)
    u64list IfLarge(u64list src, u64 cmp_value, u64 target_value)
    i8list  IfLarge(i8list src, i8 cmp_value, i8 target_value)
    i16list IfLarge(i16list src, i16 cmp_value, i16 target_value)
    i32list IfLarge(i32list src, i32 cmp_value, i32 target_value)
    i64list IfLarge(i64list src, i64 cmp_value, i64 target_value)
    f32list IfLarge(f32list src, f32 cmp_value, f32 target_value)
    f64list IfLarge(f64list src, f64 cmp_value, f64 target_value)

## IfLargeEqual
Traverse the list to find all values that meet the condition of being greater than or equal to the specified value, modify them to the target value, and return a new list.

    u8list  IfLargeEqual(u8list src, u8 cmp_value, u8 target_value)
    u16list IfLargeEqual(u16list src, u16 cmp_value, u16 target_value)
    u32list IfLargeEqual(u32list src, u32 cmp_value, u32 target_value)
    u64list IfLargeEqual(u64list src, u64 cmp_value, u64 target_value)
    i8list  IfLargeEqual(i8list src, i8 cmp_value, i8 target_value)
    i16list IfLargeEqual(i16list src, i16 cmp_value, i16 target_value)
    i32list IfLargeEqual(i32list src, i32 cmp_value, i32 target_value)
    i64list IfLargeEqual(i64list src, i64 cmp_value, i64 target_value)
    f32list IfLargeEqual(f32list src, f32 cmp_value, f32 target_value)
    f64list IfLargeEqual(f64list src, f64 cmp_value, f64 target_value)

## IfEqual
Traverse the list to find all values that meet the condition of being equal to the specified value, modify them to the target value, and return a new list.

    u8list  IfEqual(u8list src, u8 cmp_value, u8 target_value)
    u16list IfEqual(u16list src, u16 cmp_value, u16 target_value)
    u32list IfEqual(u32list src, u32 cmp_value, u32 target_value)
    u64list IfEqual(u64list src, u64 cmp_value, u64 target_value)
    i8list  IfEqual(i8list src, i8 cmp_value, i8 target_value)
    i16list IfEqual(i16list src, i16 cmp_value, i16 target_value)
    i32list IfEqual(i32list src, i32 cmp_value, i32 target_value)
    i64list IfEqual(i64list src, i64 cmp_value, i64 target_value)
    f32list IfEqual(f32list src, f32 cmp_value, f32 target_value)
    f64list IfEqual(f64list src, f64 cmp_value, f64 target_value)

## IfLess
Traverse the list to find all values that meet the condition of being less than the specified value, modify them to the target value, and return a new list.

    u8list  IfLess(u8list src, u8 cmp_value, u8 target_value)
    u16list IfLess(u16list src, u16 cmp_value, u16 target_value)
    u32list IfLess(u32list src, u32 cmp_value, u32 target_value)
    u64list IfLess(u64list src, u64 cmp_value, u64 target_value)
    i8list  IfLess(i8list src, i8 cmp_value, i8 target_value)
    i16list IfLess(i16list src, i16 cmp_value, i16 target_value)
    i32list IfLess(i32list src, i32 cmp_value, i32 target_value)
    i64list IfLess(i64list src, i64 cmp_value, i64 target_value)
    f32list IfLess(f32list src, f32 cmp_value, f32 target_value)
    f64list IfLess(f64list src, f64 cmp_value, f64 target_value)

## IfLessEqual
Traverse the list to find all values that meet the condition of being less than or equal to the specified value, modify them to the target value, and return a new list.

    u8list  IfLessEqual(u8list src, u8 cmp_value, u8 target_value)
    u16list IfLessEqual(u16list src, u16 cmp_value, u16 target_value)
    u32list IfLessEqual(u32list src, u32 cmp_value, u32 target_value)
    u64list IfLessEqual(u64list src, u64 cmp_value, u64 target_value)
    i8list  IfLessEqual(i8list src, i8 cmp_value, i8 target_value)
    i16list IfLessEqual(i16list src, i16 cmp_value, i16 target_value)
    i32list IfLessEqual(i32list src, i32 cmp_value, i32 target_value)
    i64list IfLessEqual(i64list src, i64 cmp_value, i64 target_value)
    f32list IfLessEqual(f32list src, f32 cmp_value, f32 target_value)
    f64list IfLessEqual(f64list src, f64 cmp_value, f64 target_value)

## IfNotEqual
Traverse the list to find all values that meet the condition of being not equal to the specified value, modify them to the target value, and return a new list.

    u8list  IfNotEqual(u8list src, u8 cmp_value, u8 target_value)
    u16list IfNotEqual(u16list src, u16 cmp_value, u16 target_value)
    u32list IfNotEqual(u32list src, u32 cmp_value, u32 target_value)
    u64list IfNotEqual(u64list src, u64 cmp_value, u64 target_value)
    i8list  IfNotEqual(i8list src, i8 cmp_value, i8 target_value)
    i16list IfNotEqual(i16list src, i16 cmp_value, i16 target_value)
    i32list IfNotEqual(i32list src, i32 cmp_value, i32 target_value)
    i64list IfNotEqual(i64list src, i64 cmp_value, i64 target_value)
    f32list IfNotEqual(f32list src, f32 cmp_value, f32 target_value)
    f64list IfNotEqual(f64list src, f64 cmp_value, f64 target_value)

## IfByBitmap
Return a new list selecting `lhs` for each set bit and `rhs` for each clear
bit. A scalar operand is broadcast; list operands must have equal lengths.
The result length is the list operand's length. See
[Bitmap Format](#bitmap-format) for bit order and minimum bitmap byte length.

    u8list  IfByBitmap(u8list bitmap, u8list lhs, u8 rhs)
    u16list IfByBitmap(u8list bitmap, u16list lhs, u16 rhs)
    u32list IfByBitmap(u8list bitmap, u32list lhs, u32 rhs)
    u64list IfByBitmap(u8list bitmap, u64list lhs, u64 rhs)
    i8list  IfByBitmap(u8list bitmap, i8list lhs, i8 rhs)
    i16list IfByBitmap(u8list bitmap, i16list lhs, i16 rhs)
    i32list IfByBitmap(u8list bitmap, i32list lhs, i32 rhs)
    i64list IfByBitmap(u8list bitmap, i64list lhs, i64 rhs)
    f32list IfByBitmap(u8list bitmap, f32list lhs, f32 rhs)
    f64list IfByBitmap(u8list bitmap, f64list lhs, f64 rhs)

    u8list  IfByBitmap(u8list bitmap, u8 lhs, u8list rhs)
    u16list IfByBitmap(u8list bitmap, u16 lhs, u16list rhs)
    u32list IfByBitmap(u8list bitmap, u32 lhs, u32list rhs)
    u64list IfByBitmap(u8list bitmap, u64 lhs, u64list rhs)
    i8list  IfByBitmap(u8list bitmap, i8 lhs, i8list rhs)
    i16list IfByBitmap(u8list bitmap, i16 lhs, i16list rhs)
    i32list IfByBitmap(u8list bitmap, i32 lhs, i32list rhs)
    i64list IfByBitmap(u8list bitmap, i64 lhs, i64list rhs)
    f32list IfByBitmap(u8list bitmap, f32 lhs, f32list rhs)
    f64list IfByBitmap(u8list bitmap, f64 lhs, f64list rhs)

    u8list  IfByBitmap(u8list bitmap, u8list lhs, u8list rhs)
    u16list IfByBitmap(u8list bitmap, u16list lhs, u16list rhs)
    u32list IfByBitmap(u8list bitmap, u32list lhs, u32list rhs)
    u64list IfByBitmap(u8list bitmap, u64list lhs, u64list rhs)
    i8list  IfByBitmap(u8list bitmap, i8list lhs, i8list rhs)
    i16list IfByBitmap(u8list bitmap, i16list lhs, i16list rhs)
    i32list IfByBitmap(u8list bitmap, i32list lhs, i32list rhs)
    i64list IfByBitmap(u8list bitmap, i64list lhs, i64list rhs)
    f32list IfByBitmap(u8list bitmap, f32list lhs, f32list rhs)
    f64list IfByBitmap(u8list bitmap, f64list lhs, f64list rhs)

## MurmurHash3X8632
Return the MurmurHash3_x86_32 hash of the list's raw element bytes, using
seed `0x9747b28c`. Only `len * sizeof(element)` bytes starting at `data` are
hashed; the list descriptor is not hashed.

Floating-point values are not normalized: `+0.0` and `-0.0` have different
byte representations and can produce different hashes. NaN sign and payload
bits also participate in the hash. This differs from the key equivalence of
[`GroupIndex`](#groupindex), [`Unique`](#unique),
[`CountDistinct`](#countdistinct), and [`ListLookupIndex`](#listlookupindex),
which treat both zeros as one key and all NaNs as one key. Do not use this
raw-byte hash directly as a hasher for that key equivalence.

The input bytes use the element type's native representation and byte order;
the hash is not a portable numeric encoding across types or platforms.

The imported implementation retains its `int` byte-length interface. Input
byte size (`len * sizeof(element)`) must not exceed `INT_MAX`; larger inputs
are unsupported, with no runtime size check.

    u32 MurmurHash3X8632(u8list)
    u32 MurmurHash3X8632(u16list)
    u32 MurmurHash3X8632(u32list)
    u32 MurmurHash3X8632(u64list)
    u32 MurmurHash3X8632(i8list)
    u32 MurmurHash3X8632(i16list)
    u32 MurmurHash3X8632(i32list)
    u32 MurmurHash3X8632(i64list)
    u32 MurmurHash3X8632(f32list)
    u32 MurmurHash3X8632(f64list)

## ListCast

List Type Conversion Functions. Cast a list from one element type to another.

String-to-integer list overloads use the same strict decimal parsing as the
scalar casts. The first invalid or out-of-range element produces
an error with its zero-based index; empty lists are valid. Recorded errors
produce `RuntimeError`. See
[String-to-Integer Casts](../README.md#string-to-integer-casts) for details.

Floating-point to integer list casts truncate each element toward zero.
Every input element must be finite, and its truncated value must fit the
destination integer type. For example, `CastI8List([127.9, -128.9])` returns
`[127, -128]`, and `CastU8List([-0.9])` returns `[0]`.

`NaN`, infinities, or an out-of-range truncated value have undefined behavior,
as in C++, without runtime range checks or a guaranteed `RuntimeError`;
`Compile` and `Execute` may return `OK`. No saturation or wraparound result
is promised. Compiler-generated SIMD and scalar tail paths may produce
different results for invalid inputs, depending on element position, list
length, compiler options, or target architecture. Disabling vectorization
does not make an invalid conversion defined. See
[Numeric Operation Preconditions](../README.md#numeric-operation-preconditions).
These constraints apply to `f32list`/`f64list` input passed to integer list
casts, not string parsing or integer-to-integer conversion.

Numeric/String list to numeric list conversion:

    u8list  CastU8List(i8list src)
    u8list  CastU8List(u16list src)
    u8list  CastU8List(i16list src)
    u8list  CastU8List(u32list src)
    u8list  CastU8List(i32list src)
    u8list  CastU8List(u64list src)
    u8list  CastU8List(i64list src)
    u8list  CastU8List(f32list src)
    u8list  CastU8List(f64list src)
    u8list  CastU8List(stringlist src)

    i8list  CastI8List(u8list src)
    i8list  CastI8List(u16list src)
    i8list  CastI8List(i16list src)
    i8list  CastI8List(u32list src)
    i8list  CastI8List(i32list src)
    i8list  CastI8List(u64list src)
    i8list  CastI8List(i64list src)
    i8list  CastI8List(f32list src)
    i8list  CastI8List(f64list src)
    i8list  CastI8List(stringlist src)

    u16list CastU16List(u8list src)
    u16list CastU16List(i8list src)
    u16list CastU16List(i16list src)
    u16list CastU16List(u32list src)
    u16list CastU16List(i32list src)
    u16list CastU16List(u64list src)
    u16list CastU16List(i64list src)
    u16list CastU16List(f32list src)
    u16list CastU16List(f64list src)
    u16list CastU16List(stringlist src)

    i16list CastI16List(u8list src)
    i16list CastI16List(i8list src)
    i16list CastI16List(u16list src)
    i16list CastI16List(u32list src)
    i16list CastI16List(i32list src)
    i16list CastI16List(u64list src)
    i16list CastI16List(i64list src)
    i16list CastI16List(f32list src)
    i16list CastI16List(f64list src)
    i16list CastI16List(stringlist src)

    u32list CastU32List(u8list src)
    u32list CastU32List(i8list src)
    u32list CastU32List(u16list src)
    u32list CastU32List(i16list src)
    u32list CastU32List(i32list src)
    u32list CastU32List(u64list src)
    u32list CastU32List(i64list src)
    u32list CastU32List(f32list src)
    u32list CastU32List(f64list src)
    u32list CastU32List(stringlist src)

    i32list CastI32List(u8list src)
    i32list CastI32List(i8list src)
    i32list CastI32List(u16list src)
    i32list CastI32List(i16list src)
    i32list CastI32List(u32list src)
    i32list CastI32List(u64list src)
    i32list CastI32List(i64list src)
    i32list CastI32List(f32list src)
    i32list CastI32List(f64list src)
    i32list CastI32List(stringlist src)

    u64list CastU64List(u8list src)
    u64list CastU64List(i8list src)
    u64list CastU64List(u16list src)
    u64list CastU64List(i16list src)
    u64list CastU64List(u32list src)
    u64list CastU64List(i32list src)
    u64list CastU64List(i64list src)
    u64list CastU64List(f32list src)
    u64list CastU64List(f64list src)
    u64list CastU64List(stringlist src)

    i64list CastI64List(u8list src)
    i64list CastI64List(i8list src)
    i64list CastI64List(u16list src)
    i64list CastI64List(i16list src)
    i64list CastI64List(u32list src)
    i64list CastI64List(i32list src)
    i64list CastI64List(u64list src)
    i64list CastI64List(f32list src)
    i64list CastI64List(f64list src)
    i64list CastI64List(stringlist src)

    f32list CastF32List(u8list src)
    f32list CastF32List(i8list src)
    f32list CastF32List(u16list src)
    f32list CastF32List(i16list src)
    f32list CastF32List(u32list src)
    f32list CastF32List(i32list src)
    f32list CastF32List(u64list src)
    f32list CastF32List(i64list src)
    f32list CastF32List(f64list src)

    f64list CastF64List(u8list src)
    f64list CastF64List(i8list src)
    f64list CastF64List(u16list src)
    f64list CastF64List(i16list src)
    f64list CastF64List(u32list src)
    f64list CastF64List(i32list src)
    f64list CastF64List(u64list src)
    f64list CastF64List(i64list src)
    f64list CastF64List(f32list src)

Note: This library does not provide `stringlist` overloads of `CastF32List`
or `CastF64List`. String-to-integer list conversion uses `std::from_chars`
internally; this is a library limitation, not a general statement about
what C++17 implementations can parse.

Numeric list to string list conversion:

    stringlist CastStringList(u8list src)
    stringlist CastStringList(i8list src)
    stringlist CastStringList(u16list src)
    stringlist CastStringList(i16list src)
    stringlist CastStringList(u32list src)
    stringlist CastStringList(i32list src)
    stringlist CastStringList(u64list src)
    stringlist CastStringList(i64list src)
    stringlist CastStringList(f32list src)
    stringlist CastStringList(f64list src)

## ListLookupIndex
Given two lists `a` and `b` of the same element type, for each element in `a` return the position of its first occurrence in `b`. When an element of `a` is not found in `b`, the result entry is set to `u64max` (`std::numeric_limits<uint64_t>::max()`) as a miss sentinel. Internally a hash table over `b` is built, so the per-element lookup is amortised O(1).

The output length always equals `a.len`.

The `__BuildLookupTable*` and `__LookupTable*` helpers are protected internal
functions. They cannot be called through `FunctionNode` or overridden; use
`ListLookupIndex` as the public API. Their read-only attributes still allow
LLVM to share table builds for calls using the same `b` and execution context.

For floating-point keys, a NaN matches the first NaN in `b`, regardless of sign or payload. Positive and negative zero also match each other. Infinities match normally. This key equivalence does not change scalar `==` or `!=`; `Find` and `in` retain ordinary floating-point equality and do not match NaNs.

    u64list ListLookupIndex(u8list  a, u8list  b)
    u64list ListLookupIndex(i8list  a, i8list  b)
    u64list ListLookupIndex(u16list a, u16list b)
    u64list ListLookupIndex(i16list a, i16list b)
    u64list ListLookupIndex(u32list a, u32list b)
    u64list ListLookupIndex(i32list a, i32list b)
    u64list ListLookupIndex(u64list a, u64list b)
    u64list ListLookupIndex(i64list a, i64list b)
    u64list ListLookupIndex(f32list a, f32list b)
    u64list ListLookupIndex(f64list a, f64list b)
    u64list ListLookupIndex(stringlist a, stringlist b)

## Find
Return the index of the first occurrence of `value` in the list. Returns `u64max` (`std::numeric_limits<uint64_t>::max()`) when the value is not found. Unlike the hash-key equivalence of `ListLookupIndex`, floating-point `Find` uses ordinary equality, so NaN never matches. It composes naturally with `GetAt`: `GetAt(values, Find(keys, k))` performs a scalar join (miss falls through to `GetAt`'s out-of-bounds default of zero/empty).

    u64 Find(u8list     a, u8     value)
    u64 Find(i8list     a, i8     value)
    u64 Find(u16list    a, u16    value)
    u64 Find(i16list    a, i16    value)
    u64 Find(u32list    a, u32    value)
    u64 Find(i32list    a, i32    value)
    u64 Find(u64list    a, u64    value)
    u64 Find(i64list    a, i64    value)
    u64 Find(f32list    a, f32    value)
    u64 Find(f64list    a, f64    value)
    u64 Find(stringlist a, string value)

## FindSorted
Binary-search version of `Find`: O(log n) instead of O(n). The caller **must** guarantee `a` is sorted in ascending order (lexicographic order for `stringlist`); otherwise the result is unspecified. Returns `u64max` (same miss sentinel as `Find`) when `value` is absent, and the index of the first equal element when duplicates exist (same as `std::lower_bound`).

Floating-point lookup uses ordinary equality: a NaN query never matches,
positive and negative zero match each other, and infinities match normally.
Floating-point `a` must contain no NaNs so ordinary `<` defines its ascending
order. These preconditions apply to both scalar and batch overloads and are
not checked at runtime.

Use this over `Find` when the key list is large and known to be sorted (e.g. a pre-sorted dimension table).

    u64 FindSorted(u8list     a, u8     value)
    u64 FindSorted(i8list     a, i8     value)
    u64 FindSorted(u16list    a, u16    value)
    u64 FindSorted(i16list    a, i16    value)
    u64 FindSorted(u32list    a, u32    value)
    u64 FindSorted(i32list    a, i32    value)
    u64 FindSorted(u64list    a, u64    value)
    u64 FindSorted(i64list    a, i64    value)
    u64 FindSorted(f32list    a, f32    value)
    u64 FindSorted(f64list    a, f64    value)
    u64 FindSorted(stringlist a, string value)

The batch overload searches each element of `values` in the same ascending
list `a`. Both lists must have the same element type; `values` need not be
sorted. It returns a `u64list` with the same length and order as `values`.
Each entry is the first matching zero-based index in `a`, or `FindMiss()`
(`u64max`) when absent. Empty `values` produces an empty result; empty `a`
produces a miss for every query. Neither input is modified.

Each query performs a binary search, so for `n = a.len` and `m = values.len`
the total comparison cost is O(m log n) for nonempty `a`, with O(m) work to
produce the result. Only the O(m) result buffer is allocated in the execution
arena; no hash table or copy of `a` is built. The execution context is injected
automatically. The result composes with `ListGather`, `ListCompactIndex`, and
`ListCompactPositions`.

    u64list FindSorted(u8list     a, u8list     values)
    u64list FindSorted(i8list     a, i8list     values)
    u64list FindSorted(u16list    a, u16list    values)
    u64list FindSorted(i16list    a, i16list    values)
    u64list FindSorted(u32list    a, u32list    values)
    u64list FindSorted(i32list    a, i32list    values)
    u64list FindSorted(u64list    a, u64list    values)
    u64list FindSorted(i64list    a, i64list    values)
    u64list FindSorted(f32list    a, f32list    values)
    u64list FindSorted(f64list    a, f64list    values)
    u64list FindSorted(stringlist a, stringlist values)

Athena example:

```text
keys = [10, 20, 20, 40];
queries = [40, 20, 30, 20];
FindSorted(keys, queries);
```

Result: `[3, 1, 18446744073709551615, 1]`. The third entry is `FindMiss()`.

## FindMiss
Zero-arg function that returns the lookup-miss sentinel (`u64max`, i.e. `std::numeric_limits<uint64_t>::max()`). Use this instead of spelling out `18446744073709551615u64` when you need to compare against the miss value, e.g. `Find(keys, k) != FindMiss()`. Being a read-only pure function with no inputs, it is constant-folded at JIT time and has zero runtime cost.

    u64 FindMiss()


## ListCompactPositions
Takes a `u64list` produced by `ListLookupIndex` or batch `FindSorted` and returns the positions in the query list that hit (i.e. the indices in the raw list whose value is **not** the miss sentinel `u64max`). Useful for building the filtered query-side of a join.

Output length equals the number of hits; preserves the original order.

    u64list ListCompactPositions(u64list raw)

## ListCompactIndex
Takes a `u64list` produced by `ListLookupIndex` or batch `FindSorted` and returns the looked-up target indices themselves, skipping miss entries. Useful for directly gathering a target column aligned to the hit subset of the query list.

Output length equals the number of hits; preserves the original order.

    u64list ListCompactIndex(u64list raw)

## ListGather
Element-wise gather from a `values` list using a `u64list` of positions. For each `k`, if `idx[k] < values.len` the output is `values[idx[k]]`, otherwise it is the supplied `default_value`. This is the typical "realign a b-side column to the a-side shape" kernel of a join.

The output length always equals `idx.len`.

    u8list     ListGather(u8list     values, u64list idx, u8     default_value)
    i8list     ListGather(i8list     values, u64list idx, i8     default_value)
    u16list    ListGather(u16list    values, u64list idx, u16    default_value)
    i16list    ListGather(i16list    values, u64list idx, i16    default_value)
    u32list    ListGather(u32list    values, u64list idx, u32    default_value)
    i32list    ListGather(i32list    values, u64list idx, i32    default_value)
    u64list    ListGather(u64list    values, u64list idx, u64    default_value)
    i64list    ListGather(i64list    values, u64list idx, i64    default_value)
    f32list    ListGather(f32list    values, u64list idx, f32    default_value)
    f64list    ListGather(f64list    values, u64list idx, f64    default_value)
    stringlist ListGather(stringlist values, u64list idx, string default_value)

## Bucketize
Classify each element of `values` into a half-open bin defined by an
ascending `boundaries` list. Aligned with NumPy `digitize`, TensorFlow /
PyTorch `bucketize`, PostgreSQL `width_bucket(array)` and Apache Arrow's bin
kernel.

For `boundaries = [b0, b1, ..., b_{n-1}]` the bin layout is

    bucket 0       : (-inf, b0)
    bucket i (1..n-1) : [b_{i-1}, b_i)
    bucket n       : [b_{n-1}, +inf)

i.e. left-closed / right-open. Result has the same length as `values`.

* Out-of-range values land in bucket `0` or bucket `n` (no error).
* Empty `boundaries` collapses to a single `(-inf, +inf)` bucket — every
  value returns `0`.
* For floating-point lists, a `NaN` in `values` is mapped to the top bucket
  `n`. A `NaN` in `boundaries` sorts after every numeric value, including
  positive infinity. For example, with `[0.0, 1.0, NaN]`, `0.5` maps to
  bucket `1`, positive infinity to bucket `2`, and `NaN` to bucket `3`.
* `boundaries` **must** be sorted ascending, with NaNs last, as produced by
  `SortAsc`. The result is unspecified otherwise (no runtime check).

Implementation uses a linear scan for up to 16 boundaries, otherwise
`std::upper_bound`, O(log n) per value.

    u64list Bucketize(u8list  values, u8list  boundaries)
    u64list Bucketize(i8list  values, i8list  boundaries)
    u64list Bucketize(u16list values, u16list boundaries)
    u64list Bucketize(i16list values, i16list boundaries)
    u64list Bucketize(u32list values, u32list boundaries)
    u64list Bucketize(i32list values, i32list boundaries)
    u64list Bucketize(u64list values, u64list boundaries)
    u64list Bucketize(i64list values, i64list boundaries)
    u64list Bucketize(f32list values, f32list boundaries)
    u64list Bucketize(f64list values, f64list boundaries)
