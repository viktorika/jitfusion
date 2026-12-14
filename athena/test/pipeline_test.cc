/*
 * @Author: victorika
 * @Date: 2026-05-09 14:40:12
 * @Last Modified by: victorika
 * @Last Modified time: 2026-12-10 17:28:57
 */
#include "gtest/gtest.h"
#include "test_helper.h"

using athena::AthenaExpression;
using athena::AthenaPipeline;
using athena::FunctionRegistry;
using athena::FunctionRegistryFactory;
using athena::FunctionSignature;
using athena::RetType;
using athena::ValueType;
using test::LoadF32;
using test::LoadI32List;
using test::StoreF32;

namespace {

void StoreStringCopy(void* output, athena::StringStruct value) {
  static_cast<std::string*>(output)->assign(value.data, value.len);
}

void StoreI32ListCopy(void* output, athena::I32ListStruct value) {
  static_cast<std::vector<int32_t>*>(output)->assign(value.data, value.data + value.len);
}

struct GroupOutput {
  std::vector<uint64_t> ids;
  std::vector<int64_t> sums;
  uint64_t count = 0;
};

void StoreGroupIDs(void* output, athena::U64ListStruct value) {
  static_cast<GroupOutput*>(output)->ids.assign(value.data, value.data + value.len);
}

void StoreGroupSums(void* output, athena::I64ListStruct value) {
  static_cast<GroupOutput*>(output)->sums.assign(value.data, value.data + value.len);
}

void StoreGroupCount(void* output, uint64_t value) { static_cast<GroupOutput*>(output)->count = value; }
void StoreVoidBinding(void* output, int32_t value) { *static_cast<int32_t*>(output) = value; }

}  // namespace

TEST(ComplexTest, PipelineRejectsVoidBindingBeforeBranchCodegen) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  ASSERT_TRUE(registry
                  ->RegisterStoreCFunc({"store_void", {ValueType::kPtr, ValueType::kI32}, ValueType::kVoid},
                                       reinterpret_cast<void*>(StoreVoidBinding), 1)
                  .ok());
  AthenaPipeline pipeline;
  auto status = pipeline.Compile({"x = store_void(output, 1); when true { x = store_void(output, 2); }"}, registry);
  ASSERT_FALSE(status.ok());
  EXPECT_NE(status.ToString().find("Parse Error"), std::string::npos);
  EXPECT_NE(status.ToString().find("cannot bind void result to variable 'x'"), std::string::npos);

  status = pipeline.Compile({"store_void(output, 1); when true { store_void(output, 2); }"}, registry);
  ASSERT_TRUE(status.ok()) << status.ToString();
  int32_t output = 0;
  ASSERT_TRUE(pipeline.Execute(nullptr, &output).ok());
  EXPECT_EQ(output, 2);
}

TEST(ComplexTest, PipelineUses64BitGroupIDs) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  ASSERT_TRUE(
      registry
          ->RegisterStoreCFunc(FunctionSignature("store_ids", {ValueType::kPtr, ValueType::kU64List}, ValueType::kVoid),
                               reinterpret_cast<void*>(StoreGroupIDs), 1)
          .ok());
  ASSERT_TRUE(registry
                  ->RegisterStoreCFunc(
                      FunctionSignature("store_sums", {ValueType::kPtr, ValueType::kI64List}, ValueType::kVoid),
                      reinterpret_cast<void*>(StoreGroupSums), 1)
                  .ok());
  ASSERT_TRUE(
      registry
          ->RegisterStoreCFunc(FunctionSignature("store_count", {ValueType::kPtr, ValueType::kU64}, ValueType::kVoid),
                               reinterpret_cast<void*>(StoreGroupCount), 1)
          .ok());
  AthenaPipeline pipeline;
  const std::string code = R"(
    ids = GroupIndex([3, 1, 3]);
    sums = GroupSum([10, 20, 30], ids);
    store_ids(output, ids);
    store_sums(output, sums);
    store_count(output, GroupCount(ids));
  )";
  auto status = pipeline.Compile({code}, registry);
  ASSERT_TRUE(status.ok()) << status.ToString();
  athena::ExecContext ctx(4096);
  GroupOutput output;
  status = pipeline.Execute(ctx, nullptr, &output);
  ASSERT_TRUE(status.ok()) << status.ToString();
  EXPECT_EQ(output.ids, (std::vector<uint64_t>{0, 1, 0}));
  EXPECT_EQ(output.sums, (std::vector<int64_t>{40, 20}));
  EXPECT_EQ(output.count, 2U);
}

TEST(ComplexTest, PipelineUses64BitLookupPositions) {
  std::unique_ptr<FunctionRegistry> registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&registry).ok());
  ASSERT_TRUE(
      registry
          ->RegisterStoreCFunc(FunctionSignature("store", {ValueType::kPtr, ValueType::kI32List}, ValueType::kVoid),
                               reinterpret_cast<void*>(StoreI32ListCopy), 1)
          .ok());
  AthenaPipeline pipeline;
  const std::string code = R"(
    raw = ListLookupIndex([10, 20, 30, 40], [30, 10]);
    idx = ListCompactIndex(raw);
    values = ListGather([300, 100], idx, -1);
    store(output, values);
  )";
  auto status = pipeline.Compile({code}, registry);
  ASSERT_TRUE(status.ok()) << status.ToString();
  athena::ExecContext ctx(4096);
  std::vector<int32_t> output;
  status = pipeline.Execute(ctx, nullptr, &output);
  ASSERT_TRUE(status.ok()) << status.ToString();
  EXPECT_EQ(output, (std::vector<int32_t>{100, 300}));
}

TEST(MixTest, Test1) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kF32);
  EXPECT_TRUE(func_registry->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadF32)).ok());
  std::string code = R"(
  v1 = load(entry_arg, 0);
  r = if(ceil(v1/0.05) > 12, 12, ceil(v1/0.05));
  )";
  ASSERT_TRUE(athena.Compile(code, func_registry).ok());
  RetType ret;
  std::vector<float> value = {0.1};
  ASSERT_TRUE(athena.Execute(value.data(), &ret).ok());
  EXPECT_NEAR(std::get<double>(ret), std::ceil(value[0] / 0.05) > 12 ? 12 : std::ceil(value[0] / 0.05), 1e-6);
}

TEST(ComplexTest, Test1) {
  AthenaPipeline athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  {
    FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kF32);
    EXPECT_TRUE(func_registry->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadF32)).ok());
  }
  {
    FunctionSignature sign("store", {ValueType::kPtr, ValueType::kI32, ValueType::kF32}, ValueType::kVoid);
    EXPECT_TRUE(func_registry->RegisterStoreCFunc(sign, reinterpret_cast<void*>(StoreF32), 1).ok());
  }

  std::string code1 = R"(
  s = load(entry_arg, 0);
  s9 = load(entry_arg, 1);
  s21 = load(entry_arg, 2);
  s22 = load(entry_arg, 3);
  r = switch(s21==10 and (s22==1004070 or s22==1003073) and s9==2, s*1.8, s21==10 and (s22==1004070 or s22==1003073) and s9==1,
            s*1.4, (s21==10 and s22==1004116 and s9==1), s*1.5, (s21 != 10 and s9==3), s*1.8, s);
  store(output, 0, CastF32(r));
  )";
  std::string code2 = R"(
  a = load(entry_arg, 0);
  b = load(entry_arg, 1);
  r = a - b;
  store(output, 1, r);
  )";
  std::vector<std::string> codes = {code1, code2};
  ASSERT_TRUE(athena.Compile(codes, func_registry).ok());
  RetType ret;
  std::vector<float> value = {12, 321, 31, 0.9};
  std::vector<float> output = {0, 0, 0, 0};
  ASSERT_TRUE(athena.Execute(value.data(), output.data()).ok());
  EXPECT_EQ(output[0], 12);
  EXPECT_EQ(output[1], -309);
}

TEST(FilterTest, Test1) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kI32List);
  EXPECT_TRUE(func_registry->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadI32List)).ok());
  std::string code = R"(
  a = load(entry_arg, 0);
  b = GenLargeBitmap(a, 3);
  FilterByBitmap(a, b);
  )";
  ASSERT_TRUE(athena.Compile(code, func_registry).ok());
  RetType ret;
  std::array<std::vector<int32_t>, 2> value = {std::vector<int32_t>{0, 1, 2, 3, 4, 0, 1, 4, 9, 16}};
  ASSERT_TRUE(athena.Execute(value.data(), &ret).ok());
  std::vector<int32_t> expect{4, 4, 9, 16};
  EXPECT_EQ(std::get<std::vector<std::int32_t>>(ret), expect);
}

TEST(FilterTest, Test2) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kI32List);
  EXPECT_TRUE(func_registry->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadI32List)).ok());
  std::string code = R"(
  a = load(entry_arg, 0);
  b = load(entry_arg, 1);
  c = GenLargeBitmap(a, b);
  FilterByBitmap(a, c);
  )";
  ASSERT_TRUE(athena.Compile(code, func_registry).ok());
  RetType ret;
  std::array<std::vector<int32_t>, 2> value = {std::vector<int32_t>{0, 1, 2, 3, 4, 0, 1, 4, 9, 16},
                                               std::vector<int32_t>{3, 3, 3, 3, 3, 3, 3, 3, 3, 3}};
  ASSERT_TRUE(athena.Execute(value.data(), &ret).ok());
  std::vector<int32_t> expect{4, 4, 9, 16};
  EXPECT_EQ(std::get<std::vector<std::int32_t>>(ret), expect);
}

TEST(CustomPassTest, CommutativeCallCanonicalizerPass1) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kI32List);
  EXPECT_TRUE(func_registry->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadI32List)).ok());
  std::string code = R"(
  a = load(entry_arg, 0);
  b = load(entry_arg, 1);
  c = ListAdd(a, b);
  d = ListAdd(b, a);
  e = ListAdd(c, d);
  )";
  ASSERT_TRUE(athena.Compile(code, func_registry).ok());
  RetType ret;
  std::array<std::vector<int32_t>, 2> value = {std::vector<int32_t>{1, 2, 3}, std::vector<int32_t>{4, 5, 6}};
  ASSERT_TRUE(athena.Execute(value.data(), &ret).ok());
  std::vector<int32_t> expect{10, 14, 18};
  EXPECT_EQ(std::get<std::vector<std::int32_t>>(ret), expect);
}

TEST(CustomPassTest, CommutativeCallCanonicalizerPass2) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kI32List);
  EXPECT_TRUE(func_registry->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadI32List)).ok());
  std::string code = R"(
  a = [1, 2, 3];
  b = [4, 5, 6];
  c = ListAdd(a, b);
  d = ListAdd(b, a);
  e = ListAdd(c, d);
  )";
  ASSERT_TRUE(athena.Compile(code, func_registry).ok());
  RetType ret;
  std::array<std::vector<int32_t>, 2> value = {std::vector<int32_t>{1, 2, 3}, std::vector<int32_t>{4, 5, 6}};
  ASSERT_TRUE(athena.Execute(value.data(), &ret).ok());
  std::vector<int32_t> expect{10, 14, 18};
  EXPECT_EQ(std::get<std::vector<std::int32_t>>(ret), expect);
}

TEST(PipelineGrouperTest, ThreeGroupTest) {
  AthenaPipeline athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  {
    FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kF32);
    EXPECT_TRUE(func_registry->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadF32)).ok());
  }
  {
    FunctionSignature sign("store", {ValueType::kPtr, ValueType::kI32, ValueType::kF32}, ValueType::kVoid);
    EXPECT_TRUE(func_registry->RegisterStoreCFunc(sign, reinterpret_cast<void*>(StoreF32), 1).ok());
  }

  std::string code1 = R"(
  a = load(entry_arg, 0);
  b = load(entry_arg, 1);
  r = a + b;
  store(output, 0, r);
  )";
  std::string code2 = R"(
  a = load(entry_arg, 0);
  b = load(entry_arg, 1);
  r = a * b;
  store(output, 1, r);
  )";

  std::string code3 = R"(
  c = load(entry_arg, 2);
  d = load(entry_arg, 3);
  r = c - d;
  store(output, 2, r);
  )";
  std::string code4 = R"(
  c = load(entry_arg, 2);
  d = load(entry_arg, 3);
  r = c / d;
  store(output, 3, r);
  )";

  std::string code5 = R"(
  e = load(entry_arg, 4);
  f = load(entry_arg, 5);
  r = max(e, f);
  store(output, 4, r);
  )";
  std::string code6 = R"(
  e = load(entry_arg, 4);
  f = load(entry_arg, 5);
  r = min(e, f);
  store(output, 5, r);
  )";

  std::vector<std::string> codes = {code1, code2, code3, code4, code5, code6};
  ASSERT_TRUE(athena.Compile(codes, func_registry).ok());

  std::vector<float> value = {10, 3, 20, 4, 50, 7};
  std::vector<float> output = {0, 0, 0, 0, 0, 0};
  ASSERT_TRUE(athena.Execute(value.data(), output.data()).ok());

  EXPECT_EQ(output[0], 10 + 3);
  EXPECT_EQ(output[1], 10 * 3);
  EXPECT_EQ(output[2], 20 - 4);
  EXPECT_EQ(output[3], 20.0F / 4);
  EXPECT_EQ(output[4], 50);
  EXPECT_EQ(output[5], 7);
}

TEST(ComplexTest, TwoStoreInSingleCode) {
  AthenaPipeline athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  {
    FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kF32);
    EXPECT_TRUE(func_registry->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadF32)).ok());
  }
  {
    FunctionSignature sign("store", {ValueType::kPtr, ValueType::kI32, ValueType::kF32}, ValueType::kVoid);
    EXPECT_TRUE(func_registry->RegisterStoreCFunc(sign, reinterpret_cast<void*>(StoreF32), 1).ok());
  }

  std::string code = R"(
  a = load(entry_arg, 0);
  b = load(entry_arg, 1);
  store(output, 0, a + b);
  store(output, 1, a * b);
  )";

  std::vector<std::string> codes = {code};
  ASSERT_TRUE(athena.Compile(codes, func_registry).ok());

  std::vector<float> value = {5, 3};
  std::vector<float> output = {0, 0};
  ASSERT_TRUE(athena.Execute(value.data(), output.data()).ok());

  EXPECT_EQ(output[0], 5 + 3);
  EXPECT_EQ(output[1], 5 * 3);
}

TEST(IsolatedScopeTest, SameVarNameDifferentComputation) {
  AthenaPipeline athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  {
    FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kF32);
    EXPECT_TRUE(func_registry->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadF32)).ok());
  }
  {
    FunctionSignature sign("store", {ValueType::kPtr, ValueType::kI32, ValueType::kF32}, ValueType::kVoid);
    EXPECT_TRUE(func_registry->RegisterStoreCFunc(sign, reinterpret_cast<void*>(StoreF32), 1).ok());
  }

  std::string code1 = R"(
  a = load(entry_arg, 0);
  b = load(entry_arg, 1);
  result = (a + b) * 2.0f32;
  store(output, 0, result);
  )";

  std::string code2 = R"(
  a = load(entry_arg, 0);
  b = load(entry_arg, 1);
  result = (a - b) * 3.0f32;
  store(output, 1, result);
  )";

  std::vector<std::string> codes = {code1, code2};
  ASSERT_TRUE(athena.Compile(codes, func_registry).ok());

  std::vector<float> value = {10, 3};
  std::vector<float> output = {0, 0};
  ASSERT_TRUE(athena.Execute(value.data(), output.data()).ok());

  EXPECT_EQ(output[0], 26);
  EXPECT_EQ(output[1], 21);
}

TEST(IsolatedScopeTest, SameIntermediateVarDifferentChain) {
  AthenaPipeline athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  {
    FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kF32);
    EXPECT_TRUE(func_registry->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadF32)).ok());
  }
  {
    FunctionSignature sign("store", {ValueType::kPtr, ValueType::kI32, ValueType::kF32}, ValueType::kVoid);
    EXPECT_TRUE(func_registry->RegisterStoreCFunc(sign, reinterpret_cast<void*>(StoreF32), 1).ok());
  }

  std::string code1 = R"(
  x = load(entry_arg, 0);
  y = load(entry_arg, 1);
  tmp = x + y;
  result = tmp * tmp;
  store(output, 0, result);
  )";

  std::string code2 = R"(
  x = load(entry_arg, 0);
  y = load(entry_arg, 1);
  tmp = x * y;
  result = tmp + 1.0f32;
  store(output, 1, result);
  )";

  std::string code3 = R"(
  x = load(entry_arg, 0);
  y = load(entry_arg, 1);
  tmp = x / y;
  result = tmp - 1.0f32;
  store(output, 2, result);
  )";

  std::vector<std::string> codes = {code1, code2, code3};
  ASSERT_TRUE(athena.Compile(codes, func_registry).ok());

  std::vector<float> value = {6, 2};
  std::vector<float> output = {0, 0, 0};
  ASSERT_TRUE(athena.Execute(value.data(), output.data()).ok());

  EXPECT_EQ(output[0], 64);
  EXPECT_EQ(output[1], 13);
  EXPECT_EQ(output[2], 2);
}

TEST(IsolatedScopeTest, CrossPipelineVarReferenceError) {
  AthenaPipeline athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  {
    FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kF32);
    EXPECT_TRUE(func_registry->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadF32)).ok());
  }
  {
    FunctionSignature sign("store", {ValueType::kPtr, ValueType::kI32, ValueType::kF32}, ValueType::kVoid);
    EXPECT_TRUE(func_registry->RegisterStoreCFunc(sign, reinterpret_cast<void*>(StoreF32), 1).ok());
  }

  std::string code1 = R"(
  a = load(entry_arg, 0);
  my_var = a * 2.0f32;
  store(output, 0, my_var);
  )";

  std::string code2 = R"(
  b = load(entry_arg, 1);
  result = b + my_var;
  store(output, 1, result);
  )";

  std::vector<std::string> codes = {code1, code2};
  auto status = athena.Compile(codes, func_registry);
  EXPECT_FALSE(status.ok());
}

TEST(IsolatedScopeTest, SameVarNameDifferentLoadIndex) {
  AthenaPipeline athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  {
    FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kF32);
    EXPECT_TRUE(func_registry->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadF32)).ok());
  }
  {
    FunctionSignature sign("store", {ValueType::kPtr, ValueType::kI32, ValueType::kF32}, ValueType::kVoid);
    EXPECT_TRUE(func_registry->RegisterStoreCFunc(sign, reinterpret_cast<void*>(StoreF32), 1).ok());
  }

  std::string code1 = R"(
  val = load(entry_arg, 0);
  r = val * 10.0f32;
  store(output, 0, r);
  )";

  std::string code2 = R"(
  val = load(entry_arg, 1);
  r = val * 20.0f32;
  store(output, 1, r);
  )";

  std::string code3 = R"(
  val = load(entry_arg, 2);
  r = val * 30.0f32;
  store(output, 2, r);
  )";

  std::vector<std::string> codes = {code1, code2, code3};
  ASSERT_TRUE(athena.Compile(codes, func_registry).ok());

  std::vector<float> value = {1, 2, 3};
  std::vector<float> output = {0, 0, 0};
  ASSERT_TRUE(athena.Execute(value.data(), output.data()).ok());

  EXPECT_EQ(output[0], 10);
  EXPECT_EQ(output[1], 40);
  EXPECT_EQ(output[2], 90);
}

TEST(IsolatedScopeTest, SameVarNameWithWhenBlock) {
  AthenaPipeline athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  {
    FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kF32);
    EXPECT_TRUE(func_registry->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadF32)).ok());
  }
  {
    FunctionSignature sign("store", {ValueType::kPtr, ValueType::kI32, ValueType::kF32}, ValueType::kVoid);
    EXPECT_TRUE(func_registry->RegisterStoreCFunc(sign, reinterpret_cast<void*>(StoreF32), 1).ok());
  }

  std::string code1 = R"(
  a = load(entry_arg, 0);
  r = 0.0f32;
  when a > 5.0f32 {
    r = a * 2.0f32;
  }
  store(output, 0, r);
  )";

  std::string code2 = R"(
  a = load(entry_arg, 0);
  r = 100.0f32;
  when a > 5.0f32 {
    r = a * 3.0f32;
  }
  store(output, 1, r);
  )";

  std::vector<std::string> codes = {code1, code2};
  ASSERT_TRUE(athena.Compile(codes, func_registry).ok());

  std::vector<float> value = {10};
  std::vector<float> output = {0, 0};
  ASSERT_TRUE(athena.Execute(value.data(), output.data()).ok());

  EXPECT_EQ(output[0], 20);
  EXPECT_EQ(output[1], 30);
}

TEST(IsolatedScopeTest, SameVarNameWithWhenElifElse) {
  AthenaPipeline athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  {
    FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kF32);
    EXPECT_TRUE(func_registry->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadF32)).ok());
  }
  {
    FunctionSignature sign("store", {ValueType::kPtr, ValueType::kI32, ValueType::kF32}, ValueType::kVoid);
    EXPECT_TRUE(func_registry->RegisterStoreCFunc(sign, reinterpret_cast<void*>(StoreF32), 1).ok());
  }

  std::string code1 = R"(
  a = load(entry_arg, 0);
  r = 0.0f32;
  when a > 10.0f32 {
    r = a * 3.0f32;
  } elif a > 5.0f32 {
    r = a * 2.0f32;
  } else {
    r = a;
  }
  store(output, 0, r);
  )";

  std::string code2 = R"(
  a = load(entry_arg, 0);
  r = 0.0f32;
  when a > 10.0f32 {
    r = a + 100.0f32;
  } elif a > 5.0f32 {
    r = a + 50.0f32;
  } else {
    r = a + 10.0f32;
  }
  store(output, 1, r);
  )";

  std::vector<std::string> codes = {code1, code2};
  ASSERT_TRUE(athena.Compile(codes, func_registry).ok());

  std::vector<float> value = {7};
  std::vector<float> output = {0, 0};
  ASSERT_TRUE(athena.Execute(value.data(), output.data()).ok());

  EXPECT_EQ(output[0], 14);
  EXPECT_EQ(output[1], 57);
}

TEST(IsolatedScopeTest, FourPipelinesSameVarNames) {
  AthenaPipeline athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  {
    FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kF32);
    EXPECT_TRUE(func_registry->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadF32)).ok());
  }
  {
    FunctionSignature sign("store", {ValueType::kPtr, ValueType::kI32, ValueType::kF32}, ValueType::kVoid);
    EXPECT_TRUE(func_registry->RegisterStoreCFunc(sign, reinterpret_cast<void*>(StoreF32), 1).ok());
  }

  std::string code1 = R"(
  x = load(entry_arg, 0);
  y = load(entry_arg, 1);
  z = x + y;
  store(output, 0, z);
  )";

  std::string code2 = R"(
  x = load(entry_arg, 0);
  y = load(entry_arg, 1);
  z = x - y;
  store(output, 1, z);
  )";

  std::string code3 = R"(
  x = load(entry_arg, 0);
  y = load(entry_arg, 1);
  z = x * y;
  store(output, 2, z);
  )";

  std::string code4 = R"(
  x = load(entry_arg, 0);
  y = load(entry_arg, 1);
  z = x / y;
  store(output, 3, z);
  )";

  std::vector<std::string> codes = {code1, code2, code3, code4};
  ASSERT_TRUE(athena.Compile(codes, func_registry).ok());

  std::vector<float> value = {12, 4};
  std::vector<float> output = {0, 0, 0, 0};
  ASSERT_TRUE(athena.Execute(value.data(), output.data()).ok());

  EXPECT_EQ(output[0], 16);
  EXPECT_EQ(output[1], 8);
  EXPECT_EQ(output[2], 48);
  EXPECT_EQ(output[3], 3);
}

TEST(IsolatedScopeTest, DifferentGroupsSameVarNames) {
  AthenaPipeline athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  {
    FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kF32);
    EXPECT_TRUE(func_registry->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadF32)).ok());
  }
  {
    FunctionSignature sign("store", {ValueType::kPtr, ValueType::kI32, ValueType::kF32}, ValueType::kVoid);
    EXPECT_TRUE(func_registry->RegisterStoreCFunc(sign, reinterpret_cast<void*>(StoreF32), 1).ok());
  }
  std::string code1 = R"(
  a = load(entry_arg, 0);
  b = load(entry_arg, 1);
  tmp = a + b;
  store(output, 0, tmp);
  )";

  std::string code2 = R"(
  a = load(entry_arg, 0);
  b = load(entry_arg, 1);
  tmp = a * b;
  store(output, 1, tmp);
  )";

  std::string code3 = R"(
  a = load(entry_arg, 2);
  b = load(entry_arg, 3);
  tmp = a - b;
  store(output, 2, tmp);
  )";

  std::string code4 = R"(
  a = load(entry_arg, 2);
  b = load(entry_arg, 3);
  tmp = max(a, b);
  store(output, 3, tmp);
  )";

  std::vector<std::string> codes = {code1, code2, code3, code4};
  ASSERT_TRUE(athena.Compile(codes, func_registry).ok());

  std::vector<float> value = {5, 3, 20, 7};
  std::vector<float> output = {0, 0, 0, 0};
  ASSERT_TRUE(athena.Execute(value.data(), output.data()).ok());

  EXPECT_EQ(output[0], 8);
  EXPECT_EQ(output[1], 15);
  EXPECT_EQ(output[2], 13);
  EXPECT_EQ(output[3], 20);
}

TEST(IsolatedScopeTest, SameVarNameWithNestedWhen) {
  AthenaPipeline athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  {
    FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kF32);
    EXPECT_TRUE(func_registry->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadF32)).ok());
  }
  {
    FunctionSignature sign("store", {ValueType::kPtr, ValueType::kI32, ValueType::kF32}, ValueType::kVoid);
    EXPECT_TRUE(func_registry->RegisterStoreCFunc(sign, reinterpret_cast<void*>(StoreF32), 1).ok());
  }

  std::string code1 = R"(
  a = load(entry_arg, 0);
  r = 0.0f32;
  when a > 0.0f32 {
    r = 1.0f32;
    when a > 10.0f32 {
      r = 2.0f32;
    }
  }
  store(output, 0, r);
  )";

  std::string code2 = R"(
  a = load(entry_arg, 0);
  r = 100.0f32;
  when a > 0.0f32 {
    r = 200.0f32;
    when a > 10.0f32 {
      r = 300.0f32;
    }
  }
  store(output, 1, r);
  )";

  std::vector<std::string> codes = {code1, code2};
  ASSERT_TRUE(athena.Compile(codes, func_registry).ok());

  std::vector<float> value = {15};
  std::vector<float> output = {0, 0};
  ASSERT_TRUE(athena.Execute(value.data(), output.data()).ok());

  EXPECT_EQ(output[0], 2);
  EXPECT_EQ(output[1], 300);
}

TEST(IsolatedScopeTest, SameVarNameStoreInsideWhen) {
  AthenaPipeline athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  {
    FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kF32);
    EXPECT_TRUE(func_registry->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadF32)).ok());
  }
  {
    FunctionSignature sign("store", {ValueType::kPtr, ValueType::kI32, ValueType::kF32}, ValueType::kVoid);
    EXPECT_TRUE(func_registry->RegisterStoreCFunc(sign, reinterpret_cast<void*>(StoreF32), 1).ok());
  }

  std::string code1 = R"(
  val = load(entry_arg, 0);
  when val > 5.0f32 {
    store(output, 0, val * 2.0f32);
  } else {
    store(output, 0, val);
  }
  )";

  std::string code2 = R"(
  val = load(entry_arg, 0);
  when val > 5.0f32 {
    store(output, 1, val + 100.0f32);
  } else {
    store(output, 1, val + 10.0f32);
  }
  )";

  std::vector<std::string> codes = {code1, code2};
  ASSERT_TRUE(athena.Compile(codes, func_registry).ok());

  std::vector<float> value = {8};
  std::vector<float> output = {0, 0};
  ASSERT_TRUE(athena.Execute(value.data(), output.data()).ok());

  EXPECT_EQ(output[0], 16);
  EXPECT_EQ(output[1], 108);
}

TEST(ExecContextTest, ExpressionModeWithExecContext) {
  AthenaExpression athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  {
    FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kF32);
    EXPECT_TRUE(func_registry->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadF32)).ok());
  }

  std::string code = R"(
  a = load(entry_arg, 0);
  b = load(entry_arg, 1);
  r = a + b;
  )";
  ASSERT_TRUE(athena.Compile(code, func_registry).ok());

  athena::ExecContext exec_ctx(4096);
  RetType ret;
  std::vector<float> value = {10, 20};
  ASSERT_TRUE(athena.Execute(exec_ctx, value.data(), &ret).ok());
  EXPECT_EQ(std::get<float>(ret), 30);

  std::vector<float> value2 = {5, 3};
  ASSERT_TRUE(athena.Execute(exec_ctx, value2.data(), &ret).ok());
  EXPECT_EQ(std::get<float>(ret), 8);
}

TEST(ExecContextTest, PipelineModeWithExecContext) {
  AthenaPipeline athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  EXPECT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  {
    FunctionSignature sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kF32);
    EXPECT_TRUE(func_registry->RegisterReadOnlyCFunc(sign, reinterpret_cast<void*>(LoadF32)).ok());
  }
  {
    FunctionSignature sign("store", {ValueType::kPtr, ValueType::kI32, ValueType::kF32}, ValueType::kVoid);
    EXPECT_TRUE(func_registry->RegisterStoreCFunc(sign, reinterpret_cast<void*>(StoreF32), 1).ok());
  }

  std::string code1 = R"(
  a = load(entry_arg, 0);
  b = load(entry_arg, 1);
  r = a + b;
  store(output, 0, r);
  )";
  std::string code2 = R"(
  a = load(entry_arg, 0);
  b = load(entry_arg, 1);
  r = a * b;
  store(output, 1, r);
  )";

  std::vector<std::string> codes = {code1, code2};
  ASSERT_TRUE(athena.Compile(codes, func_registry).ok());

  athena::ExecContext exec_ctx(4096);
  std::vector<float> value = {5, 3};
  std::vector<float> output = {0, 0};
  ASSERT_TRUE(athena.Execute(exec_ctx, value.data(), output.data()).ok());
  EXPECT_EQ(output[0], 8);
  EXPECT_EQ(output[1], 15);

  std::vector<float> value2 = {10, 4};
  std::vector<float> output2 = {0, 0};
  ASSERT_TRUE(athena.Execute(exec_ctx, value2.data(), output2.data()).ok());
  EXPECT_EQ(output2[0], 14);
  EXPECT_EQ(output2[1], 40);
}

TEST(ExecContextTest, StoreStringCopySurvivesExecutionAndContextReuse) {
  AthenaPipeline athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  FunctionSignature load_sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kString);
  ASSERT_TRUE(func_registry->RegisterReadOnlyCFunc(load_sign, reinterpret_cast<void*>(test::LoadStr)).ok());
  FunctionSignature store_sign("store", {ValueType::kPtr, ValueType::kString}, ValueType::kVoid);
  ASSERT_TRUE(func_registry->RegisterStoreCFunc(store_sign, reinterpret_cast<void*>(StoreStringCopy), 1).ok());
  auto st = athena.Compile({R"(store(output, (load(entry_arg, 0) + "!") + "?");)"}, func_registry);
  ASSERT_TRUE(st.ok()) << st.ToString();

  std::vector<std::string> first_input{std::string(128, 'a')};
  const std::string first_expected = first_input[0] + "!?";
  std::string implicit_result;
  ASSERT_TRUE(athena.Execute(first_input.data(), &implicit_result).ok());
  EXPECT_EQ(implicit_result, first_expected);

  athena::ExecContext exec_ctx(64);
  std::string first_result;
  ASSERT_TRUE(athena.Execute(exec_ctx, first_input.data(), &first_result).ok());
  EXPECT_EQ(first_result, first_expected);

  std::vector<std::string> second_input{std::string(128, 'b')};
  std::string second_result;
  ASSERT_TRUE(athena.Execute(exec_ctx, second_input.data(), &second_result).ok());
  EXPECT_EQ(second_result, second_input[0] + "!?");
  EXPECT_EQ(first_result, first_expected);
  EXPECT_EQ(implicit_result, first_expected);
}

TEST(ExecContextTest, StoreListCopySurvivesExecutionAndContextReuse) {
  AthenaPipeline athena;
  std::unique_ptr<FunctionRegistry> func_registry;
  ASSERT_TRUE(FunctionRegistryFactory::CreateFunctionRegistry(&func_registry).ok());
  FunctionSignature load_sign("load", {ValueType::kPtr, ValueType::kI32}, ValueType::kI32List);
  ASSERT_TRUE(func_registry->RegisterReadOnlyCFunc(load_sign, reinterpret_cast<void*>(LoadI32List)).ok());
  FunctionSignature store_sign("store", {ValueType::kPtr, ValueType::kI32List}, ValueType::kVoid);
  ASSERT_TRUE(func_registry->RegisterStoreCFunc(store_sign, reinterpret_cast<void*>(StoreI32ListCopy), 1).ok());
  auto st = athena.Compile({"store(output, ListAdd(ListAdd(load(entry_arg, 0), 1), 2));"}, func_registry);
  ASSERT_TRUE(st.ok()) << st.ToString();

  std::vector<std::vector<int32_t>> first_input{std::vector<int32_t>(32, 10)};
  const std::vector<int32_t> first_expected(32, 13);
  std::vector<int32_t> implicit_result;
  ASSERT_TRUE(athena.Execute(first_input.data(), &implicit_result).ok());
  EXPECT_EQ(implicit_result, first_expected);

  athena::ExecContext exec_ctx(64);
  std::vector<int32_t> first_result;
  ASSERT_TRUE(athena.Execute(exec_ctx, first_input.data(), &first_result).ok());
  EXPECT_EQ(first_result, first_expected);

  std::vector<std::vector<int32_t>> second_input{std::vector<int32_t>(32, 20)};
  std::vector<int32_t> second_result;
  ASSERT_TRUE(athena.Execute(exec_ctx, second_input.data(), &second_result).ok());
  EXPECT_EQ(second_result, std::vector<int32_t>(32, 23));
  EXPECT_EQ(first_result, first_expected);
  EXPECT_EQ(implicit_result, first_expected);
}
