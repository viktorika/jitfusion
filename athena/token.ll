%{
#include <charconv>
#include <iostream>
#include <limits>
#include <string>
#include <string_view>
#include <type_traits>
#include "llvm/ADT/APFloat.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/Support/ConvertUTF.h"
#include "llvm/Support/Error.h"
#include "parser.hh"
#include <cerrno>
#include <cstdlib>
#include <cstring>

namespace {

template <typename T>
T ParseIntegerLiteral(const char* text, size_t length, size_t suffix_length, const char* type,
                      const athena::location& loc) {
  const std::string_view literal(text, length);
  const auto digits = literal.substr(0, length - suffix_length);
  T value = 0;
  const auto result = std::from_chars(digits.data(), digits.data() + digits.size(), value);
  if (result.ec != std::errc{} || result.ptr != digits.data() + digits.size()) {
    throw athena::Parser::syntax_error(loc, "integer literal '" + std::string(literal) + "' is out of range for " + type);
  }

  return value;
}

athena::Parser::symbol_type MakeDefaultIntegerToken(const char* text, size_t length, const athena::location& loc) {
  const auto value = ParseIntegerLiteral<int64_t>(text, length, 0, "i64", loc);
  if (value <= std::numeric_limits<int32_t>::max()) {
    return athena::Parser::make_I32(static_cast<int32_t>(value), loc);
  }
  return athena::Parser::make_I64(value, loc);
}

template <typename T>
T ParseFloatingLiteral(const char* text, size_t length, size_t suffix_length, const athena::location& loc) {
  const std::string literal(text, length);
  const char* type = std::is_same_v<T, float> ? "f32" : "f64";
  const auto& semantics = std::is_same_v<T, float> ? llvm::APFloat::IEEEsingle() : llvm::APFloat::IEEEdouble();
  llvm::APFloat value(semantics);
  auto parsed = value.convertFromString(llvm::StringRef(text, length - suffix_length),
                                        llvm::APFloat::rmNearestTiesToEven);
  if (!parsed) {
    llvm::consumeError(parsed.takeError());
    throw athena::Parser::syntax_error(loc, "invalid floating-point literal '" + literal + "'");
  }
  // Nonzero subnormals are valid even when conversion reports underflow.
  if (!value.isFinite() || ((*parsed & llvm::APFloat::opUnderflow) != 0 && value.isZero())) {
    throw athena::Parser::syntax_error(loc, "floating-point literal '" + literal + "' is out of range for " + type);
  }
  if constexpr (std::is_same_v<T, float>) {
    return value.convertToFloat();
  } else {
    return value.convertToDouble();
  }
}

[[noreturn]] void ThrowStringEscapeError(const athena::location& literal_loc, size_t offset,
                                        const std::string& message) {
  auto start = literal_loc.begin;
  start.columns(static_cast<int>(offset + 1));
  athena::location escape_loc(start);
  escape_loc.columns(2);
  throw athena::Parser::syntax_error(escape_loc, message);
}

void AppendStringEscape(std::string& value, std::string_view body, size_t& pos, const athena::location& loc) {
  const size_t offset = pos++;
  const char escape = body[pos++];
  constexpr std::string_view kSimpleEscapes = "\\\"'?abfnrtv";
  constexpr std::string_view kSimpleValues = "\\\"'?\a\b\f\n\r\t\v";
  const auto simple = kSimpleEscapes.find(escape);
  if (simple != std::string_view::npos) {
    value.push_back(kSimpleValues[simple]);
    return;
  }

  if (escape == 'u' || escape == 'U') {
    const size_t width = escape == 'u' ? 4 : 8;
    const auto digits = body.substr(pos, width);
    unsigned code_point = 0;
    const auto end = digits.data() + digits.size();
    const auto parsed = std::from_chars(digits.data(), end, code_point, 16);
    char encoded[UNI_MAX_UTF8_BYTES_PER_CODE_POINT];
    char* encoded_end = encoded;
    if (digits.size() != width || parsed.ec != std::errc{} || parsed.ptr != end ||
        !llvm::ConvertCodePointToUTF8(code_point, encoded_end)) {
      ThrowStringEscapeError(loc, offset, "invalid Unicode escape in string literal");
    }
    value.append(encoded, encoded_end);
    pos += width;
    return;
  }

  const bool is_hex = escape == 'x';
  if (!is_hex && (escape < '0' || escape > '7')) {
    ThrowStringEscapeError(loc, offset, "unknown escape sequence '\\" + std::string(1, escape) + "'");
  }
  if (!is_hex) {
    --pos;
  }
  const auto digits = is_hex ? body.substr(pos) : body.substr(pos, 3);
  unsigned char byte = 0;
  const auto parsed = std::from_chars(digits.data(), digits.data() + digits.size(), byte, is_hex ? 16 : 8);
  if (parsed.ec == std::errc::invalid_argument) {
    ThrowStringEscapeError(loc, offset, "hexadecimal escape requires at least one digit");
  }
  if (parsed.ec == std::errc::result_out_of_range) {
    ThrowStringEscapeError(loc, offset, "numeric escape is out of range for one byte");
  }
  value.push_back(static_cast<char>(byte));
  pos += static_cast<size_t>(parsed.ptr - digits.data());
}

std::string DecodeStringLiteral(std::string_view literal, const athena::location& loc) {
  const auto body = literal.substr(1, literal.size() - 2);
  std::string value;
  value.reserve(body.size());
  for (size_t pos = 0; pos < body.size();) {
    if (body[pos] == '\\') {
      AppendStringEscape(value, body, pos, loc);
    } else {
      value.push_back(body[pos++]);
    }
  }
  return value;
}

}  // namespace
%}

%option prefix="athena_"
%option reentrant

%{
#if defined __clang__
# define CLANG_VERSION (__clang_major__ * 100 + __clang_minor__)
#endif

// Clang and ICC like to pretend they are GCC.
#if defined __GNUC__ && !defined __clang__ && !defined __ICC
# define GCC_VERSION (__GNUC__ * 100 + __GNUC_MINOR__)
#endif

// Pacify warnings in yy_init_buffer (observed with Flex 2.6.4)
// and GCC 6.4.0, 7.3.0 with -O3.
#if defined GCC_VERSION && 600 <= GCC_VERSION
# pragma GCC diagnostic ignored "-Wnull-dereference"
#endif

// This example uses Flex's C back end, yet compiles it as C++.
// So expect warnings about C style casts and NULL.
#if defined CLANG_VERSION && 500 <= CLANG_VERSION
# pragma clang diagnostic ignored "-Wold-style-cast"
# pragma clang diagnostic ignored "-Wzero-as-null-pointer-constant"
#elif defined GCC_VERSION && 407 <= GCC_VERSION
# pragma GCC diagnostic ignored "-Wold-style-cast"
# pragma GCC diagnostic ignored "-Wzero-as-null-pointer-constant"
#endif

#define FLEX_VERSION (YY_FLEX_MAJOR_VERSION * 100 + YY_FLEX_MINOR_VERSION)

// Old versions of Flex (2.5.35) generate an incomplete documentation comment.
//
//  In file included from src/scan-code-c.c:3:
//  src/scan-code.c:2198:21: error: empty paragraph passed to '@param' command
//        [-Werror,-Wdocumentation]
//   * @param line_number
//     ~~~~~~~~~~~~~~~~~^
//  1 error generated.
#if FLEX_VERSION < 206 && defined CLANG_VERSION
# pragma clang diagnostic ignored "-Wdocumentation"
#endif

// Old versions of Flex (2.5.35) use 'register'.  Warnings introduced in
// GCC 7 and Clang 6.
#if FLEX_VERSION < 206
# if defined CLANG_VERSION && 600 <= CLANG_VERSION
#  pragma clang diagnostic ignored "-Wdeprecated-register"
# elif defined GCC_VERSION && 700 <= GCC_VERSION
#  pragma GCC diagnostic ignored "-Wregister"
# endif
#endif

#if FLEX_VERSION <= 206
# if defined CLANG_VERSION
#  pragma clang diagnostic ignored "-Wconversion"
#  pragma clang diagnostic ignored "-Wdocumentation"
#  pragma clang diagnostic ignored "-Wshorten-64-to-32"
#  pragma clang diagnostic ignored "-Wsign-conversion"
#  pragma clang diagnostic ignored "-Wsign-compare"
# elif defined GCC_VERSION
#  pragma GCC diagnostic ignored "-Wconversion"
#  pragma GCC diagnostic ignored "-Wsign-conversion"
# endif
#endif

// Flex 2.6.4, GCC 9
// warning: useless cast to type 'int' [-Wuseless-cast]
// 1361 |   YY_CURRENT_BUFFER_LVALUE->yy_buf_size = (int) (new_size - 2);
//      |                                                 ^
#if defined GCC_VERSION && 900 <= GCC_VERSION
# pragma GCC diagnostic ignored "-Wuseless-cast"
#endif
%}

%option noyywrap nounput noinput batch nodefault

%x RAW_STRING

id       [a-zA-Z][a-zA-Z_0-9]*
int      [0-9]+
exponent [eE][+-]?[0-9]+
fraction ([0-9]+\.[0-9]*|[0-9]*\.[0-9]+)
float    ({fraction}{exponent}?|{int}{exponent})
blank    [ \t\r]
raw_delimiter [-a-zA-Z0-9_{}\[\]#<>%:;.?*+/^&|~!=,\"']{0,16}

%{
  // Code run each time a pattern is matched.
  # define YY_USER_ACTION  loc.columns (yyleng);
%}
%%
%{
  // A handy shortcut to the location held by the Parser.
  athena::location& loc = builder.GetLocation();
  std::string raw_terminator;
  std::string raw_value;
  // Code run each time yylex is called.
  loc.step ();
%}
{blank}+   loc.step ();
\n+        loc.lines (yyleng); loc.step ();

"//"[^\n]*                    loc.step ();
"/*"([^*]|\*+[^*/])*\*+"/"   {
                                size_t last_line_begin = 0;
                                for (size_t i = 0; i < yyleng; ++i) {
                                  if (yytext[i] == '\n') {
                                    loc.lines(1);
                                    last_line_begin = i + 1;
                                  }
                                }
                                if (last_line_begin != 0) {
                                  loc.columns(yyleng - last_line_begin);
                                }
                                loc.step();
                              }
"/*"                          throw athena::Parser::syntax_error(loc, "unterminated block comment");

"let"         return  athena::Parser::make_LET                         (loc);
"when"        return  athena::Parser::make_WHEN                        (loc);
"if"          return  athena::Parser::make_IF                          (loc);
"elif"        return  athena::Parser::make_ELIF                        (loc);
"else"        return  athena::Parser::make_ELSE                        (loc);
"switch"      return  athena::Parser::make_SWITCH                      (loc);
"{"           return  athena::Parser::make_LBRACE                      (loc);
"}"           return  athena::Parser::make_RBRACE                      (loc);
";"           return  athena::Parser::make_SEMI                        (loc);

"in"          return  athena::Parser::make_IN                          (loc);
(not|!)       return  athena::Parser::make_NOT                         (loc);
(and|&&)      return  athena::Parser::make_AND                         (loc);
(or|\|\|)     return  athena::Parser::make_OR                          (loc);
"true"        return  athena::Parser::make_TRUE                        (loc);
"false"       return  athena::Parser::make_FALSE                       (loc);
"-"           return  athena::Parser::make_MINUS                       (loc);
"+"           return  athena::Parser::make_PLUS                        (loc);
"*"           return  athena::Parser::make_STAR                        (loc);
"/"           return  athena::Parser::make_SLASH                       (loc);
"("           return  athena::Parser::make_LPAREN                      (loc);
")"           return  athena::Parser::make_RPAREN                      (loc);
"%"           return  athena::Parser::make_MODOLO                      (loc);
"|"           return  athena::Parser::make_BITWISE_OR                  (loc);
"^"           return  athena::Parser::make_BITWISE_XOR                 (loc);
"&"           return  athena::Parser::make_BITWISE_AND                 (loc);
"~"           return  athena::Parser::make_BITWISE_NOT                 (loc);
"=="          return  athena::Parser::make_EQUAL                       (loc);
"="           return  athena::Parser::make_ASSIGNMENT                  (loc);
(!=|<>)       return  athena::Parser::make_NOT_EQUAL                   (loc);
"<"           return  athena::Parser::make_LESS_THAN                   (loc);
"<="          return  athena::Parser::make_LESS_THAN_OR_EQUAL_TO       (loc);
">"           return  athena::Parser::make_GREATER_THAN                (loc);
">="          return  athena::Parser::make_GREATER_THAN_OR_EQUAL_TO    (loc);
","           return  athena::Parser::make_COMMA                       (loc);
"["           return  athena::Parser::make_LBRACKET                    (loc);
"]"           return  athena::Parser::make_RBRACKET                    (loc);
"<<"          return  athena::Parser::make_BITWISE_LEFT                (loc);
">>"          return  athena::Parser::make_BITWISE_RIGHT               (loc);

"entry_arg"   return  athena::Parser::make_ENTRY_ARG   (loc);
"exec_ctx"    return  athena::Parser::make_EXEC_CTX    (loc);
"output"      return  athena::Parser::make_OUTPUT        (loc);

{id}       return  athena::Parser::make_IDENTIFIER (std::string(yytext), loc);

{int}      return MakeDefaultIntegerToken(yytext, yyleng, loc);
{int}"u8"  return athena::Parser::make_U8(ParseIntegerLiteral<uint8_t>(yytext, yyleng, 2, "u8", loc), loc);
{int}"u16" return athena::Parser::make_U16(ParseIntegerLiteral<uint16_t>(yytext, yyleng, 3, "u16", loc), loc);
{int}"u32" return athena::Parser::make_U32(ParseIntegerLiteral<uint32_t>(yytext, yyleng, 3, "u32", loc), loc);
{int}"u64" return athena::Parser::make_U64(ParseIntegerLiteral<uint64_t>(yytext, yyleng, 3, "u64", loc), loc);
{int}"i8"  return athena::Parser::make_I8(ParseIntegerLiteral<int8_t>(yytext, yyleng, 2, "i8", loc), loc);
{int}"i16" return athena::Parser::make_I16(ParseIntegerLiteral<int16_t>(yytext, yyleng, 3, "i16", loc), loc);
{int}"i32" return athena::Parser::make_I32(ParseIntegerLiteral<int32_t>(yytext, yyleng, 3, "i32", loc), loc);
{int}"i64" return athena::Parser::make_I64(ParseIntegerLiteral<int64_t>(yytext, yyleng, 3, "i64", loc), loc);

{float}       return athena::Parser::make_F64(ParseFloatingLiteral<double>(yytext, yyleng, 0, loc), loc);
{float}"f32"  return athena::Parser::make_F32(ParseFloatingLiteral<float>(yytext, yyleng, 3, loc), loc);
{float}"f64"  return athena::Parser::make_F64(ParseFloatingLiteral<double>(yytext, yyleng, 3, loc), loc);
{int}"f32"    return athena::Parser::make_F32(ParseFloatingLiteral<float>(yytext, yyleng, 3, loc), loc);
{int}"f64"    return athena::Parser::make_F64(ParseFloatingLiteral<double>(yytext, yyleng, 3, loc), loc);


\"([^\\\"\r\n]|\\[^\r\n])*\" |
\'([^\\\'\r\n]|\\[^\r\n])*\' {
  return athena::Parser::make_STRING(DecodeStringLiteral({yytext, yyleng}, loc), loc);
}

\"|\'      throw athena::Parser::syntax_error(loc, "unterminated string literal");

R\"{raw_delimiter}\( {
  raw_terminator = ')';
  raw_terminator.append(yytext + 2, yyleng - 3);
  raw_terminator.push_back('"');
  BEGIN(RAW_STRING);
}
R\"        throw athena::Parser::syntax_error(loc, "invalid raw string delimiter");

<RAW_STRING>[^)\n]+ { raw_value.append(yytext, yyleng); }
<RAW_STRING>\n      { raw_value.push_back('\n'); loc.lines(1); }
<RAW_STRING>\){raw_delimiter}\"? {
  // Keep only the matching terminator or the first ')' of a failed match.
  const bool closes = std::string_view(yytext, yyleng).substr(0, raw_terminator.size()) == raw_terminator;
  const auto consumed = closes ? raw_terminator.size() : 1;
  loc.columns(-static_cast<int>(yyleng - consumed));
  yyless(consumed);
  if (closes) {
    BEGIN(INITIAL);
    return athena::Parser::make_STRING(std::move(raw_value), loc);
  }
  raw_value.push_back(')');
}
<RAW_STRING><<EOF>> {
  BEGIN(INITIAL);
  throw athena::Parser::syntax_error(loc, "unterminated raw string literal");
}

.          {
             const auto byte = static_cast<unsigned char>(yytext[0]);
             if (byte >= 0x20 && byte <= 0x7e) {
               throw athena::Parser::syntax_error(loc, "invalid character '" + std::string(yytext, yyleng) + "'");
             }
             const char* hex = "0123456789abcdef";
             const std::string encoded{hex[byte >> 4], hex[byte & 0x0f]};
             throw athena::Parser::syntax_error(loc, "invalid character (byte 0x" + encoded + ")");
           }

<<EOF>>    return  athena::Parser::make_YYEOF (loc);
%%

jitfusion::Status athena::ProgramAstBuilder::Scan(const std::string &code) {
  yyscan_t scanner = nullptr;
  if (yylex_init(&scanner) != 0) {
    return jitfusion::Status::RuntimeError("failed to initialize lexer");
  }
  auto *buffer = yy_scan_bytes(code.data(), code.size(), scanner);
  athena::Parser parser(scanner, *this);
  int res = parser();
  yy_delete_buffer(buffer, scanner);
  yylex_destroy(scanner);
  if (res != 0) {
    return jitfusion::Status::ParseError(parser_error_message_);
  }
  return jitfusion::Status::OK();
}
