/*
 * @Author: victorika
 * @Date: 2026-12-28 10:00:00
 * @Last Modified by: victorika
 * @Last Modified time: 2026-12-29 10:00:00
 */
#include <cstdint>
#include <memory>
#include <numeric>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "exec_engine.h"
#include "exec_node.h"
#include "exec_options.h"
#include "function_registry.h"
#include "gtest/gtest.h"
#include "ir_codegen_context.h"
#include "llvm/IR/BasicBlock.h"
#include "llvm/IR/Constants.h"
#include "llvm/IR/IRBuilder.h"
#include "llvm/IR/Instructions.h"
#include "status.h"
#include "type.h"

namespace jitfusion {
namespace {

// First(list<i32list>, i32list) -> i32list: the first element, or the fallback
// for an empty list.
llvm::Value* EmitFirst(const FunctionSignature& /*sign*/, const std::vector<llvm::Type*>& /*arg_types*/,
                       const std::vector<llvm::Value*>& args, IRCodeGenContext& ctx) {
  auto& builder = ctx.builder;
  llvm::Type* element_type = args[1]->getType();
  llvm::Value* data = builder.CreateExtractValue(args[0], 0);
  llvm::Value* non_empty = builder.CreateICmpNE(builder.CreateExtractValue(args[0], 1), builder.getInt64(0));
  llvm::BasicBlock* entry = builder.GetInsertBlock();
  auto* load = llvm::BasicBlock::Create(ctx.context, "first.load", entry->getParent());
  auto* done = llvm::BasicBlock::Create(ctx.context, "first.done", entry->getParent());
  builder.CreateCondBr(non_empty, load, done);
  builder.SetInsertPoint(load);
  llvm::Value* first = builder.CreateLoad(element_type, data);
  builder.CreateBr(done);
  builder.SetInsertPoint(done);
  auto* phi = builder.CreatePHI(element_type, 2);
  phi->addIncoming(first, load);
  phi->addIncoming(args[1], entry);
  return phi;
}

// Nest(x): a one-element list holding the list x, such as Nest(i32list) -> list<i32list>.
llvm::Value* EmitNest(const FunctionSignature& /*sign*/, const std::vector<llvm::Type*>& arg_types,
                      const std::vector<llvm::Value*>& args, IRCodeGenContext& ctx) {
  llvm::IRBuilder<> entry_builder(ctx.context);
  entry_builder.SetInsertPointPastAllocas(ctx.entry_function);
  auto* slot = entry_builder.CreateAlloca(arg_types[0], nullptr, "nest.slot");
  ctx.builder.CreateStore(args[0], slot);
  llvm::Value* nested = llvm::PoisonValue::get(ctx.complex_type.list_type);
  nested = ctx.builder.CreateInsertValue(nested, slot, 0);
  return ctx.builder.CreateInsertValue(nested, ctx.builder.getInt64(1), 1);
}

// Size(x) -> u64: the length of the list x.
llvm::Value* EmitSize(const FunctionSignature& /*sign*/, const std::vector<llvm::Type*>& /*arg_types*/,
                      const std::vector<llvm::Value*>& args, IRCodeGenContext& ctx) {
  return ctx.builder.CreateExtractValue(args[0], 1);
}

// C functions over list<i32list>: OuterLen and FirstOfFirst read one, and Wrap
// builds a one-element list in the execution arena.
uint64_t OuterLen(ListStruct lists) { return lists.len; }

int32_t FirstOfFirst(ListStruct lists) { return static_cast<const I32ListStruct*>(lists.data)[0].data[0]; }

ListStruct Wrap(I32ListStruct list, void* exec_ctx) {
  return {static_cast<ExecContext*>(exec_ctx)->arena.Create<I32ListStruct>(list), 1};
}

// C functions over struct<i64, f64>, which they see as a pointer to Pair.
struct Pair {
  int64_t first;
  double second;
};

void* MakePair(int64_t first, double second, void* exec_ctx) {
  return static_cast<ExecContext*>(exec_ctx)->arena.Create<Pair>(Pair{first, second});
}

double PairSecond(const void* pair) { return static_cast<const Pair*>(pair)->second; }

// C functions over map<string, i64>, which they see as a pointer to a std::unordered_map.
using StringToI64 = std::unordered_map<std::string, int64_t>;

void* MakeMap(StringListStruct keys, I64ListStruct values, void* exec_ctx) {
  auto* map = static_cast<ExecContext*>(exec_ctx)->arena.Create<StringToI64>();
  for (uint64_t i = 0; i < keys.len && i < values.len; ++i) {
    (*map)[std::string(keys.data[i].data, keys.data[i].len)] = values.data[i];
  }
  return map;
}

int64_t MapGet(const void* map, StringStruct key) {
  const auto& entries = *static_cast<const StringToI64*>(map);
  const auto iter = entries.find(std::string(key.data, key.len));
  return iter == entries.end() ? -1 : iter->second;
}

// C functions over the opaque bag<i64>, a std::vector<int64_t> behind a pointer.
void* MakeBag(I64ListStruct values, void* exec_ctx) {
  return static_cast<ExecContext*>(exec_ctx)->arena.Create<std::vector<int64_t>>(values.data, values.data + values.len);
}

int64_t BagSum(const void* bag) {
  const auto& values = *static_cast<const std::vector<int64_t>*>(bag);
  return std::accumulate(values.begin(), values.end(), int64_t{0});
}

template <typename... Args>
std::unique_ptr<ExecNode> Call(const std::string& name, Args... args) {
  std::vector<std::unique_ptr<ExecNode>> list;
  (list.emplace_back(std::move(args)), ...);
  return std::make_unique<FunctionNode>(name, std::move(list));
}

std::unique_ptr<ExecNode> List(ConstantListValueType values) {
  return std::make_unique<ConstantListValueNode>(std::move(values));
}

std::unique_ptr<ExecNode> Value(ConstantValueType value) {
  return std::make_unique<ConstantValueNode>(std::move(value));
}

void ExpectError(const Status& status, const std::string& message) {
  ASSERT_FALSE(status.ok());
  EXPECT_NE(status.ToString().find(message), std::string::npos) << status.ToString();
}

class CompositeFunctionTest : public ::testing::Test {
 public:
  void SetUp() override {
    ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry_).ok());
    // One codegen callback can serve several signatures.
    const auto i64_lists = ValueType::List(ValueType::kI64List);
    ASSERT_TRUE(registry_->RegisterLLVMIntrinicFunc({"Nest", {ValueType::kI32List}, lists_}, EmitNest).ok());
    ASSERT_TRUE(registry_->RegisterLLVMIntrinicFunc({"Nest", {ValueType::kI64List}, i64_lists}, EmitNest).ok());
    ASSERT_TRUE(registry_->RegisterLLVMIntrinicFunc({"Nest", {lists_}, ValueType::List(lists_)}, EmitNest).ok());
    ASSERT_TRUE(
        registry_->RegisterLLVMIntrinicFunc({"First", {lists_, ValueType::kI32List}, ValueType::kI32List}, EmitFirst)
            .ok());
    ASSERT_TRUE(registry_->RegisterLLVMIntrinicFunc({"Size", {lists_}, ValueType::kU64}, EmitSize).ok());
    ASSERT_TRUE(
        registry_->RegisterLLVMIntrinicFunc({"Size", {ValueType::List(lists_)}, ValueType::kU64}, EmitSize).ok());
  }

  Status Run(const std::unique_ptr<ExecNode>& node, RetType* result) const {
    ExecEngine engine;
    JF_RETURN_NOT_OK(engine.Compile(node, registry_));
    return engine.Execute(nullptr, result);
  }

  Status Compile(const std::unique_ptr<ExecNode>& node) const {
    ExecEngine engine;
    return engine.Compile(node, registry_);
  }

  // list<i32list>, which C functions receive as a ListStruct of I32ListStruct elements.
  const ValueType lists_ = ValueType::List(ValueType::kI32List);
  std::unique_ptr<FunctionRegistry> registry_;
};

TEST_F(CompositeFunctionTest, NestedListsFlowBetweenCalls) {
  auto nest = Call("Nest", List(std::vector<int32_t>{1, 2, 3}));
  const ExecNode* nest_node = nest.get();
  auto node = Call("First", std::move(nest), List(std::vector<int32_t>{9}));
  RetType result;
  const auto status = Run(node, &result);
  ASSERT_TRUE(status.ok()) << status.ToString();
  EXPECT_EQ(std::get<std::vector<int32_t>>(result), (std::vector<int32_t>{1, 2, 3}));
  EXPECT_EQ(nest_node->GetReturnType(), lists_);
  EXPECT_EQ(node->GetReturnType(), ValueType::kI32List);

  // The elements of list<list<i32list>> are themselves ListStructs.
  ASSERT_TRUE(Run(Call("Size", Call("Nest", Call("Nest", List(std::vector<int32_t>{1, 2})))), &result).ok());
  EXPECT_EQ(std::get<uint64_t>(result), 1U);
}

TEST_F(CompositeFunctionTest, CompositeParametersMatchExactly) {
  RetType result;
  ASSERT_TRUE(Run(Call("Size", Call("Nest", List(std::vector<int32_t>{1}))), &result).ok());
  EXPECT_EQ(std::get<uint64_t>(result), 1U);
  ExpectError(Compile(Call("Size", Call("Nest", List(std::vector<int64_t>{1})))),
              "function Size(list<i64list>) not found");
}

TEST_F(CompositeFunctionTest, CFunctionsUseCompositeTypes) {
  const auto pair = ValueType::Struct({ValueType::kI64, ValueType::kF64});
  ASSERT_TRUE(
      registry_->RegisterReadOnlyCFunc({"OuterLen", {lists_}, ValueType::kU64}, reinterpret_cast<void*>(OuterLen))
          .ok());
  ASSERT_TRUE(
      registry_
          ->RegisterReadOnlyCFunc({"FirstOfFirst", {lists_}, ValueType::kI32}, reinterpret_cast<void*>(FirstOfFirst))
          .ok());
  ASSERT_TRUE(
      registry_
          ->RegisterReadOnlyCFuncWithExecCtx({"Wrap", {ValueType::kI32List}, lists_}, reinterpret_cast<void*>(Wrap))
          .ok());
  ASSERT_TRUE(registry_
                  ->RegisterReadOnlyCFuncWithExecCtx({"MakePair", {ValueType::kI64, ValueType::kF64}, pair},
                                                     reinterpret_cast<void*>(MakePair))
                  .ok());
  ASSERT_TRUE(
      registry_->RegisterReadOnlyCFunc({"PairSecond", {pair}, ValueType::kF64}, reinterpret_cast<void*>(PairSecond))
          .ok());

  // C functions read what an intrinsic builds, and the other way around.
  RetType result;
  ASSERT_TRUE(Run(Call("FirstOfFirst", Call("Nest", List(std::vector<int32_t>{4, 5}))), &result).ok());
  EXPECT_EQ(std::get<int32_t>(result), 4);
  ASSERT_TRUE(
      Run(Call("First", Call("Wrap", List(std::vector<int32_t>{1, 2})), List(std::vector<int32_t>{})), &result).ok());
  EXPECT_EQ(std::get<std::vector<int32_t>>(result), (std::vector<int32_t>{1, 2}));
  ASSERT_TRUE(Run(Call("PairSecond", Call("MakePair", Value(int64_t{1}), Value(2.5))), &result).ok());
  EXPECT_EQ(std::get<double>(result), 2.5);

  // Saved artifacts bind the C symbols by signature, composite types included.
  ExecEngineOption option;
  option.enable_save_compiled = true;
  ExecEngine source(option);
  ASSERT_TRUE(source.Compile(Call("OuterLen", Call("Wrap", List(std::vector<int32_t>{3}))), registry_).ok());
  std::string blob;
  ASSERT_TRUE(source.SaveCompiled(&blob).ok());
  ExecEngine loaded;
  ASSERT_TRUE(loaded.LoadCompiled(blob, registry_).ok());
  ASSERT_TRUE(loaded.Execute(nullptr, &result).ok());
  EXPECT_EQ(std::get<uint64_t>(result), 1U);
}

TEST_F(CompositeFunctionTest, PointerTypesHoldStructuresDefinedInC) {
  const auto map = ValueType::Map(ValueType::kString, ValueType::kI64);
  const auto bag = ValueType::Opaque("bag", {ValueType::kI64});
  ASSERT_TRUE(registry_
                  ->RegisterReadOnlyCFuncWithExecCtx({"MakeMap", {ValueType::kStringList, ValueType::kI64List}, map},
                                                     reinterpret_cast<void*>(MakeMap))
                  .ok());
  ASSERT_TRUE(registry_
                  ->RegisterReadOnlyCFunc({"MapGet", {map, ValueType::kString}, ValueType::kI64},
                                          reinterpret_cast<void*>(MapGet))
                  .ok());
  ASSERT_TRUE(
      registry_
          ->RegisterReadOnlyCFuncWithExecCtx({"MakeBag", {ValueType::kI64List}, bag}, reinterpret_cast<void*>(MakeBag))
          .ok());
  ASSERT_TRUE(
      registry_->RegisterReadOnlyCFunc({"BagSum", {bag}, ValueType::kI64}, reinterpret_cast<void*>(BagSum)).ok());

  const auto make_map = [] {
    return Call("MakeMap", List(std::vector<std::string>{"a", "b"}), List(std::vector<int64_t>{1, 2}));
  };
  RetType result;
  ASSERT_TRUE(Run(Call("MapGet", make_map(), Value(std::string("b"))), &result).ok());
  EXPECT_EQ(std::get<int64_t>(result), 2);
  ASSERT_TRUE(Run(Call("BagSum", Call("MakeBag", List(std::vector<int64_t>{1, 2, 3}))), &result).ok());
  EXPECT_EQ(std::get<int64_t>(result), 6);
  // Both are pointers, but the types still tell them apart.
  ExpectError(Compile(Call("BagSum", make_map())), "function BagSum(map<string, i64>) not found");
}

TEST_F(CompositeFunctionTest, EntryResultsMustBeReturnable) {
  ExpectError(Compile(Call("Nest", List(std::vector<int32_t>{1}))),
              "cannot return a value of type list<i32list>; the result must be void, a number, a string, or a "
              "builtin list");
  ExpectError(Compile(std::make_unique<ExecContextNode>()), "cannot return a value of type ptr");
}

TEST_F(CompositeFunctionTest, RegistrationChecksTypes) {
  // The type factories return kUnknown for invalid arguments.
  ExpectError(
      registry_->RegisterLLVMIntrinicFunc({"Bad", {ValueType::List(ValueType::kVoid)}, ValueType::kI32}, EmitSize),
      "function Bad(unknown): parameter 1 has an invalid type");
  ExpectError(registry_->RegisterLLVMIntrinicFunc({"Bad", {ValueType::kI32}, ValueType::Struct({})}, EmitSize),
              "function Bad(i32) has an invalid return type");
  ExpectError(registry_->RegisterReadOnlyCFunc({"Bad", {ValueType::Opaque("i32")}, ValueType::kI64},
                                               reinterpret_cast<void*>(BagSum)),
              "function Bad(unknown): parameter 1 has an invalid type");
  // A void parameter could never be called, because void arguments are rejected.
  ExpectError(
      registry_->RegisterLLVMIntrinicFunc({"Bad", {ValueType::kI32, ValueType::kVoid}, ValueType::kI32}, EmitSize),
      "function Bad(i32, void): parameter 2 has an invalid type");
}

}  // namespace
}  // namespace jitfusion
