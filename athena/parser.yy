%skeleton "lalr1.cc"
%require "3.8"
%header

%define api.token.raw

%define api.token.constructor
%define api.value.type variant
%define parse.assert
%define api.namespace {athena}
%define api.parser.class {Parser}

%code requires {
  #pragma once
  #include <cstdint>
  #include <string>
  #include <string_view>
  #include <utility>
  #include "exec_engine.h"
  #include "ast_builder.h"

  typedef void* yyscan_t;
  #ifndef yylex
  #define yylex athena_yylex
  #endif

  namespace athena {
  // Copy Bison's location (together with the original source text) into the
  // AST node and return the node as unique_ptr<ExecNode>. Used by every
  // grammar rule that constructs an AST node so that later diagnostic passes
  // (validator / runtime) can render source snippets straight from the
  // node's SourceLocation without needing the source string threaded through
  // every API.
  template <typename T, typename Loc>
  inline std::unique_ptr<jitfusion::ExecNode> WithLoc(std::unique_ptr<T> node, const Loc& l,
                                                      std::string_view source_code) {
    if (node) {
      node->SetLocation({source_code, static_cast<int>(l.begin.line), static_cast<int>(l.begin.column),
                         static_cast<int>(l.end.line), static_cast<int>(l.end.column)});
    }
    return node;
  }
  }
}

%code {
  #include <type_traits>
  #include "diagnostic.h"

  namespace {

  jitfusion::ConstantValueType ApplyNumericSign(const jitfusion::ConstantValueType& value, bool negate,
                                                const athena::location& loc) {
    return std::visit([&](const auto& number) -> jitfusion::ConstantValueType {
      if constexpr (std::is_arithmetic_v<std::decay_t<decltype(number)>>) {
        return negate ? -number : +number;
      } else {
        throw athena::Parser::syntax_error(loc, "unary operator requires a numeric list element");
      }
    }, value);
  }

  bool AppendListElement(jitfusion::ConstantListValueType& list, jitfusion::ConstantValueType value) {
    return std::visit([&](auto& values) {
      using T = typename std::decay_t<decltype(values)>::value_type;
      auto* element = std::get_if<T>(&value);
      if (!element) {
        return false;
      }
      values.emplace_back(std::move(*element));
      return true;
    }, list);
  }

  }  // namespace
}

%parse-param { yyscan_t scanner }
%lex-param { yyscan_t scanner }

%code provides {
// Give Flex the prototype of yylex we want ...
#define YY_DECL athena::Parser::symbol_type athena_yylex(yyscan_t yyscanner, athena::ProgramAstBuilder &builder)
// ... and declare it for the parser's sake.
YY_DECL;
}

// The parsing context.
%param { ProgramAstBuilder &builder }

%locations

%define parse.trace
%define parse.error detailed
%define parse.lac full

%define api.token.prefix {TOK_}
%token
  LET                         "let"
  WHEN                        "when"
  IF                          "if"
  ELIF                        "elif"
  ELSE                        "else"
  SWITCH                      "switch"
  IN                          "in"
  NOT                         "not"
  AND                         "and"
  OR                          "or"
  TRUE                        "true"
  FALSE                       "false"
  MINUS                       "-"
  PLUS                        "+"
  STAR                        "*"
  SLASH                       "/"
  LPAREN                      "("
  RPAREN                      ")"
  MODOLO                      "%"
  BITWISE_OR                  "|"
  BITWISE_XOR                 "^"
  BITWISE_AND                 "&"
  BITWISE_NOT                 "~"
  BITWISE_LEFT                "<<"
  BITWISE_RIGHT               ">>"
  EQUAL                       "==" 
  ASSIGNMENT                  "="
  NOT_EQUAL                   "!="
  LESS_THAN                   "<" 
  LESS_THAN_OR_EQUAL_TO       "<=" 
  GREATER_THAN                ">" 
  GREATER_THAN_OR_EQUAL_TO    ">="
  COMMA                       ","
  LBRACKET                    "["
  RBRACKET                    "]"
  SEMI                        ";"
  LBRACE                      "{"
  RBRACE                      "}"
  ENTRY_ARG                   "entry_arg"
  EXEC_CTX                    "exec_ctx"
  OUTPUT                      "output"
;

%token <std::string> IDENTIFIER "identifier";

%token <int8_t> I8 "int8";
%token <int16_t> I16 "int16";
%token <int32_t> I32 "int32";
%token <int64_t> I64 "int64";

%token <uint8_t> U8 "uint8";
%token <uint16_t> U16 "uint16";
%token <uint32_t> U32 "uint32";
%token <uint64_t> U64 "uint64";

%token <float> F32 "float";
%token <double> F64 "double";

%token <std::string> STRING "string";

%nterm <void*> program;
%nterm <Statement> statement;
%nterm <std::unique_ptr<jitfusion::ExecNode>> expr;
%nterm <std::unique_ptr<jitfusion::ExecNode>> term;
%nterm <std::unique_ptr<jitfusion::ExecNode>> literal;
%nterm <std::unique_ptr<jitfusion::ExecNode>> function;
%nterm <std::unique_ptr<jitfusion::ExecNode>> infix_function;
%nterm <std::unique_ptr<jitfusion::ExecNode>> named_function;
%nterm <std::unique_ptr<jitfusion::ExecNode>> boolean;

%nterm <std::unique_ptr<jitfusion::ExecNode>> when_block;
%nterm <std::unique_ptr<jitfusion::ExecNode>> conditional_head;
%nterm <std::vector<std::unique_ptr<jitfusion::ExecNode>>> when_tail;
%nterm <std::vector<std::unique_ptr<jitfusion::ExecNode>>> elif_chain;
%nterm <std::unique_ptr<jitfusion::ExecNode>> block;


%nterm <std::vector<std::unique_ptr<jitfusion::ExecNode>>> args;
%nterm <std::unique_ptr<jitfusion::ExecNode>> arg;


%nterm <std::unique_ptr<jitfusion::ExecNode>> list;
%nterm <jitfusion::ConstantValueType> numeric_literal;
%nterm <jitfusion::ConstantValueType> numeric_element;
%nterm <jitfusion::ConstantValueType> list_element;
%nterm <jitfusion::ConstantListValueType> list_elements;

%%
%start program;

%left "or";
%left "and";
%left "in";
%left "|";
%left "^";
%left "&";

%left "==" "!=";
%left "<" "<=" ">" ">=";
%left "<<" ">>";
%left "-" "+";
%left "*" "/" "%";
%precedence NEG;
%left "(" ")";

program: 
  statement { 
    builder.AddStatement(std::move($1));
    $$ = nullptr;
  }
| program statement {
  builder.AddStatement(std::move($2));
  $$ = nullptr;
}

statement: 
  IDENTIFIER "=" expr ";" { $$ = Statement(std::move($1), std::move($3)); }
| "let" IDENTIFIER "=" expr ";" { $$ = Statement(std::move($2), std::move($4), true); }
| expr ";" { $$ = Statement(std::move($1)); }
| when_block { $$ = Statement(std::move($1)); }

expr: term { $$ = std::move($1); }
;

term:
  literal { $$ = std::move($1); }
| function { $$ = std::move($1); }
| boolean { $$ = std::move($1); }
| "(" term ")" { $$ = std::move($2); }
| IDENTIFIER {
    auto node = builder.MakeRefNode($1);
    if (!node) {
      error(@1, "variable '" + $1 + "' is not defined");
      YYABORT;
    }
    $$ = WithLoc(std::move(node), @$, builder.GetSourceCode());
  }
| ENTRY_ARG { $$ = WithLoc(std::unique_ptr<jitfusion::EntryArgumentNode>(new jitfusion::EntryArgumentNode), @$, builder.GetSourceCode()); }
| EXEC_CTX { $$ = WithLoc(std::unique_ptr<jitfusion::ExecContextNode>(new jitfusion::ExecContextNode), @$, builder.GetSourceCode()); }
| OUTPUT { $$ = WithLoc(std::unique_ptr<jitfusion::OutputNode>(new jitfusion::OutputNode), @$, builder.GetSourceCode()); }
;

literal:
  numeric_literal { $$ = WithLoc(std::make_unique<jitfusion::ConstantValueNode>(std::move($1)), @$, builder.GetSourceCode()); }
| STRING { $$ = WithLoc(std::make_unique<jitfusion::ConstantValueNode>($1), @$, builder.GetSourceCode()); }
| list { $$ = std::move($1); }
| "true" { $$ = WithLoc(std::make_unique<jitfusion::ConstantValueNode>(uint8_t(1)), @$, builder.GetSourceCode()); }
| "false" { $$ = WithLoc(std::make_unique<jitfusion::ConstantValueNode>(uint8_t(0)), @$, builder.GetSourceCode()); }
;

numeric_literal:
  I8 { $$ = $1; }
| I16 { $$ = $1; }
| I32 { $$ = $1; }
| I64 { $$ = $1; }
| U8 { $$ = $1; }
| U16 { $$ = $1; }
| U32 { $$ = $1; }
| U64 { $$ = $1; }
| F32 { $$ = $1; }
| F64 { $$ = $1; }
;

numeric_element:
  numeric_literal { $$ = std::move($1); }
| "-" numeric_element %prec NEG { $$ = ApplyNumericSign($2, true, @$); }
| "+" numeric_element %prec NEG { $$ = ApplyNumericSign($2, false, @$); }
| "(" numeric_element ")" { $$ = std::move($2); }
;

list_element:
  numeric_element { $$ = std::move($1); }
| STRING { $$ = std::move($1); }
;

list:
  "[" list_elements "]" { $$ = WithLoc(std::make_unique<jitfusion::ConstantListValueNode>(std::move($2)), @$, builder.GetSourceCode()); }
;

list_elements:
  list_element {
    $$ = std::visit([](const auto& value) -> jitfusion::ConstantListValueType {
      return std::vector<std::decay_t<decltype(value)>>{value};
    }, $1);
  }
| list_elements "," list_element {
  if (!AppendListElement($1, std::move($3))) {
    error(@3, "list elements must have the same type");
    YYABORT;
  }
  $$ = std::move($1);
}
;

function:
  infix_function { $$ = std::move($1); }
| named_function { $$ = std::move($1); }
;


infix_function:
  "-" term %prec NEG { $$ = WithLoc(std::make_unique<jitfusion::UnaryOPNode>(jitfusion::UnaryOPType::kMinus, std::move($2)), @$, builder.GetSourceCode()); }
| "not" term %prec NEG { $$ = WithLoc(std::make_unique<jitfusion::UnaryOPNode>(jitfusion::UnaryOPType::kNot, std::move($2)), @$, builder.GetSourceCode()); }
| "+" term %prec NEG { $$ = WithLoc(std::make_unique<jitfusion::UnaryOPNode>(jitfusion::UnaryOPType::kPlus, std::move($2)), @$, builder.GetSourceCode()); }
| "~" term %prec NEG { $$ = WithLoc(std::make_unique<jitfusion::UnaryOPNode>(jitfusion::UnaryOPType::kBitwiseNot, std::move($2)), @$, builder.GetSourceCode()); }
| term "+" term { $$ = WithLoc(std::make_unique<jitfusion::BinaryOPNode>(jitfusion::BinaryOPType::kAdd, std::move($1), std::move($3)), @$, builder.GetSourceCode()); }
| term "-" term { $$ = WithLoc(std::make_unique<jitfusion::BinaryOPNode>(jitfusion::BinaryOPType::kSub, std::move($1), std::move($3)), @$, builder.GetSourceCode()); }
| term "*" term { $$ = WithLoc(std::make_unique<jitfusion::BinaryOPNode>(jitfusion::BinaryOPType::kMul, std::move($1), std::move($3)), @$, builder.GetSourceCode()); }
| term "/" term { $$ = WithLoc(std::make_unique<jitfusion::BinaryOPNode>(jitfusion::BinaryOPType::kDiv, std::move($1), std::move($3)), @$, builder.GetSourceCode()); }
| term "%" term { $$ = WithLoc(std::make_unique<jitfusion::BinaryOPNode>(jitfusion::BinaryOPType::kMod, std::move($1), std::move($3)), @$, builder.GetSourceCode()); }
| term "&" term { $$ = WithLoc(std::make_unique<jitfusion::BinaryOPNode>(jitfusion::BinaryOPType::kBitwiseAnd, std::move($1), std::move($3)), @$, builder.GetSourceCode()); }
| term "|" term { $$ = WithLoc(std::make_unique<jitfusion::BinaryOPNode>(jitfusion::BinaryOPType::kBitwiseOr, std::move($1), std::move($3)), @$, builder.GetSourceCode()); }
| term "^" term { $$ = WithLoc(std::make_unique<jitfusion::BinaryOPNode>(jitfusion::BinaryOPType::kBitwiseXor, std::move($1), std::move($3)), @$, builder.GetSourceCode()); }
| term "==" term { $$ = WithLoc(std::make_unique<jitfusion::BinaryOPNode>(jitfusion::BinaryOPType::kEqual, std::move($1), std::move($3)), @$, builder.GetSourceCode()); }
| term "!=" term { $$ = WithLoc(std::make_unique<jitfusion::BinaryOPNode>(jitfusion::BinaryOPType::kNotEqual, std::move($1), std::move($3)), @$, builder.GetSourceCode()); }
| term ">" term { $$ = WithLoc(std::make_unique<jitfusion::BinaryOPNode>(jitfusion::BinaryOPType::kLarge, std::move($1), std::move($3)), @$, builder.GetSourceCode()); }
| term ">=" term { $$ = WithLoc(std::make_unique<jitfusion::BinaryOPNode>(jitfusion::BinaryOPType::kLargeEqual, std::move($1), std::move($3)), @$, builder.GetSourceCode()); }
| term "<" term { $$ = WithLoc(std::make_unique<jitfusion::BinaryOPNode>(jitfusion::BinaryOPType::kLess, std::move($1), std::move($3)), @$, builder.GetSourceCode()); }
| term "<=" term { $$ = WithLoc(std::make_unique<jitfusion::BinaryOPNode>(jitfusion::BinaryOPType::kLessEqual, std::move($1), std::move($3)), @$, builder.GetSourceCode()); }
| term "<<" term { $$ = WithLoc(std::make_unique<jitfusion::BinaryOPNode>(jitfusion::BinaryOPType::kBitwiseShiftLeft, std::move($1), std::move($3)), @$, builder.GetSourceCode()); }
| term ">>" term { $$ = WithLoc(std::make_unique<jitfusion::BinaryOPNode>(jitfusion::BinaryOPType::kBitwiseShiftRight, std::move($1), std::move($3)), @$, builder.GetSourceCode()); }
;

named_function:
  "if" "(" expr "," expr "," expr ")" {
    std::vector<std::unique_ptr<jitfusion::ExecNode>> args;
    args.reserve(3);
    args.emplace_back(std::move($3));
    args.emplace_back(std::move($5));
    args.emplace_back(std::move($7));
    $$ = WithLoc(std::make_unique<jitfusion::IfNode>(std::move(args)), @$, builder.GetSourceCode());
  }
|  IDENTIFIER "(" args ")" { $$ = WithLoc(std::make_unique<jitfusion::FunctionNode>(std::move($1), std::move($3)), @$, builder.GetSourceCode()); }
|  IDENTIFIER "(" ")" { $$ = WithLoc(std::make_unique<jitfusion::FunctionNode>(std::move($1), std::vector<std::unique_ptr<ExecNode>>{}), @$, builder.GetSourceCode());}
| term "in" term {
    auto node = std::make_unique<jitfusion::FunctionNode>("in", std::vector<std::unique_ptr<jitfusion::ExecNode>>());
    node->AppendArgs(std::move($1));
    node->AppendArgs(std::move($3));
    $$ = WithLoc(std::move(node), @$, builder.GetSourceCode());
}
| "switch" "(" args ")" { $$ = WithLoc(std::make_unique<jitfusion::SwitchNode>(std::move($3)), @$, builder.GetSourceCode()); }
;

when_block:
  conditional_head "{" block "}" when_tail {
    if (builder.IsExpressionMode()) {
      error(@1, "block-level conditionals are not allowed in expression mode");
      YYERROR;
    }
    std::vector<std::unique_ptr<jitfusion::ExecNode>> args;
    args.reserve(2 + $5.size());
    args.emplace_back(std::move($1));
    args.emplace_back(std::move($3));
    args.insert(args.end(), std::make_move_iterator($5.begin()), std::make_move_iterator($5.end()));
    $$ = WithLoc(std::make_unique<jitfusion::IfBlockNode>(std::move(args)), @$, builder.GetSourceCode());
  }
;

// Parse the condition before reducing so if() can share the same keyword.
conditional_head:
  "if" expr { $$ = std::move($2); }
| "when" expr { $$ = std::move($2); }
;

when_tail:
  elif_chain { $$ = std::move($1); }
| elif_chain "else" "{" block "}" {
    $$ = std::move($1);
    $$.emplace_back(std::move($4));
  }
;

elif_chain:
  %empty { $$ = std::vector<std::unique_ptr<jitfusion::ExecNode>>{}; }
| elif_chain "elif" expr "{" block "}" {
    $$ = std::move($1);
    $$.emplace_back(std::move($3));
    $$.emplace_back(std::move($5));
  }
;

block:
  { builder.EnterBlock(); } program { $$ = builder.LeaveBlock(); }
;

args:
  arg {
    $$ = std::vector<std::unique_ptr<jitfusion::ExecNode>>{};
    $$.emplace_back(std::move($1));
  }
| args "," arg {
    $1.emplace_back(std::move($3));
    $$ = std::move($1);
  }
;

arg:
  term { $$ = std::move($1); }
;

boolean:
  term "and" term { $$ = WithLoc(std::make_unique<jitfusion::BinaryOPNode>(jitfusion::BinaryOPType::kAnd, std::move($1), std::move($3)), @$, builder.GetSourceCode()); }
| term "or" term { $$ = WithLoc(std::make_unique<jitfusion::BinaryOPNode>(jitfusion::BinaryOPType::kOr, std::move($1), std::move($3)), @$, builder.GetSourceCode()); }

%%

void athena::Parser::error(const location_type &l, const std::string &m) {
  jitfusion::Diagnostic diag(jitfusion::Diagnostic::Level::kError, m,
                             jitfusion::SourceLocation{builder.GetSourceCode(), l.begin.line, l.begin.column,
                                                       l.end.line, l.end.column});
  builder.parser_error_message_ = diag.Render();
}
