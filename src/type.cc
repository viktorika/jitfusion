/*
 * @Author: victorika
 * @Date: 2025-01-16 16:59:03
 * @Last Modified by: victorika
 * @Last Modified time: 2025-01-23 16:58:33
 */
#include "type.h"
#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <mutex>
#include <ostream>
#include <string>
#include <string_view>
#include <unordered_set>
#include <utility>
#include <vector>
#include "hash_combine.h"

namespace jitfusion {

// An interned composite type. Immutable once published and never freed.
struct TypeNode {
  TypeKind kind;
  size_t hash;
  // The element, key and value, field, or parameter types.
  std::vector<ValueType> args;
  // The name of an opaque type; empty for other types.
  std::string name;
};

namespace {

constexpr size_t kBuiltinTypeCount = static_cast<size_t>(TypeKind::kPtr) + 1;

// The names of the builtin types, indexed by kind.
constexpr std::array<std::string_view, kBuiltinTypeCount> kBuiltinTypeNames = {
    "unknown", "void",    "u8",      "u16",     "u32",     "u64",        "i8",      "i16",     "i32",
    "i64",     "f32",     "f64",     "string",  "u8list",  "u16list",    "u32list", "u64list", "i8list",
    "i16list", "i32list", "i64list", "f32list", "f64list", "stringlist", "ptr"};

// The keywords that start list<T>, set<T>, map<K, V>, and struct<...>.
constexpr std::array<std::pair<TypeKind, std::string_view>, 4> kCompositeKeywords = {{
    {TypeKind::kList, "list"},
    {TypeKind::kSet, "set"},
    {TypeKind::kMap, "map"},
    {TypeKind::kStruct, "struct"},
}};

// The spelling of a builtin type or the keyword of a composite kind. Empty for
// opaque types, which have their own names.
std::string_view KindName(TypeKind kind) {
  const auto index = static_cast<size_t>(kind);
  if (index < kBuiltinTypeNames.size()) {
    return kBuiltinTypeNames[index];
  }
  for (const auto& [composite_kind, keyword] : kCompositeKeywords) {
    if (composite_kind == kind) {
      return keyword;
    }
  }
  return {};
}

// The builtin list kind with the given element, or kUnknown.
TypeKind BuiltinListKind(ValueType element) {
  switch (element.GetKind()) {
    case TypeKind::kU8:
      return TypeKind::kU8List;
    case TypeKind::kU16:
      return TypeKind::kU16List;
    case TypeKind::kU32:
      return TypeKind::kU32List;
    case TypeKind::kU64:
      return TypeKind::kU64List;
    case TypeKind::kI8:
      return TypeKind::kI8List;
    case TypeKind::kI16:
      return TypeKind::kI16List;
    case TypeKind::kI32:
      return TypeKind::kI32List;
    case TypeKind::kI64:
      return TypeKind::kI64List;
    case TypeKind::kF32:
      return TypeKind::kF32List;
    case TypeKind::kF64:
      return TypeKind::kF64List;
    case TypeKind::kString:
      return TypeKind::kStringList;
    default:
      return TypeKind::kUnknown;
  }
}

// The element kind of a builtin list kind, or kUnknown.
TypeKind BuiltinListElementKind(TypeKind kind) {
  switch (kind) {
    case TypeKind::kU8List:
      return TypeKind::kU8;
    case TypeKind::kU16List:
      return TypeKind::kU16;
    case TypeKind::kU32List:
      return TypeKind::kU32;
    case TypeKind::kU64List:
      return TypeKind::kU64;
    case TypeKind::kI8List:
      return TypeKind::kI8;
    case TypeKind::kI16List:
      return TypeKind::kI16;
    case TypeKind::kI32List:
      return TypeKind::kI32;
    case TypeKind::kI64List:
      return TypeKind::kI64;
    case TypeKind::kF32List:
      return TypeKind::kF32;
    case TypeKind::kF64List:
      return TypeKind::kF64;
    case TypeKind::kStringList:
      return TypeKind::kString;
    default:
      return TypeKind::kUnknown;
  }
}

bool IsValidArgumentType(ValueType type) { return type != ValueType::kUnknown && type != ValueType::kVoid; }

// Whether `name` can name an opaque type: an identifier that no other type is
// spelled as, so that ToString() stays distinct for distinct types.
bool IsOpaqueTypeName(std::string_view name) {
  const auto is_digit = [](char c) { return c >= '0' && c <= '9'; };
  const auto is_letter = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; };
  if (name.empty() || !is_letter(name[0]) ||
      !std::all_of(name.begin(), name.end(), [&](char c) { return is_letter(c) || is_digit(c); })) {
    return false;
  }
  return std::find(kBuiltinTypeNames.begin(), kBuiltinTypeNames.end(), name) == kBuiltinTypeNames.end() &&
         std::none_of(kCompositeKeywords.begin(), kCompositeKeywords.end(),
                      [&](const auto& entry) { return entry.second == name; });
}

}  // namespace

// Owns all composite types. Lookups and insertions take a lock; reading a
// published node does not. Nodes live in the set for the life of the process,
// so their addresses are stable handles.
class TypeInterner {
 public:
  static ValueType Intern(TypeKind kind, std::vector<ValueType> args, std::string name = {}) {
    return Instance().InternImpl(kind, std::move(args), std::move(name));
  }

  static const TypeNode* NodeOf(ValueType type) { return type.node_; }

 private:
  struct NodeHash {
    size_t operator()(const TypeNode& node) const { return node.hash; }
  };
  struct NodeEqual {
    bool operator()(const TypeNode& lhs, const TypeNode& rhs) const {
      return lhs.kind == rhs.kind && lhs.name == rhs.name && lhs.args == rhs.args;
    }
  };

  static TypeInterner& Instance() {
    // Never destroyed, so handles stay valid during static destruction.
    static auto* interner = new TypeInterner();
    return *interner;
  }

  ValueType InternImpl(TypeKind kind, std::vector<ValueType> args, std::string name) {
    const size_t seed = HashCombine(static_cast<size_t>(kind), name);
    TypeNode probe{kind, seed, std::move(args), std::move(name)};
    for (const ValueType arg : probe.args) {
      probe.hash = HashCombine(probe.hash, arg);
    }
    const std::lock_guard<std::mutex> lock(mutex_);
    // insert() checks for an existing node before building one; libstdc++'s
    // emplace() may allocate and destroy a node even when the type is already
    // interned. Unordered set insertions and rehashes keep element pointers
    // valid, and nodes are never erased.
    const TypeNode& node = *index_.insert(std::move(probe)).first;
    return {&node, kind};
  }

  std::mutex mutex_;
  std::unordered_set<TypeNode, NodeHash, NodeEqual> index_;
};

ValueType ValueType::List(ValueType element) {
  if (!IsValidArgumentType(element)) {
    return kUnknown;
  }
  const TypeKind builtin = BuiltinListKind(element);
  if (builtin != TypeKind::kUnknown) {
    return ValueType(builtin);
  }
  return TypeInterner::Intern(TypeKind::kList, {element});
}

ValueType ValueType::Set(ValueType element) {
  if (!IsValidArgumentType(element)) {
    return kUnknown;
  }
  return TypeInterner::Intern(TypeKind::kSet, {element});
}

ValueType ValueType::Map(ValueType key, ValueType value) {
  if (!IsValidArgumentType(key) || !IsValidArgumentType(value)) {
    return kUnknown;
  }
  return TypeInterner::Intern(TypeKind::kMap, {key, value});
}

ValueType ValueType::Struct(std::vector<ValueType> fields) {
  if (fields.empty() || !std::all_of(fields.begin(), fields.end(), IsValidArgumentType)) {
    return kUnknown;
  }
  return TypeInterner::Intern(TypeKind::kStruct, std::move(fields));
}

ValueType ValueType::Opaque(std::string name, std::vector<ValueType> params) {
  if (!IsOpaqueTypeName(name) || !std::all_of(params.begin(), params.end(), IsValidArgumentType)) {
    return kUnknown;
  }
  return TypeInterner::Intern(TypeKind::kOpaque, std::move(params), std::move(name));
}

ValueType ValueType::GetElementType() const {
  if (kind_ == TypeKind::kList || kind_ == TypeKind::kSet) {
    return node_->args[0];
  }
  return ValueType(BuiltinListElementKind(kind_));
}

ValueType ValueType::GetKeyType() const { return kind_ == TypeKind::kMap ? node_->args[0] : kUnknown; }

ValueType ValueType::GetMappedType() const { return kind_ == TypeKind::kMap ? node_->args[1] : kUnknown; }

size_t ValueType::GetFieldCount() const { return kind_ == TypeKind::kStruct ? node_->args.size() : 0; }

ValueType ValueType::GetFieldType(size_t index) const {
  return index < GetFieldCount() ? node_->args[index] : kUnknown;
}

size_t ValueType::Hash() const { return node_ == nullptr ? static_cast<size_t>(kind_) : node_->hash; }

std::ostream& operator<<(std::ostream& os, ValueType type) { return os << type.ToString(); }

namespace {

// Appends the canonical spelling, such as "map<string, list<f32>>", to `name`.
// Interning is bottom-up, so a node's arguments are complete types and the
// walk always terminates.
void AppendTypeName(std::string* name, ValueType type) {
  if (type.IsBuiltin()) {
    name->append(KindName(type.GetKind()));
    return;
  }
  const TypeNode& node = *TypeInterner::NodeOf(type);
  name->append(node.kind == TypeKind::kOpaque ? std::string_view(node.name) : KindName(node.kind));
  // Only an opaque type can have no arguments.
  if (node.args.empty()) {
    return;
  }
  name->append("<");
  for (size_t i = 0; i < node.args.size(); ++i) {
    name->append(i == 0 ? "" : ", ");
    AppendTypeName(name, node.args[i]);
  }
  name->append(">");
}

}  // namespace

std::string ValueType::ToString() const {
  std::string name;
  AppendTypeName(&name, *this);
  return name;
}

std::string TypeHelper::UnaryOPTypeToString(UnaryOPType type) {
  switch (type) {
    case UnaryOPType::kPlus:
      return "+";
    case UnaryOPType::kMinus:
      return "-";
    case UnaryOPType::kNot:
      return "!";
    case UnaryOPType::kBitwiseNot:
      return "~";
  }
  return "unknown";
}

std::string TypeHelper::BinaryOPTypeToString(BinaryOPType type) {
  switch (type) {
    case BinaryOPType::kAdd:
      return "+";
    case BinaryOPType::kSub:
      return "-";
    case BinaryOPType::kMul:
      return "*";
    case BinaryOPType::kDiv:
      return "/";
    case BinaryOPType::kMod:
      return "%";
    case BinaryOPType::kLarge:
      return ">";
    case BinaryOPType::kLargeEqual:
      return ">=";
    case BinaryOPType::kEqual:
      return "==";
    case BinaryOPType::kLess:
      return "<";
    case BinaryOPType::kLessEqual:
      return "<=";
    case BinaryOPType::kNotEqual:
      return "!=";
    case BinaryOPType::kAnd:
      return "&&";
    case BinaryOPType::kOr:
      return "||";
    case BinaryOPType::kBitwiseAnd:
      return "&";
    case BinaryOPType::kBitwiseOr:
      return "|";
    case BinaryOPType::kBitwiseXor:
      return "^";
    case BinaryOPType::kBitwiseShiftLeft:
      return "<<";
    case BinaryOPType::kBitwiseShiftRight:
      return ">>";
  }
  return "unknown";
}

std::string TypeHelper::TypeToString(ValueType type) { return type.ToString(); }

bool TypeHelper::IsNumericType(ValueType type) {
  switch (type) {
    case ValueType::kF32:
    case ValueType::kF64:
    case ValueType::kI8:
    case ValueType::kI16:
    case ValueType::kI32:
    case ValueType::kI64:
    case ValueType::kU8:
    case ValueType::kU16:
    case ValueType::kU32:
    case ValueType::kU64:
      return true;
    default:
      return false;
  }
  return false;
}

bool TypeHelper::IsIntegerType(ValueType type) {
  switch (type) {
    case ValueType::kI8:
    case ValueType::kI16:
    case ValueType::kI32:
    case ValueType::kI64:
    case ValueType::kU8:
    case ValueType::kU16:
    case ValueType::kU32:
    case ValueType::kU64:
      return true;
    default:
      return false;
  }
  return false;
}

ValueType TypeHelper::GetIntegerPromotedType(ValueType type) {
  switch (type) {
    case ValueType::kI8:
    case ValueType::kU8:
    case ValueType::kI16:
    case ValueType::kU16:
      return ValueType::kI32;
    default:
      return type;
  }
}

ValueType TypeHelper::GetPromotedType(ValueType lhs, ValueType rhs) {
  if (IsIntegerType(lhs) && IsIntegerType(rhs)) {
    lhs = GetIntegerPromotedType(lhs);
    rhs = GetIntegerPromotedType(rhs);
  }
  static constexpr auto kWeightTable = []() {
    std::array<int8_t, 256> table{};
    for (auto& v : table) {
      v = -1;
    }
    table[static_cast<size_t>(TypeKind::kI8)] = 0;
    table[static_cast<size_t>(TypeKind::kU8)] = 1;
    table[static_cast<size_t>(TypeKind::kI16)] = 2;
    table[static_cast<size_t>(TypeKind::kU16)] = 3;
    table[static_cast<size_t>(TypeKind::kI32)] = 4;
    table[static_cast<size_t>(TypeKind::kU32)] = 5;
    table[static_cast<size_t>(TypeKind::kI64)] = 6;
    table[static_cast<size_t>(TypeKind::kU64)] = 7;
    table[static_cast<size_t>(TypeKind::kF32)] = 8;
    table[static_cast<size_t>(TypeKind::kF64)] = 9;
    table[static_cast<size_t>(TypeKind::kString)] = 10;
    table[static_cast<size_t>(TypeKind::kI8List)] = 11;
    table[static_cast<size_t>(TypeKind::kU8List)] = 12;
    table[static_cast<size_t>(TypeKind::kI16List)] = 13;
    table[static_cast<size_t>(TypeKind::kU16List)] = 14;
    table[static_cast<size_t>(TypeKind::kI32List)] = 15;
    table[static_cast<size_t>(TypeKind::kU32List)] = 16;
    table[static_cast<size_t>(TypeKind::kI64List)] = 17;
    table[static_cast<size_t>(TypeKind::kU64List)] = 18;
    table[static_cast<size_t>(TypeKind::kF32List)] = 19;
    table[static_cast<size_t>(TypeKind::kF64List)] = 20;
    table[static_cast<size_t>(TypeKind::kStringList)] = 21;
    return table;
  }();
  const int8_t left_weight = kWeightTable[static_cast<uint8_t>(lhs.GetKind())];
  const int8_t right_weight = kWeightTable[static_cast<uint8_t>(rhs.GetKind())];
  return left_weight > right_weight ? lhs : rhs;
}

bool TypeHelper::IsRelationalBinaryOPType(BinaryOPType type) {
  switch (type) {
    case BinaryOPType::kLarge:
    case BinaryOPType::kLargeEqual:
    case BinaryOPType::kEqual:
    case BinaryOPType::kLess:
    case BinaryOPType::kLessEqual:
    case BinaryOPType::kNotEqual:
      return true;
      break;
    default:
      return false;
  }
  return false;
}

bool TypeHelper::IsLogicalBinaryOPType(BinaryOPType type) {
  switch (type) {
    case BinaryOPType::kAnd:
    case BinaryOPType::kOr:
      return true;
      break;
    default:
      return false;
  }
  return false;
}

int TypeHelper::GetBitWidthFromType(ValueType type) {
  switch (type) {
    case ValueType::kI8:
      return 8;
    case ValueType::kI16:
      return 16;
    case ValueType::kI32:
      return 32;
    case ValueType::kI64:
      return 64;
    case ValueType::kU8:
      return 8;
    case ValueType::kU16:
      return 16;
    case ValueType::kU32:
      return 32;
    case ValueType::kU64:
      return 64;
    case ValueType::kF32:
      return 32;
    case ValueType::kF64:
      return 64;
    default:
      return -1;
  }
  return -1;
}

uint32_t TypeHelper::GetElementSize(ValueType type) {
  switch (type) {
    case ValueType::kI8List:
      return I8ListStruct::kElementSize;
    case ValueType::kI16List:
      return I16ListStruct::kElementSize;
    case ValueType::kI32List:
      return I32ListStruct::kElementSize;
    case ValueType::kI64List:
      return I64ListStruct::kElementSize;
    case ValueType::kU8List:
      return U8ListStruct::kElementSize;
    case ValueType::kU16List:
      return U16ListStruct::kElementSize;
    case ValueType::kU32List:
      return U32ListStruct::kElementSize;
    case ValueType::kU64List:
      return U64ListStruct::kElementSize;
    case ValueType::kF32List:
      return F32ListStruct::kElementSize;
    case ValueType::kF64List:
      return F64ListStruct::kElementSize;
    case ValueType::kString:
      return StringStruct::kElementSize;
    case ValueType::kStringList:
      return StringListStruct::kElementSize;
    default:
      return -1;
  }
}

ValueType TypeHelper::GetElementType(ValueType type) {
  switch (type) {
    case ValueType::kI8List:
      return I8ListStruct::kElementType;
    case ValueType::kI16List:
      return I16ListStruct::kElementType;
    case ValueType::kI32List:
      return I32ListStruct::kElementType;
    case ValueType::kI64List:
      return I64ListStruct::kElementType;
    case ValueType::kU8List:
      return U8ListStruct::kElementType;
    case ValueType::kU16List:
      return U16ListStruct::kElementType;
    case ValueType::kU32List:
      return U32ListStruct::kElementType;
    case ValueType::kU64List:
      return U64ListStruct::kElementType;
    case ValueType::kF32List:
      return F32ListStruct::kElementType;
    case ValueType::kF64List:
      return F64ListStruct::kElementType;
    case ValueType::kString:
      return StringStruct::kElementType;
    case ValueType::kStringList:
      return StringListStruct::kElementType;
    default:
      return ValueType::kUnknown;
  }
}

bool TypeHelper::IsSignedType(ValueType type) {
  switch (type) {
    case ValueType::kI8:
    case ValueType::kI16:
    case ValueType::kI32:
    case ValueType::kI64:
    case ValueType::kF32:
    case ValueType::kF64:
      return true;
    default:
      return false;
  }
  return false;
}

bool TypeHelper::IsFloatType(ValueType type) {
  switch (type) {
    case ValueType::kF32:
    case ValueType::kF64:
      return true;
    default:
      return false;
  }
}

bool TypeHelper::IsComplexType(ValueType type) {
  switch (type) {
    case ValueType::kString:
    case ValueType::kU8List:
    case ValueType::kU16List:
    case ValueType::kU32List:
    case ValueType::kU64List:
    case ValueType::kI8List:
    case ValueType::kI16List:
    case ValueType::kI32List:
    case ValueType::kI64List:
    case ValueType::kF32List:
    case ValueType::kF64List:
    case ValueType::kStringList:
      return true;
    default:
      return false;
  }
  return false;
}

bool TypeHelper::IsListType(ValueType type) {
  switch (type) {
    case ValueType::kU8List:
    case ValueType::kU16List:
    case ValueType::kU32List:
    case ValueType::kU64List:
    case ValueType::kI8List:
    case ValueType::kI16List:
    case ValueType::kI32List:
    case ValueType::kI64List:
    case ValueType::kF32List:
    case ValueType::kF64List:
    case ValueType::kStringList:
      return true;
    default:
      return false;
  }
}

}  // namespace jitfusion
