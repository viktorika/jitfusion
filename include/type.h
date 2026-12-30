/*
 * @Author: victorika
 * @Date: 2025-01-14 16:21:53
 * @Last Modified by: victorika
 * @Last Modified time: 2025-01-24 11:01:49
 */
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <iosfwd>
#include <string>
#include <variant>
#include <vector>

namespace jitfusion {

enum class ExecNodeType : uint8_t {
  kEntryArgumentNode = 1,
  kExecContextNode = 2,
  kOutputNode = 3,
  kConstValueNode = 4,
  kConstListValueNode = 5,
  kUnaryOPNode = 6,
  kBinaryOPNode = 7,
  kFunctionNode = 8,
  kNoOPNode = 9,
  kIfNode = 10,
  kSwitchNode = 11,
  kRefNode = 12,
  kIfBlockNode = 13,
};

enum class BinaryOPType : uint8_t {
  kAdd = 1,
  kSub = 2,
  kMul = 3,
  kDiv = 4,
  kMod = 5,

  kLarge = 10,
  kLargeEqual = 11,
  kEqual = 12,
  kLess = 13,
  kLessEqual = 14,
  kNotEqual = 15,

  kAnd = 20,
  kOr = 21,

  kBitwiseAnd = 30,
  kBitwiseOr = 31,
  kBitwiseXor = 32,
  kBitwiseShiftLeft = 33,
  kBitwiseShiftRight = 34,
};

enum class UnaryOPType : uint8_t {
  kPlus = 1,
  kMinus = 2,

  kNot = 22,

  kBitwiseNot = 32,
};

// The kind of a ValueType. Kinds up to kPtr are the builtin types; compiled
// artifacts store them as one byte, so their numbers must not change.
// Composite kinds are created only through the ValueType factories.
enum class TypeKind : uint8_t {
  kUnknown = 0,
  kVoid = 1,
  kU8 = 2,
  kU16 = 3,
  kU32 = 4,
  kU64 = 5,
  kI8 = 6,
  kI16 = 7,
  kI32 = 8,
  kI64 = 9,
  kF32 = 10,
  kF64 = 11,
  kString = 12,
  kU8List = 13,
  kU16List = 14,
  kU32List = 15,
  kU64List = 16,
  kI8List = 17,
  kI16List = 18,
  kI32List = 19,
  kI64List = 20,
  kF32List = 21,
  kF64List = 22,
  kStringList = 23,
  kPtr = 24,

  kList = 128,
  kSet = 129,
  kMap = 130,
  kStruct = 131,
  // A named type for structures that other code defines.
  kOpaque = 132,
};

struct TypeNode;
class TypeInterner;

// A type. Builtin types such as ValueType::kI32 compare, switch, and serve as
// case labels as before. Composite types (list<T>, set<T>, map<K, V>,
// struct<...>, and named opaque types) nest without limit and are interned:
// equal structures always produce equal handles, so comparing and hashing never
// walk the structure.
// Handles are trivially copyable and remain valid for the life of the process.
class ValueType {
 public:
  constexpr ValueType() = default;
  // Builtin kinds only; any other kind yields kUnknown. Use the factories for
  // composite types.
  explicit constexpr ValueType(TypeKind kind) : kind_(IsBuiltinKind(kind) ? kind : TypeKind::kUnknown) {}

  // Implicit so that `switch (type)` with `case ValueType::kI32:` keeps
  // working. Composite types switch as kList, kMap, and so on.
  constexpr operator TypeKind() const { return kind_; }  // NOLINT(google-explicit-constructor)
  [[nodiscard]] constexpr TypeKind GetKind() const { return kind_; }
  [[nodiscard]] constexpr bool IsBuiltin() const { return node_ == nullptr; }

  // Composite type factories. Invalid arguments yield kUnknown: an unknown or
  // void element, field, or parameter type, a struct without fields, or an
  // invalid opaque type name. A list of a builtin number or string is the
  // builtin list type, for example List(kI32) == kI32List.
  static ValueType List(ValueType element);
  static ValueType Set(ValueType element);
  static ValueType Map(ValueType key, ValueType value);
  // Struct fields are unnamed and identified by position, so struct<i64, string>
  // and struct<string, i64> are different types.
  static ValueType Struct(std::vector<ValueType> fields);
  // A type for a structure that other code defines, such as
  // Opaque("bloom_filter") or Opaque("hash_map", {k, v}), spelled bloom_filter
  // and hash_map<k, v>. Its name and parameters make up its identity. The name
  // must be an identifier, and not a builtin type name, list, set, map, or
  // struct, so that distinct types keep distinct spellings.
  static ValueType Opaque(std::string name, std::vector<ValueType> params = {});

  // The element type of a list (builtin lists included) or set; otherwise kUnknown.
  [[nodiscard]] ValueType GetElementType() const;
  // The key and value types of a map; otherwise kUnknown.
  [[nodiscard]] ValueType GetKeyType() const;
  [[nodiscard]] ValueType GetMappedType() const;
  // Struct fields; other types have none. Out-of-range indexes yield kUnknown.
  [[nodiscard]] size_t GetFieldCount() const;
  [[nodiscard]] ValueType GetFieldType(size_t index) const;

  // A structural hash that is the same in every run.
  [[nodiscard]] size_t Hash() const;
  // The canonical spelling, distinct for distinct types, such as "i32list" or
  // "map<string, list<f32list>>". It is part of JIT symbol names. Computed on
  // demand, so it allocates; use it for symbol names and diagnostics.
  [[nodiscard]] std::string ToString() const;

  friend constexpr bool operator==(ValueType lhs, ValueType rhs) {
    return lhs.kind_ == rhs.kind_ && lhs.node_ == rhs.node_;
  }
  friend constexpr bool operator!=(ValueType lhs, ValueType rhs) { return !(lhs == rhs); }
  // Types are unordered. Without these, the implicit conversion would compare kinds.
  friend bool operator<(ValueType lhs, ValueType rhs) = delete;
  friend bool operator<=(ValueType lhs, ValueType rhs) = delete;
  friend bool operator>(ValueType lhs, ValueType rhs) = delete;
  friend bool operator>=(ValueType lhs, ValueType rhs) = delete;

  static const ValueType kUnknown;
  static const ValueType kVoid;
  static const ValueType kU8;
  static const ValueType kU16;
  static const ValueType kU32;
  static const ValueType kU64;
  static const ValueType kI8;
  static const ValueType kI16;
  static const ValueType kI32;
  static const ValueType kI64;
  static const ValueType kF32;
  static const ValueType kF64;
  static const ValueType kString;
  static const ValueType kU8List;
  static const ValueType kU16List;
  static const ValueType kU32List;
  static const ValueType kU64List;
  static const ValueType kI8List;
  static const ValueType kI16List;
  static const ValueType kI32List;
  static const ValueType kI64List;
  static const ValueType kF32List;
  static const ValueType kF64List;
  static const ValueType kStringList;
  static const ValueType kPtr;

 private:
  friend class TypeInterner;

  static constexpr bool IsBuiltinKind(TypeKind kind) {
    return static_cast<uint8_t>(kind) <= static_cast<uint8_t>(TypeKind::kPtr);
  }
  constexpr ValueType(const TypeNode* node, TypeKind kind) : node_(node), kind_(kind) {}

  const TypeNode* node_{nullptr};
  TypeKind kind_{TypeKind::kUnknown};
};

inline constexpr ValueType ValueType::kUnknown{TypeKind::kUnknown};
inline constexpr ValueType ValueType::kVoid{TypeKind::kVoid};
inline constexpr ValueType ValueType::kU8{TypeKind::kU8};
inline constexpr ValueType ValueType::kU16{TypeKind::kU16};
inline constexpr ValueType ValueType::kU32{TypeKind::kU32};
inline constexpr ValueType ValueType::kU64{TypeKind::kU64};
inline constexpr ValueType ValueType::kI8{TypeKind::kI8};
inline constexpr ValueType ValueType::kI16{TypeKind::kI16};
inline constexpr ValueType ValueType::kI32{TypeKind::kI32};
inline constexpr ValueType ValueType::kI64{TypeKind::kI64};
inline constexpr ValueType ValueType::kF32{TypeKind::kF32};
inline constexpr ValueType ValueType::kF64{TypeKind::kF64};
inline constexpr ValueType ValueType::kString{TypeKind::kString};
inline constexpr ValueType ValueType::kU8List{TypeKind::kU8List};
inline constexpr ValueType ValueType::kU16List{TypeKind::kU16List};
inline constexpr ValueType ValueType::kU32List{TypeKind::kU32List};
inline constexpr ValueType ValueType::kU64List{TypeKind::kU64List};
inline constexpr ValueType ValueType::kI8List{TypeKind::kI8List};
inline constexpr ValueType ValueType::kI16List{TypeKind::kI16List};
inline constexpr ValueType ValueType::kI32List{TypeKind::kI32List};
inline constexpr ValueType ValueType::kI64List{TypeKind::kI64List};
inline constexpr ValueType ValueType::kF32List{TypeKind::kF32List};
inline constexpr ValueType ValueType::kF64List{TypeKind::kF64List};
inline constexpr ValueType ValueType::kStringList{TypeKind::kStringList};
inline constexpr ValueType ValueType::kPtr{TypeKind::kPtr};

// Writes the canonical spelling.
std::ostream& operator<<(std::ostream& os, ValueType type);

using ConstantValueType =
    std::variant<int8_t, int16_t, int32_t, int64_t, uint8_t, uint16_t, uint32_t, uint64_t, float, double, std::string>;

using ConstantListValueType =
    std::variant<std::vector<int8_t>, std::vector<int16_t>, std::vector<int32_t>, std::vector<int64_t>,
                 std::vector<uint8_t>, std::vector<uint16_t>, std::vector<uint32_t>, std::vector<uint64_t>,
                 std::vector<float>, std::vector<double>, std::vector<std::string>>;

// String/list lengths are 64-bit. All callbacks must use this ABI.
struct StringStruct {
  using CElementType = char;
  static constexpr ValueType kElementType = ValueType::kI8;
  static constexpr uint32_t kElementSize = sizeof(char);
  char* data;
  uint64_t len;
};

struct U8ListStruct {
  using CElementType = uint8_t;
  static constexpr ValueType kElementType = ValueType::kU8;
  static constexpr uint32_t kElementSize = sizeof(uint8_t);
  uint8_t* data;
  uint64_t len;
};

struct U16ListStruct {
  using CElementType = uint16_t;
  static constexpr ValueType kElementType = ValueType::kU16;
  static constexpr uint32_t kElementSize = sizeof(uint16_t);
  uint16_t* data;
  uint64_t len;
};

struct U32ListStruct {
  using CElementType = uint32_t;
  static constexpr ValueType kElementType = ValueType::kU32;
  static constexpr uint32_t kElementSize = sizeof(uint32_t);
  uint32_t* data;
  uint64_t len;
};

struct U64ListStruct {
  using CElementType = uint64_t;
  static constexpr ValueType kElementType = ValueType::kU64;
  static constexpr uint32_t kElementSize = sizeof(uint64_t);
  uint64_t* data;
  uint64_t len;
};

struct I8ListStruct {
  using CElementType = int8_t;
  static constexpr ValueType kElementType = ValueType::kI8;
  static constexpr uint32_t kElementSize = sizeof(int8_t);
  int8_t* data;
  uint64_t len;
};

struct I16ListStruct {
  using CElementType = int16_t;
  static constexpr ValueType kElementType = ValueType::kI16;
  static constexpr uint32_t kElementSize = sizeof(int16_t);
  int16_t* data;
  uint64_t len;
};

struct I32ListStruct {
  using CElementType = int32_t;
  static constexpr ValueType kElementType = ValueType::kI32;
  static constexpr uint32_t kElementSize = sizeof(int32_t);
  int32_t* data;
  uint64_t len;
};

struct I64ListStruct {
  using CElementType = int64_t;
  static constexpr ValueType kElementType = ValueType::kI64;
  static constexpr uint32_t kElementSize = sizeof(int64_t);
  int64_t* data;
  uint64_t len;
};

struct F32ListStruct {
  using CElementType = float;
  static constexpr ValueType kElementType = ValueType::kF32;
  static constexpr uint32_t kElementSize = sizeof(float);
  float* data;
  uint64_t len;
};

struct F64ListStruct {
  using CElementType = double;
  static constexpr ValueType kElementType = ValueType::kF64;
  static constexpr uint32_t kElementSize = sizeof(double);
  double* data;
  uint64_t len;
};

struct StringListStruct {
  using CElementType = StringStruct;
  static constexpr ValueType kElementType = ValueType::kStringList;
  static constexpr uint32_t kElementSize = sizeof(StringStruct);
  StringStruct* data;
  uint64_t len;
};

// The C form of a list that is not a builtin list, such as list<i32list>,
// passed and returned by value like the builtin lists. Lists of numbers and
// strings are always builtin lists, so `data` points to `len` elements that are
// each a builtin list structure such as I32ListStruct, a ListStruct, or a
// pointer.
//
// Sets, maps, structs, and opaque types have no fixed layout. Their values are
// plain pointers (void* in C) to whatever the functions that create and read
// them define. Allocate them with ExecContext::arena.Create<T>(), which also
// runs ~T() when the execution ends.
struct ListStruct {
  void* data;
  uint64_t len;
};

using RetType = std::variant<uint8_t, uint16_t, uint32_t, uint64_t, int8_t, int16_t, int32_t, int64_t, float, double,
                             std::vector<uint8_t>, std::vector<uint16_t>, std::vector<uint32_t>, std::vector<uint64_t>,
                             std::vector<int8_t>, std::vector<int16_t>, std::vector<int32_t>, std::vector<int64_t>,
                             std::vector<float>, std::vector<double>, std::vector<std::string>, std::string>;

class TypeHelper {
 public:
  static std::string UnaryOPTypeToString(UnaryOPType type);
  static std::string BinaryOPTypeToString(BinaryOPType type);
  static std::string TypeToString(ValueType type);

  static bool IsNumericType(ValueType type);
  static bool IsIntegerType(ValueType type);
  static bool IsSignedType(ValueType type);
  static bool IsFloatType(ValueType type);
  static bool IsComplexType(ValueType type);
  static bool IsListType(ValueType type);

  static bool IsRelationalBinaryOPType(BinaryOPType type);
  static bool IsLogicalBinaryOPType(BinaryOPType type);

  static ValueType GetIntegerPromotedType(ValueType type);
  static ValueType GetPromotedType(ValueType lhs, ValueType rhs);
  static int GetBitWidthFromType(ValueType type);

  static uint32_t GetElementSize(ValueType type);
  static ValueType GetElementType(ValueType type);
};

}  // namespace jitfusion

namespace std {
template <>
struct hash<jitfusion::ValueType> {
  size_t operator()(jitfusion::ValueType type) const { return type.Hash(); }
};
}  // namespace std
