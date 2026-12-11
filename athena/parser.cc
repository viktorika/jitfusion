// A Bison parser, made by GNU Bison 3.8.2.45-25b3d-dirty.

// Skeleton implementation for Bison LALR(1) parsers in C++

// Copyright (C) 2002-2015, 2018-2022 Free Software Foundation, Inc.

// This program is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.

// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.

// You should have received a copy of the GNU General Public License
// along with this program.  If not, see <https://www.gnu.org/licenses/>.

// As a special exception, you may create a larger work that contains
// part or all of the Bison parser skeleton and distribute that work
// under terms of your choice, so long as that work isn't itself a
// parser generator using the skeleton or a modified version thereof
// as a parser skeleton.  Alternatively, if you modify or redistribute
// the parser skeleton itself, you may (at your option) remove this
// special exception, which will cause the skeleton and the resulting
// Bison output files to be licensed under the GNU General Public
// License without this special exception.

// This special exception was added by the Free Software Foundation in
// version 2.2 of Bison.

// DO NOT RELY ON FEATURES THAT ARE NOT DOCUMENTED in the manual,
// especially those whose name start with YY_ or yy_.  They are
// private implementation details that can be changed or removed.





#include "parser.hh"


// Unqualified %code blocks.
#line 46 "parser.yy"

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

#line 78 "parser.cc"


#ifndef YY_
# if defined YYENABLE_NLS && YYENABLE_NLS
#  if ENABLE_NLS
#   include <libintl.h> // FIXME: INFRINGES ON USER NAME SPACE.
#   define YY_(msgid) dgettext ("bison-runtime", msgid)
#  endif
# endif
# ifndef YY_
#  define YY_(msgid) msgid
# endif
#endif


// Whether we are compiled with exception support.
#ifndef YY_EXCEPTIONS
# if defined __GNUC__ && !defined __EXCEPTIONS
#  define YY_EXCEPTIONS 0
# else
#  define YY_EXCEPTIONS 1
# endif
#endif

#define YYRHSLOC(Rhs, K) ((Rhs)[K].location)
/* YYLLOC_DEFAULT -- Set CURRENT to span from RHS[1] to RHS[N].
   If N is 0, then set CURRENT to the empty location which ends
   the previous symbol: RHS[0] (always defined).  */

# ifndef YYLLOC_DEFAULT
#  define YYLLOC_DEFAULT(Current, Rhs, N)                               \
    do                                                                  \
      if (N)                                                            \
        {                                                               \
          (Current).begin  = YYRHSLOC (Rhs, 1).begin;                   \
          (Current).end    = YYRHSLOC (Rhs, N).end;                     \
        }                                                               \
      else                                                              \
        {                                                               \
          (Current).begin = (Current).end = YYRHSLOC (Rhs, 0).end;      \
        }                                                               \
    while (false)
# endif


// Enable debugging if requested.
#if YYDEBUG

// A pseudo ostream that takes yydebug_ into account.
# define YYCDEBUG if (yydebug_) (*yycdebug_)

# define YY_SYMBOL_PRINT(Title, Symbol)         \
  do {                                          \
    if (yydebug_)                               \
    {                                           \
      *yycdebug_ << Title << ' ';               \
      yy_print_ (*yycdebug_, Symbol);           \
      *yycdebug_ << '\n';                       \
    }                                           \
  } while (false)

# define YY_REDUCE_PRINT(Rule)          \
  do {                                  \
    if (yydebug_)                       \
      yy_reduce_print_ (Rule);          \
  } while (false)

# define YY_STACK_PRINT()               \
  do {                                  \
    if (yydebug_)                       \
      yy_stack_print_ ();                \
  } while (false)

#else // !YYDEBUG

# define YYCDEBUG if (false) std::cerr
# define YY_SYMBOL_PRINT(Title, Symbol)  YY_USE (Symbol)
# define YY_REDUCE_PRINT(Rule)           static_cast<void> (0)
# define YY_STACK_PRINT()                static_cast<void> (0)

#endif // !YYDEBUG

#define yyerrok         (yyerrstatus_ = 0)
#define yyclearin       (yyla.clear ())

#define YYACCEPT        goto yyacceptlab
#define YYABORT         goto yyabortlab
#define YYERROR         goto yyerrorlab
#define YYRECOVERING()  (!!yyerrstatus_)

#line 10 "parser.yy"
namespace athena {
#line 171 "parser.cc"

  /// Build a parser object.
  Parser::Parser (yyscan_t scanner_yyarg, ProgramAstBuilder &builder_yyarg)
#if YYDEBUG
    : yydebug_ (false),
      yycdebug_ (&std::cerr),
#else
    :
#endif
      yy_lac_established_ (false),
      scanner (scanner_yyarg),
      builder (builder_yyarg)
  {}

  Parser::~Parser ()
  {}

  Parser::syntax_error::~syntax_error () YY_NOEXCEPT YY_NOTHROW
  {}

  /*---------.
  | symbol.  |
  `---------*/



  // by_state.
  Parser::by_state::by_state () YY_NOEXCEPT
    : state (empty_state)
  {}

  Parser::by_state::by_state (const by_state& that) YY_NOEXCEPT
    : state (that.state)
  {}

  void
  Parser::by_state::clear () YY_NOEXCEPT
  {
    state = empty_state;
  }

  void
  Parser::by_state::move (by_state& that)
  {
    state = that.state;
    that.clear ();
  }

  Parser::by_state::by_state (state_type s) YY_NOEXCEPT
    : state (s)
  {}

  Parser::symbol_kind_type
  Parser::by_state::kind () const YY_NOEXCEPT
  {
    if (state == empty_state)
      return symbol_kind::S_YYEMPTY;
    else
      return YY_CAST (symbol_kind_type, yystos_[+state]);
  }

  Parser::stack_symbol_type::stack_symbol_type () YY_NOEXCEPT
  {}

  Parser::stack_symbol_type::stack_symbol_type (YY_RVREF (stack_symbol_type) that)
    : super_type (YY_MOVE (that.state), YY_MOVE (that.location))
  {
    switch (that.kind ())
    {
      case symbol_kind::S_statement: // statement
        value.YY_MOVE_OR_COPY< Statement > (YY_MOVE (that.value));
        break;

      case symbol_kind::S_F64: // "double"
        value.YY_MOVE_OR_COPY< double > (YY_MOVE (that.value));
        break;

      case symbol_kind::S_F32: // "float"
        value.YY_MOVE_OR_COPY< float > (YY_MOVE (that.value));
        break;

      case symbol_kind::S_I16: // "int16"
        value.YY_MOVE_OR_COPY< int16_t > (YY_MOVE (that.value));
        break;

      case symbol_kind::S_I32: // "int32"
        value.YY_MOVE_OR_COPY< int32_t > (YY_MOVE (that.value));
        break;

      case symbol_kind::S_I64: // "int64"
        value.YY_MOVE_OR_COPY< int64_t > (YY_MOVE (that.value));
        break;

      case symbol_kind::S_I8: // "int8"
        value.YY_MOVE_OR_COPY< int8_t > (YY_MOVE (that.value));
        break;

      case symbol_kind::S_list_elements: // list_elements
        value.YY_MOVE_OR_COPY< jitfusion::ConstantListValueType > (YY_MOVE (that.value));
        break;

      case symbol_kind::S_numeric_literal: // numeric_literal
      case symbol_kind::S_numeric_element: // numeric_element
      case symbol_kind::S_list_element: // list_element
        value.YY_MOVE_OR_COPY< jitfusion::ConstantValueType > (YY_MOVE (that.value));
        break;

      case symbol_kind::S_IDENTIFIER: // "identifier"
      case symbol_kind::S_STRING: // "string"
        value.YY_MOVE_OR_COPY< std::string > (YY_MOVE (that.value));
        break;

      case symbol_kind::S_expr: // expr
      case symbol_kind::S_term: // term
      case symbol_kind::S_literal: // literal
      case symbol_kind::S_list: // list
      case symbol_kind::S_function: // function
      case symbol_kind::S_infix_function: // infix_function
      case symbol_kind::S_named_function: // named_function
      case symbol_kind::S_when_block: // when_block
      case symbol_kind::S_block: // block
      case symbol_kind::S_arg: // arg
      case symbol_kind::S_boolean: // boolean
        value.YY_MOVE_OR_COPY< std::unique_ptr<jitfusion::ExecNode> > (YY_MOVE (that.value));
        break;

      case symbol_kind::S_when_tail: // when_tail
      case symbol_kind::S_elif_chain: // elif_chain
      case symbol_kind::S_args: // args
        value.YY_MOVE_OR_COPY< std::vector<std::unique_ptr<jitfusion::ExecNode>> > (YY_MOVE (that.value));
        break;

      case symbol_kind::S_U16: // "uint16"
        value.YY_MOVE_OR_COPY< uint16_t > (YY_MOVE (that.value));
        break;

      case symbol_kind::S_U32: // "uint32"
        value.YY_MOVE_OR_COPY< uint32_t > (YY_MOVE (that.value));
        break;

      case symbol_kind::S_U64: // "uint64"
        value.YY_MOVE_OR_COPY< uint64_t > (YY_MOVE (that.value));
        break;

      case symbol_kind::S_U8: // "uint8"
        value.YY_MOVE_OR_COPY< uint8_t > (YY_MOVE (that.value));
        break;

      case symbol_kind::S_program: // program
        value.YY_MOVE_OR_COPY< void* > (YY_MOVE (that.value));
        break;

      default:
        break;
    }

#if 201103L <= YY_CPLUSPLUS
    // that is emptied.
    that.state = empty_state;
#endif
  }

  Parser::stack_symbol_type::stack_symbol_type (state_type s, YY_MOVE_REF (symbol_type) that)
    : super_type (s, YY_MOVE (that.location))
  {
    switch (that.kind ())
    {
      case symbol_kind::S_statement: // statement
        value.move< Statement > (YY_MOVE (that.value));
        break;

      case symbol_kind::S_F64: // "double"
        value.move< double > (YY_MOVE (that.value));
        break;

      case symbol_kind::S_F32: // "float"
        value.move< float > (YY_MOVE (that.value));
        break;

      case symbol_kind::S_I16: // "int16"
        value.move< int16_t > (YY_MOVE (that.value));
        break;

      case symbol_kind::S_I32: // "int32"
        value.move< int32_t > (YY_MOVE (that.value));
        break;

      case symbol_kind::S_I64: // "int64"
        value.move< int64_t > (YY_MOVE (that.value));
        break;

      case symbol_kind::S_I8: // "int8"
        value.move< int8_t > (YY_MOVE (that.value));
        break;

      case symbol_kind::S_list_elements: // list_elements
        value.move< jitfusion::ConstantListValueType > (YY_MOVE (that.value));
        break;

      case symbol_kind::S_numeric_literal: // numeric_literal
      case symbol_kind::S_numeric_element: // numeric_element
      case symbol_kind::S_list_element: // list_element
        value.move< jitfusion::ConstantValueType > (YY_MOVE (that.value));
        break;

      case symbol_kind::S_IDENTIFIER: // "identifier"
      case symbol_kind::S_STRING: // "string"
        value.move< std::string > (YY_MOVE (that.value));
        break;

      case symbol_kind::S_expr: // expr
      case symbol_kind::S_term: // term
      case symbol_kind::S_literal: // literal
      case symbol_kind::S_list: // list
      case symbol_kind::S_function: // function
      case symbol_kind::S_infix_function: // infix_function
      case symbol_kind::S_named_function: // named_function
      case symbol_kind::S_when_block: // when_block
      case symbol_kind::S_block: // block
      case symbol_kind::S_arg: // arg
      case symbol_kind::S_boolean: // boolean
        value.move< std::unique_ptr<jitfusion::ExecNode> > (YY_MOVE (that.value));
        break;

      case symbol_kind::S_when_tail: // when_tail
      case symbol_kind::S_elif_chain: // elif_chain
      case symbol_kind::S_args: // args
        value.move< std::vector<std::unique_ptr<jitfusion::ExecNode>> > (YY_MOVE (that.value));
        break;

      case symbol_kind::S_U16: // "uint16"
        value.move< uint16_t > (YY_MOVE (that.value));
        break;

      case symbol_kind::S_U32: // "uint32"
        value.move< uint32_t > (YY_MOVE (that.value));
        break;

      case symbol_kind::S_U64: // "uint64"
        value.move< uint64_t > (YY_MOVE (that.value));
        break;

      case symbol_kind::S_U8: // "uint8"
        value.move< uint8_t > (YY_MOVE (that.value));
        break;

      case symbol_kind::S_program: // program
        value.move< void* > (YY_MOVE (that.value));
        break;

      default:
        break;
    }

    // that is emptied.
    that.kind_ = symbol_kind::S_YYEMPTY;
  }

#if YY_CPLUSPLUS < 201103L
  Parser::stack_symbol_type&
  Parser::stack_symbol_type::operator= (const stack_symbol_type& that)
  {
    state = that.state;
    switch (that.kind ())
    {
      case symbol_kind::S_statement: // statement
        value.copy< Statement > (that.value);
        break;

      case symbol_kind::S_F64: // "double"
        value.copy< double > (that.value);
        break;

      case symbol_kind::S_F32: // "float"
        value.copy< float > (that.value);
        break;

      case symbol_kind::S_I16: // "int16"
        value.copy< int16_t > (that.value);
        break;

      case symbol_kind::S_I32: // "int32"
        value.copy< int32_t > (that.value);
        break;

      case symbol_kind::S_I64: // "int64"
        value.copy< int64_t > (that.value);
        break;

      case symbol_kind::S_I8: // "int8"
        value.copy< int8_t > (that.value);
        break;

      case symbol_kind::S_list_elements: // list_elements
        value.copy< jitfusion::ConstantListValueType > (that.value);
        break;

      case symbol_kind::S_numeric_literal: // numeric_literal
      case symbol_kind::S_numeric_element: // numeric_element
      case symbol_kind::S_list_element: // list_element
        value.copy< jitfusion::ConstantValueType > (that.value);
        break;

      case symbol_kind::S_IDENTIFIER: // "identifier"
      case symbol_kind::S_STRING: // "string"
        value.copy< std::string > (that.value);
        break;

      case symbol_kind::S_expr: // expr
      case symbol_kind::S_term: // term
      case symbol_kind::S_literal: // literal
      case symbol_kind::S_list: // list
      case symbol_kind::S_function: // function
      case symbol_kind::S_infix_function: // infix_function
      case symbol_kind::S_named_function: // named_function
      case symbol_kind::S_when_block: // when_block
      case symbol_kind::S_block: // block
      case symbol_kind::S_arg: // arg
      case symbol_kind::S_boolean: // boolean
        value.copy< std::unique_ptr<jitfusion::ExecNode> > (that.value);
        break;

      case symbol_kind::S_when_tail: // when_tail
      case symbol_kind::S_elif_chain: // elif_chain
      case symbol_kind::S_args: // args
        value.copy< std::vector<std::unique_ptr<jitfusion::ExecNode>> > (that.value);
        break;

      case symbol_kind::S_U16: // "uint16"
        value.copy< uint16_t > (that.value);
        break;

      case symbol_kind::S_U32: // "uint32"
        value.copy< uint32_t > (that.value);
        break;

      case symbol_kind::S_U64: // "uint64"
        value.copy< uint64_t > (that.value);
        break;

      case symbol_kind::S_U8: // "uint8"
        value.copy< uint8_t > (that.value);
        break;

      case symbol_kind::S_program: // program
        value.copy< void* > (that.value);
        break;

      default:
        break;
    }

    location = that.location;
    return *this;
  }

  Parser::stack_symbol_type&
  Parser::stack_symbol_type::operator= (stack_symbol_type& that)
  {
    state = that.state;
    switch (that.kind ())
    {
      case symbol_kind::S_statement: // statement
        value.move< Statement > (that.value);
        break;

      case symbol_kind::S_F64: // "double"
        value.move< double > (that.value);
        break;

      case symbol_kind::S_F32: // "float"
        value.move< float > (that.value);
        break;

      case symbol_kind::S_I16: // "int16"
        value.move< int16_t > (that.value);
        break;

      case symbol_kind::S_I32: // "int32"
        value.move< int32_t > (that.value);
        break;

      case symbol_kind::S_I64: // "int64"
        value.move< int64_t > (that.value);
        break;

      case symbol_kind::S_I8: // "int8"
        value.move< int8_t > (that.value);
        break;

      case symbol_kind::S_list_elements: // list_elements
        value.move< jitfusion::ConstantListValueType > (that.value);
        break;

      case symbol_kind::S_numeric_literal: // numeric_literal
      case symbol_kind::S_numeric_element: // numeric_element
      case symbol_kind::S_list_element: // list_element
        value.move< jitfusion::ConstantValueType > (that.value);
        break;

      case symbol_kind::S_IDENTIFIER: // "identifier"
      case symbol_kind::S_STRING: // "string"
        value.move< std::string > (that.value);
        break;

      case symbol_kind::S_expr: // expr
      case symbol_kind::S_term: // term
      case symbol_kind::S_literal: // literal
      case symbol_kind::S_list: // list
      case symbol_kind::S_function: // function
      case symbol_kind::S_infix_function: // infix_function
      case symbol_kind::S_named_function: // named_function
      case symbol_kind::S_when_block: // when_block
      case symbol_kind::S_block: // block
      case symbol_kind::S_arg: // arg
      case symbol_kind::S_boolean: // boolean
        value.move< std::unique_ptr<jitfusion::ExecNode> > (that.value);
        break;

      case symbol_kind::S_when_tail: // when_tail
      case symbol_kind::S_elif_chain: // elif_chain
      case symbol_kind::S_args: // args
        value.move< std::vector<std::unique_ptr<jitfusion::ExecNode>> > (that.value);
        break;

      case symbol_kind::S_U16: // "uint16"
        value.move< uint16_t > (that.value);
        break;

      case symbol_kind::S_U32: // "uint32"
        value.move< uint32_t > (that.value);
        break;

      case symbol_kind::S_U64: // "uint64"
        value.move< uint64_t > (that.value);
        break;

      case symbol_kind::S_U8: // "uint8"
        value.move< uint8_t > (that.value);
        break;

      case symbol_kind::S_program: // program
        value.move< void* > (that.value);
        break;

      default:
        break;
    }

    location = that.location;
    // that is emptied.
    that.state = empty_state;
    return *this;
  }
#endif

  template <typename Base>
  void
  Parser::yy_destroy_ (const char* yymsg, basic_symbol<Base>& yysym) const
  {
    if (yymsg)
      YY_SYMBOL_PRINT (yymsg, yysym);
  }

#if YYDEBUG
  template <typename Base>
  void
  Parser::yy_print_ (std::ostream& yyo, const basic_symbol<Base>& yysym) const
  {
    std::ostream& yyoutput = yyo;
    YY_USE (yyoutput);
    if (yysym.empty ())
      yyo << "empty symbol";
    else
      {
        symbol_kind_type yykind = yysym.kind ();
        yyo << (yykind < YYNTOKENS ? "token" : "nterm")
            << ' ' << yysym.name () << " ("
            << yysym.location << ": ";
        YY_USE (yykind);
        yyo << ')';
      }
  }
#endif

  void
  Parser::yypush_ (const char* m, YY_MOVE_REF (stack_symbol_type) sym)
  {
    if (m)
      YY_SYMBOL_PRINT (m, sym);
    yystack_.push (YY_MOVE (sym));
  }

  void
  Parser::yypush_ (const char* m, state_type s, YY_MOVE_REF (symbol_type) sym)
  {
#if 201103L <= YY_CPLUSPLUS
    yypush_ (m, stack_symbol_type (s, std::move (sym)));
#else
    stack_symbol_type ss (s, sym);
    yypush_ (m, ss);
#endif
  }

  void
  Parser::yypop_ (int n) YY_NOEXCEPT
  {
    yystack_.pop (n);
  }

#if YYDEBUG
  std::ostream&
  Parser::debug_stream () const
  {
    return *yycdebug_;
  }

  void
  Parser::set_debug_stream (std::ostream& o)
  {
    yycdebug_ = &o;
  }


  Parser::debug_level_type
  Parser::debug_level () const
  {
    return yydebug_;
  }

  void
  Parser::set_debug_level (debug_level_type l)
  {
    yydebug_ = l;
  }
#endif // YYDEBUG

  Parser::state_type
  Parser::yy_lr_goto_state_ (state_type yystate, int yysym)
  {
    int yyr = yypgoto_[yysym - YYNTOKENS] + yystate;
    if (0 <= yyr && yyr <= yylast_ && yycheck_[yyr] == yystate)
      return yytable_[yyr];
    else
      return yydefgoto_[yysym - YYNTOKENS];
  }

  bool
  Parser::yy_pact_value_is_default_ (int yyvalue) YY_NOEXCEPT
  {
    return yyvalue == yypact_ninf_;
  }

  bool
  Parser::yy_table_value_is_error_ (int yyvalue) YY_NOEXCEPT
  {
    return yyvalue == yytable_ninf_;
  }

  int
  Parser::operator() ()
  {
    return parse ();
  }

  int
  Parser::parse ()
  {
    int yyn;
    /// Length of the RHS of the rule being reduced.
    int yylen = 0;

    // Error handling.
    int yynerrs_ YY_ATTRIBUTE_UNUSED = 0;
    int yyerrstatus_ = 0;

    /// The lookahead symbol.
    symbol_type yyla;

    /// The locations where the error started and ended.
    stack_symbol_type yyerror_range[3];

    /// The return value of parse ().
    int yyresult;

    // Discard the LAC context in case there still is one left from a
    // previous invocation.
    yy_lac_discard_ ("init");

#if YY_EXCEPTIONS
    try
#endif // YY_EXCEPTIONS
      {
    YYCDEBUG << "Starting parse\n";


    /* Initialize the stack.  The initial state will be set in
       yynewstate, since the latter expects the semantical and the
       location values to have been already stored, initialize these
       stacks with a primary value.  */
    yystack_.clear ();
    yypush_ (YY_NULLPTR, 0, YY_MOVE (yyla));

  /*-----------------------------------------------.
  | yynewstate -- push a new symbol on the stack.  |
  `-----------------------------------------------*/
  yynewstate:
    YYCDEBUG << "Entering state " << int (yystack_[0].state) << '\n';
    YY_STACK_PRINT ();

    // Accept?
    if (yystack_[0].state == yyfinal_)
      YYACCEPT;

    goto yybackup;


  /*-----------.
  | yybackup.  |
  `-----------*/
  yybackup:
    // Try to take a decision without lookahead.
    yyn = yypact_[+yystack_[0].state];
    if (yy_pact_value_is_default_ (yyn))
      goto yydefault;

    // Read a lookahead token.
    if (yyla.empty ())
      {
        YYCDEBUG << "Reading a token\n";
#if YY_EXCEPTIONS
        try
#endif // YY_EXCEPTIONS
          {
            symbol_type yylookahead (yylex (scanner, builder));
            yyla.move (yylookahead);
          }
#if YY_EXCEPTIONS
        catch (const syntax_error& yyexc)
          {
            YYCDEBUG << "Caught exception: " << yyexc.what() << '\n';
            error (yyexc);
            goto yyerrlab1;
          }
#endif // YY_EXCEPTIONS
      }
    YY_SYMBOL_PRINT ("Next token is", yyla);

    if (yyla.kind () == symbol_kind::S_YYerror)
    {
      // The scanner already issued an error message, process directly
      // to error recovery.  But do not keep the error token as
      // lookahead, it is too special and may lead us to an endless
      // loop in error recovery. */
      yyla.kind_ = symbol_kind::S_YYUNDEF;
      goto yyerrlab1;
    }

    /* If the proper action on seeing token YYLA.TYPE is to reduce or
       to detect an error, take that action.  */
    yyn += yyla.kind ();
    if (yyn < 0 || yylast_ < yyn || yycheck_[yyn] != yyla.kind ())
      {
        if (!yy_lac_establish_ (yyla.kind ()))
          goto yyerrlab;
        goto yydefault;
      }

    // Reduce or error.
    yyn = yytable_[yyn];
    if (yyn <= 0)
      {
        if (yy_table_value_is_error_ (yyn))
          goto yyerrlab;
        if (!yy_lac_establish_ (yyla.kind ()))
          goto yyerrlab;

        yyn = -yyn;
        goto yyreduce;
      }

    // Count tokens shifted since error; after three, turn off error status.
    if (yyerrstatus_)
      --yyerrstatus_;

    // Shift the lookahead token.
    yypush_ ("Shifting", state_type (yyn), YY_MOVE (yyla));
    yy_lac_discard_ ("shift");
    goto yynewstate;


  /*-----------------------------------------------------------.
  | yydefault -- do the default action for the current state.  |
  `-----------------------------------------------------------*/
  yydefault:
    yyn = yydefact_[+yystack_[0].state];
    if (yyn == 0)
      goto yyerrlab;
    goto yyreduce;


  /*-----------------------------.
  | yyreduce -- do a reduction.  |
  `-----------------------------*/
  yyreduce:
    yylen = yyr2_[yyn];
    {
      stack_symbol_type yylhs;
      yylhs.state = yy_lr_goto_state_ (yystack_[yylen].state, yyr1_[yyn]);
      /* Variants are always initialized to an empty instance of the
         correct type. The default '$$ = $1' action is NOT applied
         when using variants.  */
      switch (yyr1_[yyn])
    {
      case symbol_kind::S_statement: // statement
        yylhs.value.emplace< Statement > ();
        break;

      case symbol_kind::S_F64: // "double"
        yylhs.value.emplace< double > ();
        break;

      case symbol_kind::S_F32: // "float"
        yylhs.value.emplace< float > ();
        break;

      case symbol_kind::S_I16: // "int16"
        yylhs.value.emplace< int16_t > ();
        break;

      case symbol_kind::S_I32: // "int32"
        yylhs.value.emplace< int32_t > ();
        break;

      case symbol_kind::S_I64: // "int64"
        yylhs.value.emplace< int64_t > ();
        break;

      case symbol_kind::S_I8: // "int8"
        yylhs.value.emplace< int8_t > ();
        break;

      case symbol_kind::S_list_elements: // list_elements
        yylhs.value.emplace< jitfusion::ConstantListValueType > ();
        break;

      case symbol_kind::S_numeric_literal: // numeric_literal
      case symbol_kind::S_numeric_element: // numeric_element
      case symbol_kind::S_list_element: // list_element
        yylhs.value.emplace< jitfusion::ConstantValueType > ();
        break;

      case symbol_kind::S_IDENTIFIER: // "identifier"
      case symbol_kind::S_STRING: // "string"
        yylhs.value.emplace< std::string > ();
        break;

      case symbol_kind::S_expr: // expr
      case symbol_kind::S_term: // term
      case symbol_kind::S_literal: // literal
      case symbol_kind::S_list: // list
      case symbol_kind::S_function: // function
      case symbol_kind::S_infix_function: // infix_function
      case symbol_kind::S_named_function: // named_function
      case symbol_kind::S_when_block: // when_block
      case symbol_kind::S_block: // block
      case symbol_kind::S_arg: // arg
      case symbol_kind::S_boolean: // boolean
        yylhs.value.emplace< std::unique_ptr<jitfusion::ExecNode> > ();
        break;

      case symbol_kind::S_when_tail: // when_tail
      case symbol_kind::S_elif_chain: // elif_chain
      case symbol_kind::S_args: // args
        yylhs.value.emplace< std::vector<std::unique_ptr<jitfusion::ExecNode>> > ();
        break;

      case symbol_kind::S_U16: // "uint16"
        yylhs.value.emplace< uint16_t > ();
        break;

      case symbol_kind::S_U32: // "uint32"
        yylhs.value.emplace< uint32_t > ();
        break;

      case symbol_kind::S_U64: // "uint64"
        yylhs.value.emplace< uint64_t > ();
        break;

      case symbol_kind::S_U8: // "uint8"
        yylhs.value.emplace< uint8_t > ();
        break;

      case symbol_kind::S_program: // program
        yylhs.value.emplace< void* > ();
        break;

      default:
        break;
    }


      // Default location.
      {
        stack_type::slice range (yystack_, yylen);
        YYLLOC_DEFAULT (yylhs.location, range, yylen);
        yyerror_range[1].location = yylhs.location;
      }

      // Perform the reduction.
      YY_REDUCE_PRINT (yyn);
#if YY_EXCEPTIONS
      try
#endif // YY_EXCEPTIONS
        {
          switch (yyn)
            {
  case 2: // program: statement
#line 204 "parser.yy"
            { 
    builder.AddStatement(std::move(yystack_[0].value.as < Statement > ()));
    yylhs.value.as < void* > () = nullptr;
  }
#line 995 "parser.cc"
    break;

  case 3: // program: program statement
#line 208 "parser.yy"
                    {
  builder.AddStatement(std::move(yystack_[0].value.as < Statement > ()));
  yylhs.value.as < void* > () = nullptr;
}
#line 1004 "parser.cc"
    break;

  case 4: // statement: "identifier" "=" expr ";"
#line 214 "parser.yy"
                          { yylhs.value.as < Statement > () = Statement(std::move(yystack_[3].value.as < std::string > ()), std::move(yystack_[1].value.as < std::unique_ptr<jitfusion::ExecNode> > ())); }
#line 1010 "parser.cc"
    break;

  case 5: // statement: "let" "identifier" "=" expr ";"
#line 215 "parser.yy"
                                { yylhs.value.as < Statement > () = Statement(std::move(yystack_[3].value.as < std::string > ()), std::move(yystack_[1].value.as < std::unique_ptr<jitfusion::ExecNode> > ()), true); }
#line 1016 "parser.cc"
    break;

  case 6: // statement: expr ";"
#line 216 "parser.yy"
           { yylhs.value.as < Statement > () = Statement(std::move(yystack_[1].value.as < std::unique_ptr<jitfusion::ExecNode> > ())); }
#line 1022 "parser.cc"
    break;

  case 7: // statement: when_block
#line 217 "parser.yy"
             { yylhs.value.as < Statement > () = Statement(std::move(yystack_[0].value.as < std::unique_ptr<jitfusion::ExecNode> > ())); }
#line 1028 "parser.cc"
    break;

  case 8: // expr: term
#line 219 "parser.yy"
           { yylhs.value.as < std::unique_ptr<jitfusion::ExecNode> > () = std::move(yystack_[0].value.as < std::unique_ptr<jitfusion::ExecNode> > ()); }
#line 1034 "parser.cc"
    break;

  case 9: // term: literal
#line 223 "parser.yy"
          { yylhs.value.as < std::unique_ptr<jitfusion::ExecNode> > () = std::move(yystack_[0].value.as < std::unique_ptr<jitfusion::ExecNode> > ()); }
#line 1040 "parser.cc"
    break;

  case 10: // term: function
#line 224 "parser.yy"
           { yylhs.value.as < std::unique_ptr<jitfusion::ExecNode> > () = std::move(yystack_[0].value.as < std::unique_ptr<jitfusion::ExecNode> > ()); }
#line 1046 "parser.cc"
    break;

  case 11: // term: boolean
#line 225 "parser.yy"
          { yylhs.value.as < std::unique_ptr<jitfusion::ExecNode> > () = std::move(yystack_[0].value.as < std::unique_ptr<jitfusion::ExecNode> > ()); }
#line 1052 "parser.cc"
    break;

  case 12: // term: "(" term ")"
#line 226 "parser.yy"
               { yylhs.value.as < std::unique_ptr<jitfusion::ExecNode> > () = std::move(yystack_[1].value.as < std::unique_ptr<jitfusion::ExecNode> > ()); }
#line 1058 "parser.cc"
    break;

  case 13: // term: "identifier"
#line 227 "parser.yy"
             {
    auto node = builder.MakeRefNode(yystack_[0].value.as < std::string > ());
    if (!node) {
      error(yystack_[0].location, "variable '" + yystack_[0].value.as < std::string > () + "' is not defined");
      YYABORT;
    }
    yylhs.value.as < std::unique_ptr<jitfusion::ExecNode> > () = WithLoc(std::move(node), yylhs.location, builder.GetSourceCode());
  }
#line 1071 "parser.cc"
    break;

  case 14: // term: "entry_arg"
#line 235 "parser.yy"
            { yylhs.value.as < std::unique_ptr<jitfusion::ExecNode> > () = WithLoc(std::unique_ptr<jitfusion::EntryArgumentNode>(new jitfusion::EntryArgumentNode), yylhs.location, builder.GetSourceCode()); }
#line 1077 "parser.cc"
    break;

  case 15: // term: "exec_ctx"
#line 236 "parser.yy"
           { yylhs.value.as < std::unique_ptr<jitfusion::ExecNode> > () = WithLoc(std::unique_ptr<jitfusion::ExecContextNode>(new jitfusion::ExecContextNode), yylhs.location, builder.GetSourceCode()); }
#line 1083 "parser.cc"
    break;

  case 16: // term: "output"
#line 237 "parser.yy"
         { yylhs.value.as < std::unique_ptr<jitfusion::ExecNode> > () = WithLoc(std::unique_ptr<jitfusion::OutputNode>(new jitfusion::OutputNode), yylhs.location, builder.GetSourceCode()); }
#line 1089 "parser.cc"
    break;

  case 17: // literal: numeric_literal
#line 241 "parser.yy"
                  { yylhs.value.as < std::unique_ptr<jitfusion::ExecNode> > () = WithLoc(std::make_unique<jitfusion::ConstantValueNode>(std::move(yystack_[0].value.as < jitfusion::ConstantValueType > ())), yylhs.location, builder.GetSourceCode()); }
#line 1095 "parser.cc"
    break;

  case 18: // literal: "string"
#line 242 "parser.yy"
         { yylhs.value.as < std::unique_ptr<jitfusion::ExecNode> > () = WithLoc(std::make_unique<jitfusion::ConstantValueNode>(yystack_[0].value.as < std::string > ()), yylhs.location, builder.GetSourceCode()); }
#line 1101 "parser.cc"
    break;

  case 19: // literal: list
#line 243 "parser.yy"
       { yylhs.value.as < std::unique_ptr<jitfusion::ExecNode> > () = std::move(yystack_[0].value.as < std::unique_ptr<jitfusion::ExecNode> > ()); }
#line 1107 "parser.cc"
    break;

  case 20: // literal: "true"
#line 244 "parser.yy"
         { yylhs.value.as < std::unique_ptr<jitfusion::ExecNode> > () = WithLoc(std::make_unique<jitfusion::ConstantValueNode>(uint8_t(1)), yylhs.location, builder.GetSourceCode()); }
#line 1113 "parser.cc"
    break;

  case 21: // literal: "false"
#line 245 "parser.yy"
          { yylhs.value.as < std::unique_ptr<jitfusion::ExecNode> > () = WithLoc(std::make_unique<jitfusion::ConstantValueNode>(uint8_t(0)), yylhs.location, builder.GetSourceCode()); }
#line 1119 "parser.cc"
    break;

  case 22: // numeric_literal: "int8"
#line 249 "parser.yy"
     { yylhs.value.as < jitfusion::ConstantValueType > () = yystack_[0].value.as < int8_t > (); }
#line 1125 "parser.cc"
    break;

  case 23: // numeric_literal: "int16"
#line 250 "parser.yy"
      { yylhs.value.as < jitfusion::ConstantValueType > () = yystack_[0].value.as < int16_t > (); }
#line 1131 "parser.cc"
    break;

  case 24: // numeric_literal: "int32"
#line 251 "parser.yy"
      { yylhs.value.as < jitfusion::ConstantValueType > () = yystack_[0].value.as < int32_t > (); }
#line 1137 "parser.cc"
    break;

  case 25: // numeric_literal: "int64"
#line 252 "parser.yy"
      { yylhs.value.as < jitfusion::ConstantValueType > () = yystack_[0].value.as < int64_t > (); }
#line 1143 "parser.cc"
    break;

  case 26: // numeric_literal: "uint8"
#line 253 "parser.yy"
     { yylhs.value.as < jitfusion::ConstantValueType > () = yystack_[0].value.as < uint8_t > (); }
#line 1149 "parser.cc"
    break;

  case 27: // numeric_literal: "uint16"
#line 254 "parser.yy"
      { yylhs.value.as < jitfusion::ConstantValueType > () = yystack_[0].value.as < uint16_t > (); }
#line 1155 "parser.cc"
    break;

  case 28: // numeric_literal: "uint32"
#line 255 "parser.yy"
      { yylhs.value.as < jitfusion::ConstantValueType > () = yystack_[0].value.as < uint32_t > (); }
#line 1161 "parser.cc"
    break;

  case 29: // numeric_literal: "uint64"
#line 256 "parser.yy"
      { yylhs.value.as < jitfusion::ConstantValueType > () = yystack_[0].value.as < uint64_t > (); }
#line 1167 "parser.cc"
    break;

  case 30: // numeric_literal: "float"
#line 257 "parser.yy"
      { yylhs.value.as < jitfusion::ConstantValueType > () = yystack_[0].value.as < float > (); }
#line 1173 "parser.cc"
    break;

  case 31: // numeric_literal: "double"
#line 258 "parser.yy"
      { yylhs.value.as < jitfusion::ConstantValueType > () = yystack_[0].value.as < double > (); }
#line 1179 "parser.cc"
    break;

  case 32: // numeric_element: numeric_literal
#line 262 "parser.yy"
                  { yylhs.value.as < jitfusion::ConstantValueType > () = std::move(yystack_[0].value.as < jitfusion::ConstantValueType > ()); }
#line 1185 "parser.cc"
    break;

  case 33: // numeric_element: "-" numeric_element
#line 263 "parser.yy"
                                { yylhs.value.as < jitfusion::ConstantValueType > () = ApplyNumericSign(yystack_[0].value.as < jitfusion::ConstantValueType > (), true, yylhs.location); }
#line 1191 "parser.cc"
    break;

  case 34: // numeric_element: "+" numeric_element
#line 264 "parser.yy"
                                { yylhs.value.as < jitfusion::ConstantValueType > () = ApplyNumericSign(yystack_[0].value.as < jitfusion::ConstantValueType > (), false, yylhs.location); }
#line 1197 "parser.cc"
    break;

  case 35: // numeric_element: "(" numeric_element ")"
#line 265 "parser.yy"
                          { yylhs.value.as < jitfusion::ConstantValueType > () = std::move(yystack_[1].value.as < jitfusion::ConstantValueType > ()); }
#line 1203 "parser.cc"
    break;

  case 36: // list_element: numeric_element
#line 269 "parser.yy"
                  { yylhs.value.as < jitfusion::ConstantValueType > () = std::move(yystack_[0].value.as < jitfusion::ConstantValueType > ()); }
#line 1209 "parser.cc"
    break;

  case 37: // list_element: "string"
#line 270 "parser.yy"
         { yylhs.value.as < jitfusion::ConstantValueType > () = std::move(yystack_[0].value.as < std::string > ()); }
#line 1215 "parser.cc"
    break;

  case 38: // list: "[" list_elements "]"
#line 274 "parser.yy"
                        { yylhs.value.as < std::unique_ptr<jitfusion::ExecNode> > () = WithLoc(std::make_unique<jitfusion::ConstantListValueNode>(std::move(yystack_[1].value.as < jitfusion::ConstantListValueType > ())), yylhs.location, builder.GetSourceCode()); }
#line 1221 "parser.cc"
    break;

  case 39: // list_elements: list_element
#line 278 "parser.yy"
               {
    yylhs.value.as < jitfusion::ConstantListValueType > () = std::visit([](const auto& value) -> jitfusion::ConstantListValueType {
      return std::vector<std::decay_t<decltype(value)>>{value};
    }, yystack_[0].value.as < jitfusion::ConstantValueType > ());
  }
#line 1231 "parser.cc"
    break;

  case 40: // list_elements: list_elements "," list_element
#line 283 "parser.yy"
                                 {
  if (!AppendListElement(yystack_[2].value.as < jitfusion::ConstantListValueType > (), std::move(yystack_[0].value.as < jitfusion::ConstantValueType > ()))) {
    error(yystack_[0].location, "list elements must have the same type");
    YYABORT;
  }
  yylhs.value.as < jitfusion::ConstantListValueType > () = std::move(yystack_[2].value.as < jitfusion::ConstantListValueType > ());
}
#line 1243 "parser.cc"
    break;

  case 41: // function: infix_function
#line 293 "parser.yy"
                 { yylhs.value.as < std::unique_ptr<jitfusion::ExecNode> > () = std::move(yystack_[0].value.as < std::unique_ptr<jitfusion::ExecNode> > ()); }
#line 1249 "parser.cc"
    break;

  case 42: // function: named_function
#line 294 "parser.yy"
                 { yylhs.value.as < std::unique_ptr<jitfusion::ExecNode> > () = std::move(yystack_[0].value.as < std::unique_ptr<jitfusion::ExecNode> > ()); }
#line 1255 "parser.cc"
    break;

  case 43: // infix_function: "-" term
#line 299 "parser.yy"
                     { yylhs.value.as < std::unique_ptr<jitfusion::ExecNode> > () = WithLoc(std::make_unique<jitfusion::UnaryOPNode>(jitfusion::UnaryOPType::kMinus, std::move(yystack_[0].value.as < std::unique_ptr<jitfusion::ExecNode> > ())), yylhs.location, builder.GetSourceCode()); }
#line 1261 "parser.cc"
    break;

  case 44: // infix_function: "not" term
#line 300 "parser.yy"
                       { yylhs.value.as < std::unique_ptr<jitfusion::ExecNode> > () = WithLoc(std::make_unique<jitfusion::UnaryOPNode>(jitfusion::UnaryOPType::kNot, std::move(yystack_[0].value.as < std::unique_ptr<jitfusion::ExecNode> > ())), yylhs.location, builder.GetSourceCode()); }
#line 1267 "parser.cc"
    break;

  case 45: // infix_function: "+" term
#line 301 "parser.yy"
                     { yylhs.value.as < std::unique_ptr<jitfusion::ExecNode> > () = WithLoc(std::make_unique<jitfusion::UnaryOPNode>(jitfusion::UnaryOPType::kPlus, std::move(yystack_[0].value.as < std::unique_ptr<jitfusion::ExecNode> > ())), yylhs.location, builder.GetSourceCode()); }
#line 1273 "parser.cc"
    break;

  case 46: // infix_function: "~" term
#line 302 "parser.yy"
                     { yylhs.value.as < std::unique_ptr<jitfusion::ExecNode> > () = WithLoc(std::make_unique<jitfusion::UnaryOPNode>(jitfusion::UnaryOPType::kBitwiseNot, std::move(yystack_[0].value.as < std::unique_ptr<jitfusion::ExecNode> > ())), yylhs.location, builder.GetSourceCode()); }
#line 1279 "parser.cc"
    break;

  case 47: // infix_function: term "+" term
#line 303 "parser.yy"
                { yylhs.value.as < std::unique_ptr<jitfusion::ExecNode> > () = WithLoc(std::make_unique<jitfusion::BinaryOPNode>(jitfusion::BinaryOPType::kAdd, std::move(yystack_[2].value.as < std::unique_ptr<jitfusion::ExecNode> > ()), std::move(yystack_[0].value.as < std::unique_ptr<jitfusion::ExecNode> > ())), yylhs.location, builder.GetSourceCode()); }
#line 1285 "parser.cc"
    break;

  case 48: // infix_function: term "-" term
#line 304 "parser.yy"
                { yylhs.value.as < std::unique_ptr<jitfusion::ExecNode> > () = WithLoc(std::make_unique<jitfusion::BinaryOPNode>(jitfusion::BinaryOPType::kSub, std::move(yystack_[2].value.as < std::unique_ptr<jitfusion::ExecNode> > ()), std::move(yystack_[0].value.as < std::unique_ptr<jitfusion::ExecNode> > ())), yylhs.location, builder.GetSourceCode()); }
#line 1291 "parser.cc"
    break;

  case 49: // infix_function: term "*" term
#line 305 "parser.yy"
                { yylhs.value.as < std::unique_ptr<jitfusion::ExecNode> > () = WithLoc(std::make_unique<jitfusion::BinaryOPNode>(jitfusion::BinaryOPType::kMul, std::move(yystack_[2].value.as < std::unique_ptr<jitfusion::ExecNode> > ()), std::move(yystack_[0].value.as < std::unique_ptr<jitfusion::ExecNode> > ())), yylhs.location, builder.GetSourceCode()); }
#line 1297 "parser.cc"
    break;

  case 50: // infix_function: term "/" term
#line 306 "parser.yy"
                { yylhs.value.as < std::unique_ptr<jitfusion::ExecNode> > () = WithLoc(std::make_unique<jitfusion::BinaryOPNode>(jitfusion::BinaryOPType::kDiv, std::move(yystack_[2].value.as < std::unique_ptr<jitfusion::ExecNode> > ()), std::move(yystack_[0].value.as < std::unique_ptr<jitfusion::ExecNode> > ())), yylhs.location, builder.GetSourceCode()); }
#line 1303 "parser.cc"
    break;

  case 51: // infix_function: term "%" term
#line 307 "parser.yy"
                { yylhs.value.as < std::unique_ptr<jitfusion::ExecNode> > () = WithLoc(std::make_unique<jitfusion::BinaryOPNode>(jitfusion::BinaryOPType::kMod, std::move(yystack_[2].value.as < std::unique_ptr<jitfusion::ExecNode> > ()), std::move(yystack_[0].value.as < std::unique_ptr<jitfusion::ExecNode> > ())), yylhs.location, builder.GetSourceCode()); }
#line 1309 "parser.cc"
    break;

  case 52: // infix_function: term "&" term
#line 308 "parser.yy"
                { yylhs.value.as < std::unique_ptr<jitfusion::ExecNode> > () = WithLoc(std::make_unique<jitfusion::BinaryOPNode>(jitfusion::BinaryOPType::kBitwiseAnd, std::move(yystack_[2].value.as < std::unique_ptr<jitfusion::ExecNode> > ()), std::move(yystack_[0].value.as < std::unique_ptr<jitfusion::ExecNode> > ())), yylhs.location, builder.GetSourceCode()); }
#line 1315 "parser.cc"
    break;

  case 53: // infix_function: term "|" term
#line 309 "parser.yy"
                { yylhs.value.as < std::unique_ptr<jitfusion::ExecNode> > () = WithLoc(std::make_unique<jitfusion::BinaryOPNode>(jitfusion::BinaryOPType::kBitwiseOr, std::move(yystack_[2].value.as < std::unique_ptr<jitfusion::ExecNode> > ()), std::move(yystack_[0].value.as < std::unique_ptr<jitfusion::ExecNode> > ())), yylhs.location, builder.GetSourceCode()); }
#line 1321 "parser.cc"
    break;

  case 54: // infix_function: term "^" term
#line 310 "parser.yy"
                { yylhs.value.as < std::unique_ptr<jitfusion::ExecNode> > () = WithLoc(std::make_unique<jitfusion::BinaryOPNode>(jitfusion::BinaryOPType::kBitwiseXor, std::move(yystack_[2].value.as < std::unique_ptr<jitfusion::ExecNode> > ()), std::move(yystack_[0].value.as < std::unique_ptr<jitfusion::ExecNode> > ())), yylhs.location, builder.GetSourceCode()); }
#line 1327 "parser.cc"
    break;

  case 55: // infix_function: term "==" term
#line 311 "parser.yy"
                 { yylhs.value.as < std::unique_ptr<jitfusion::ExecNode> > () = WithLoc(std::make_unique<jitfusion::BinaryOPNode>(jitfusion::BinaryOPType::kEqual, std::move(yystack_[2].value.as < std::unique_ptr<jitfusion::ExecNode> > ()), std::move(yystack_[0].value.as < std::unique_ptr<jitfusion::ExecNode> > ())), yylhs.location, builder.GetSourceCode()); }
#line 1333 "parser.cc"
    break;

  case 56: // infix_function: term "!=" term
#line 312 "parser.yy"
                 { yylhs.value.as < std::unique_ptr<jitfusion::ExecNode> > () = WithLoc(std::make_unique<jitfusion::BinaryOPNode>(jitfusion::BinaryOPType::kNotEqual, std::move(yystack_[2].value.as < std::unique_ptr<jitfusion::ExecNode> > ()), std::move(yystack_[0].value.as < std::unique_ptr<jitfusion::ExecNode> > ())), yylhs.location, builder.GetSourceCode()); }
#line 1339 "parser.cc"
    break;

  case 57: // infix_function: term ">" term
#line 313 "parser.yy"
                { yylhs.value.as < std::unique_ptr<jitfusion::ExecNode> > () = WithLoc(std::make_unique<jitfusion::BinaryOPNode>(jitfusion::BinaryOPType::kLarge, std::move(yystack_[2].value.as < std::unique_ptr<jitfusion::ExecNode> > ()), std::move(yystack_[0].value.as < std::unique_ptr<jitfusion::ExecNode> > ())), yylhs.location, builder.GetSourceCode()); }
#line 1345 "parser.cc"
    break;

  case 58: // infix_function: term ">=" term
#line 314 "parser.yy"
                 { yylhs.value.as < std::unique_ptr<jitfusion::ExecNode> > () = WithLoc(std::make_unique<jitfusion::BinaryOPNode>(jitfusion::BinaryOPType::kLargeEqual, std::move(yystack_[2].value.as < std::unique_ptr<jitfusion::ExecNode> > ()), std::move(yystack_[0].value.as < std::unique_ptr<jitfusion::ExecNode> > ())), yylhs.location, builder.GetSourceCode()); }
#line 1351 "parser.cc"
    break;

  case 59: // infix_function: term "<" term
#line 315 "parser.yy"
                { yylhs.value.as < std::unique_ptr<jitfusion::ExecNode> > () = WithLoc(std::make_unique<jitfusion::BinaryOPNode>(jitfusion::BinaryOPType::kLess, std::move(yystack_[2].value.as < std::unique_ptr<jitfusion::ExecNode> > ()), std::move(yystack_[0].value.as < std::unique_ptr<jitfusion::ExecNode> > ())), yylhs.location, builder.GetSourceCode()); }
#line 1357 "parser.cc"
    break;

  case 60: // infix_function: term "<=" term
#line 316 "parser.yy"
                 { yylhs.value.as < std::unique_ptr<jitfusion::ExecNode> > () = WithLoc(std::make_unique<jitfusion::BinaryOPNode>(jitfusion::BinaryOPType::kLessEqual, std::move(yystack_[2].value.as < std::unique_ptr<jitfusion::ExecNode> > ()), std::move(yystack_[0].value.as < std::unique_ptr<jitfusion::ExecNode> > ())), yylhs.location, builder.GetSourceCode()); }
#line 1363 "parser.cc"
    break;

  case 61: // infix_function: term "<<" term
#line 317 "parser.yy"
                 { yylhs.value.as < std::unique_ptr<jitfusion::ExecNode> > () = WithLoc(std::make_unique<jitfusion::BinaryOPNode>(jitfusion::BinaryOPType::kBitwiseShiftLeft, std::move(yystack_[2].value.as < std::unique_ptr<jitfusion::ExecNode> > ()), std::move(yystack_[0].value.as < std::unique_ptr<jitfusion::ExecNode> > ())), yylhs.location, builder.GetSourceCode()); }
#line 1369 "parser.cc"
    break;

  case 62: // infix_function: term ">>" term
#line 318 "parser.yy"
                 { yylhs.value.as < std::unique_ptr<jitfusion::ExecNode> > () = WithLoc(std::make_unique<jitfusion::BinaryOPNode>(jitfusion::BinaryOPType::kBitwiseShiftRight, std::move(yystack_[2].value.as < std::unique_ptr<jitfusion::ExecNode> > ()), std::move(yystack_[0].value.as < std::unique_ptr<jitfusion::ExecNode> > ())), yylhs.location, builder.GetSourceCode()); }
#line 1375 "parser.cc"
    break;

  case 63: // named_function: "if" "(" args ")"
#line 322 "parser.yy"
                    { yylhs.value.as < std::unique_ptr<jitfusion::ExecNode> > () = WithLoc(std::make_unique<jitfusion::IfNode>(std::move(yystack_[1].value.as < std::vector<std::unique_ptr<jitfusion::ExecNode>> > ())), yylhs.location, builder.GetSourceCode()); }
#line 1381 "parser.cc"
    break;

  case 64: // named_function: "identifier" "(" args ")"
#line 323 "parser.yy"
                           { yylhs.value.as < std::unique_ptr<jitfusion::ExecNode> > () = WithLoc(std::make_unique<jitfusion::FunctionNode>(std::move(yystack_[3].value.as < std::string > ()), std::move(yystack_[1].value.as < std::vector<std::unique_ptr<jitfusion::ExecNode>> > ())), yylhs.location, builder.GetSourceCode()); }
#line 1387 "parser.cc"
    break;

  case 65: // named_function: "identifier" "(" ")"
#line 324 "parser.yy"
                      { yylhs.value.as < std::unique_ptr<jitfusion::ExecNode> > () = WithLoc(std::make_unique<jitfusion::FunctionNode>(std::move(yystack_[2].value.as < std::string > ()), std::vector<std::unique_ptr<ExecNode>>{}), yylhs.location, builder.GetSourceCode());}
#line 1393 "parser.cc"
    break;

  case 66: // named_function: term "in" term
#line 325 "parser.yy"
                 {
    auto node = std::make_unique<jitfusion::FunctionNode>("in", std::vector<std::unique_ptr<jitfusion::ExecNode>>());
    node->AppendArgs(std::move(yystack_[2].value.as < std::unique_ptr<jitfusion::ExecNode> > ()));
    node->AppendArgs(std::move(yystack_[0].value.as < std::unique_ptr<jitfusion::ExecNode> > ()));
    yylhs.value.as < std::unique_ptr<jitfusion::ExecNode> > () = WithLoc(std::move(node), yylhs.location, builder.GetSourceCode());
}
#line 1404 "parser.cc"
    break;

  case 67: // named_function: "switch" "(" args ")"
#line 331 "parser.yy"
                        { yylhs.value.as < std::unique_ptr<jitfusion::ExecNode> > () = WithLoc(std::make_unique<jitfusion::SwitchNode>(std::move(yystack_[1].value.as < std::vector<std::unique_ptr<jitfusion::ExecNode>> > ())), yylhs.location, builder.GetSourceCode()); }
#line 1410 "parser.cc"
    break;

  case 68: // when_block: "when" expr "{" block "}" when_tail
#line 335 "parser.yy"
                                      {
    if (builder.IsExpressionMode()) {
      error(yystack_[5].location, "when block is not allowed in expression mode");
      YYERROR;
    }
    std::vector<std::unique_ptr<jitfusion::ExecNode>> args;
    args.reserve(2 + yystack_[0].value.as < std::vector<std::unique_ptr<jitfusion::ExecNode>> > ().size());
    args.emplace_back(std::move(yystack_[4].value.as < std::unique_ptr<jitfusion::ExecNode> > ()));
    args.emplace_back(std::move(yystack_[2].value.as < std::unique_ptr<jitfusion::ExecNode> > ()));
    args.insert(args.end(), std::make_move_iterator(yystack_[0].value.as < std::vector<std::unique_ptr<jitfusion::ExecNode>> > ().begin()), std::make_move_iterator(yystack_[0].value.as < std::vector<std::unique_ptr<jitfusion::ExecNode>> > ().end()));
    yylhs.value.as < std::unique_ptr<jitfusion::ExecNode> > () = WithLoc(std::make_unique<jitfusion::IfBlockNode>(std::move(args)), yylhs.location, builder.GetSourceCode());
  }
#line 1427 "parser.cc"
    break;

  case 69: // when_tail: elif_chain
#line 350 "parser.yy"
             { yylhs.value.as < std::vector<std::unique_ptr<jitfusion::ExecNode>> > () = std::move(yystack_[0].value.as < std::vector<std::unique_ptr<jitfusion::ExecNode>> > ()); }
#line 1433 "parser.cc"
    break;

  case 70: // when_tail: elif_chain "else" "{" block "}"
#line 351 "parser.yy"
                                  {
    yylhs.value.as < std::vector<std::unique_ptr<jitfusion::ExecNode>> > () = std::move(yystack_[4].value.as < std::vector<std::unique_ptr<jitfusion::ExecNode>> > ());
    yylhs.value.as < std::vector<std::unique_ptr<jitfusion::ExecNode>> > ().emplace_back(std::move(yystack_[1].value.as < std::unique_ptr<jitfusion::ExecNode> > ()));
  }
#line 1442 "parser.cc"
    break;

  case 71: // elif_chain: %empty
#line 358 "parser.yy"
         { yylhs.value.as < std::vector<std::unique_ptr<jitfusion::ExecNode>> > () = std::vector<std::unique_ptr<jitfusion::ExecNode>>{}; }
#line 1448 "parser.cc"
    break;

  case 72: // elif_chain: elif_chain "elif" expr "{" block "}"
#line 359 "parser.yy"
                                       {
    yylhs.value.as < std::vector<std::unique_ptr<jitfusion::ExecNode>> > () = std::move(yystack_[5].value.as < std::vector<std::unique_ptr<jitfusion::ExecNode>> > ());
    yylhs.value.as < std::vector<std::unique_ptr<jitfusion::ExecNode>> > ().emplace_back(std::move(yystack_[3].value.as < std::unique_ptr<jitfusion::ExecNode> > ()));
    yylhs.value.as < std::vector<std::unique_ptr<jitfusion::ExecNode>> > ().emplace_back(std::move(yystack_[1].value.as < std::unique_ptr<jitfusion::ExecNode> > ()));
  }
#line 1458 "parser.cc"
    break;

  case 73: // $@1: %empty
#line 367 "parser.yy"
  { builder.EnterBlock(); }
#line 1464 "parser.cc"
    break;

  case 74: // block: $@1 program
#line 367 "parser.yy"
                                    { yylhs.value.as < std::unique_ptr<jitfusion::ExecNode> > () = builder.LeaveBlock(); }
#line 1470 "parser.cc"
    break;

  case 75: // args: arg
#line 371 "parser.yy"
      {
    yylhs.value.as < std::vector<std::unique_ptr<jitfusion::ExecNode>> > () = std::vector<std::unique_ptr<jitfusion::ExecNode>>{};
    yylhs.value.as < std::vector<std::unique_ptr<jitfusion::ExecNode>> > ().emplace_back(std::move(yystack_[0].value.as < std::unique_ptr<jitfusion::ExecNode> > ()));
  }
#line 1479 "parser.cc"
    break;

  case 76: // args: args "," arg
#line 375 "parser.yy"
               {
    yystack_[2].value.as < std::vector<std::unique_ptr<jitfusion::ExecNode>> > ().emplace_back(std::move(yystack_[0].value.as < std::unique_ptr<jitfusion::ExecNode> > ()));
    yylhs.value.as < std::vector<std::unique_ptr<jitfusion::ExecNode>> > () = std::move(yystack_[2].value.as < std::vector<std::unique_ptr<jitfusion::ExecNode>> > ());
  }
#line 1488 "parser.cc"
    break;

  case 77: // arg: term
#line 382 "parser.yy"
       { yylhs.value.as < std::unique_ptr<jitfusion::ExecNode> > () = std::move(yystack_[0].value.as < std::unique_ptr<jitfusion::ExecNode> > ()); }
#line 1494 "parser.cc"
    break;

  case 78: // boolean: term "and" term
#line 386 "parser.yy"
                  { yylhs.value.as < std::unique_ptr<jitfusion::ExecNode> > () = WithLoc(std::make_unique<jitfusion::BinaryOPNode>(jitfusion::BinaryOPType::kAnd, std::move(yystack_[2].value.as < std::unique_ptr<jitfusion::ExecNode> > ()), std::move(yystack_[0].value.as < std::unique_ptr<jitfusion::ExecNode> > ())), yylhs.location, builder.GetSourceCode()); }
#line 1500 "parser.cc"
    break;

  case 79: // boolean: term "or" term
#line 387 "parser.yy"
                 { yylhs.value.as < std::unique_ptr<jitfusion::ExecNode> > () = WithLoc(std::make_unique<jitfusion::BinaryOPNode>(jitfusion::BinaryOPType::kOr, std::move(yystack_[2].value.as < std::unique_ptr<jitfusion::ExecNode> > ()), std::move(yystack_[0].value.as < std::unique_ptr<jitfusion::ExecNode> > ())), yylhs.location, builder.GetSourceCode()); }
#line 1506 "parser.cc"
    break;


#line 1510 "parser.cc"

            default:
              break;
            }
        }
#if YY_EXCEPTIONS
      catch (const syntax_error& yyexc)
        {
          YYCDEBUG << "Caught exception: " << yyexc.what() << '\n';
          error (yyexc);
          YYERROR;
        }
#endif // YY_EXCEPTIONS
      YY_SYMBOL_PRINT ("-> $$ =", yylhs);
      yypop_ (yylen);
      yylen = 0;

      // Shift the result of the reduction.
      yypush_ (YY_NULLPTR, YY_MOVE (yylhs));
    }
    goto yynewstate;


  /*--------------------------------------.
  | yyerrlab -- here on detecting error.  |
  `--------------------------------------*/
  yyerrlab:
    // If not already recovering from an error, report this error.
    if (!yyerrstatus_)
      {
        ++yynerrs_;
        context yyctx (*this, yyla);
        std::string msg = yysyntax_error_ (yyctx);
        error (yyla.location, YY_MOVE (msg));
      }


    yyerror_range[1].location = yyla.location;
    if (yyerrstatus_ == 3)
      {
        /* If just tried and failed to reuse lookahead token after an
           error, discard it.  */

        // Return failure if at end of input.
        if (yyla.kind () == symbol_kind::S_YYEOF)
          YYABORT;
        else if (!yyla.empty ())
          {
            yy_destroy_ ("Error: discarding", yyla);
            yyla.clear ();
          }
      }

    // Else will try to reuse lookahead token after shifting the error token.
    goto yyerrlab1;


  /*---------------------------------------------------.
  | yyerrorlab -- error raised explicitly by YYERROR.  |
  `---------------------------------------------------*/
  yyerrorlab:
    /* Pacify compilers when the user code never invokes YYERROR and
       the label yyerrorlab therefore never appears in user code.  */
    if (false)
      YYERROR;

    /* Do not reclaim the symbols of the rule whose action triggered
       this YYERROR.  */
    yypop_ (yylen);
    yylen = 0;
    YY_STACK_PRINT ();
    goto yyerrlab1;


  /*-------------------------------------------------------------.
  | yyerrlab1 -- common code for both syntax error and YYERROR.  |
  `-------------------------------------------------------------*/
  yyerrlab1:
    yyerrstatus_ = 3;   // Each real token shifted decrements this.
    // Pop stack until we find a state that shifts the error token.
    for (;;)
      {
        yyn = yypact_[+yystack_[0].state];
        if (!yy_pact_value_is_default_ (yyn))
          {
            yyn += symbol_kind::S_YYerror;
            if (0 <= yyn && yyn <= yylast_
                && yycheck_[yyn] == symbol_kind::S_YYerror)
              {
                yyn = yytable_[yyn];
                if (0 < yyn)
                  break;
              }
          }

        // Pop the current state because it cannot handle the error token.
        if (yystack_.size () == 1)
          YYABORT;

        yyerror_range[1].location = yystack_[0].location;
        yy_destroy_ ("Error: popping", yystack_[0]);
        yypop_ ();
        YY_STACK_PRINT ();
      }
    {
      stack_symbol_type error_token;

      yyerror_range[2].location = yyla.location;
      YYLLOC_DEFAULT (error_token.location, yyerror_range, 2);

      // Shift the error token.
      yy_lac_discard_ ("error recovery");
      error_token.state = state_type (yyn);
      yypush_ ("Shifting", YY_MOVE (error_token));
    }
    goto yynewstate;


  /*-------------------------------------.
  | yyacceptlab -- YYACCEPT comes here.  |
  `-------------------------------------*/
  yyacceptlab:
    yyresult = 0;
    goto yyreturn;


  /*-----------------------------------.
  | yyabortlab -- YYABORT comes here.  |
  `-----------------------------------*/
  yyabortlab:
    yyresult = 1;
    goto yyreturn;


  /*-----------------------------------------------------.
  | yyreturn -- parsing is finished, return the result.  |
  `-----------------------------------------------------*/
  yyreturn:
    if (!yyla.empty ())
      yy_destroy_ ("Cleanup: discarding lookahead", yyla);

    /* Do not reclaim the symbols of the rule whose action triggered
       this YYABORT or YYACCEPT.  */
    yypop_ (yylen);
    YY_STACK_PRINT ();
    while (1 < yystack_.size ())
      {
        yy_destroy_ ("Cleanup: popping", yystack_[0]);
        yypop_ ();
      }

    return yyresult;
  }
#if YY_EXCEPTIONS
    catch (...)
      {
        YYCDEBUG << "Exception caught: cleaning lookahead and stack\n";
        // Do not try to display the values of the reclaimed symbols,
        // as their printers might throw an exception.
        if (!yyla.empty ())
          yy_destroy_ (YY_NULLPTR, yyla);

        while (1 < yystack_.size ())
          {
            yy_destroy_ (YY_NULLPTR, yystack_[0]);
            yypop_ ();
          }
        throw;
      }
#endif // YY_EXCEPTIONS
  }

  void
  Parser::error (const syntax_error& yyexc)
  {
    error (yyexc.location, yyexc.what ());
  }

  const char *
  Parser::symbol_name (symbol_kind_type yysymbol)
  {
    static const char *const yy_sname[] =
    {
    "end of file", "error", "invalid token", "let", "when", "if", "elif",
  "else", "switch", "in", "not", "and", "or", "true", "false", "-", "+",
  "*", "/", "(", ")", "%", "|", "^", "&", "~", "<<", ">>", "==", "=", "!=",
  "<", "<=", ">", ">=", ",", "[", "]", ";", "{", "}", "entry_arg",
  "exec_ctx", "output", "identifier", "int8", "int16", "int32", "int64",
  "uint8", "uint16", "uint32", "uint64", "float", "double", "string",
  "NEG", "$accept", "program", "statement", "expr", "term", "literal",
  "numeric_literal", "numeric_element", "list_element", "list",
  "list_elements", "function", "infix_function", "named_function",
  "when_block", "when_tail", "elif_chain", "block", "$@1", "args", "arg",
  "boolean", YY_NULLPTR
    };
    return yy_sname[yysymbol];
  }



  // Parser::context.
  Parser::context::context (const Parser& yyparser, const symbol_type& yyla)
    : yyparser_ (yyparser)
    , yyla_ (yyla)
  {}

  int
  Parser::context::expected_tokens (symbol_kind_type yyarg[], int yyargn) const
  {
    // Actual number of expected tokens
    int yycount = 0;

#if YYDEBUG
    // Execute LAC once. We don't care if it is successful, we
    // only do it for the sake of debugging output.
    if (!yyparser_.yy_lac_established_)
      yyparser_.yy_lac_check_ (yyla_.kind ());
#endif

    for (int yyx = 0; yyx < YYNTOKENS; ++yyx)
      {
        symbol_kind_type yysym = YY_CAST (symbol_kind_type, yyx);
        if (yysym != symbol_kind::S_YYerror
            && yysym != symbol_kind::S_YYUNDEF
            && yyparser_.yy_lac_check_ (yysym))
          {
            if (!yyarg)
              ++yycount;
            else if (yycount == yyargn)
              return 0;
            else
              yyarg[yycount++] = yysym;
          }
      }
    if (yyarg && yycount == 0 && 0 < yyargn)
      yyarg[0] = symbol_kind::S_YYEMPTY;
    return yycount;
  }




  bool
  Parser::yy_lac_check_ (symbol_kind_type yytoken) const
  {
    // Logically, the yylac_stack's lifetime is confined to this function.
    // Clear it, to get rid of potential left-overs from previous call.
    yylac_stack_.clear ();
    // Reduce until we encounter a shift and thereby accept the token.
#if YYDEBUG
    YYCDEBUG << "LAC: checking lookahead " << symbol_name (yytoken) << ':';
#endif
    std::ptrdiff_t lac_top = 0;
    while (true)
      {
        state_type top_state = (yylac_stack_.empty ()
                                ? yystack_[lac_top].state
                                : yylac_stack_.back ());
        int yyrule = yypact_[+top_state];
        if (yy_pact_value_is_default_ (yyrule)
            || (yyrule += yytoken) < 0 || yylast_ < yyrule
            || yycheck_[yyrule] != yytoken)
          {
            // Use the default action.
            yyrule = yydefact_[+top_state];
            if (yyrule == 0)
              {
                YYCDEBUG << " Err\n";
                return false;
              }
          }
        else
          {
            // Use the action from yytable.
            yyrule = yytable_[yyrule];
            if (yy_table_value_is_error_ (yyrule))
              {
                YYCDEBUG << " Err\n";
                return false;
              }
            if (0 < yyrule)
              {
                YYCDEBUG << " S" << yyrule << '\n';
                return true;
              }
            yyrule = -yyrule;
          }
        // By now we know we have to simulate a reduce.
        YYCDEBUG << " R" << yyrule - 1;
        // Pop the corresponding number of values from the stack.
        {
          std::ptrdiff_t yylen = yyr2_[yyrule];
          // First pop from the LAC stack as many tokens as possible.
          std::ptrdiff_t lac_size = std::ptrdiff_t (yylac_stack_.size ());
          if (yylen < lac_size)
            {
              yylac_stack_.resize (std::size_t (lac_size - yylen));
              yylen = 0;
            }
          else if (lac_size)
            {
              yylac_stack_.clear ();
              yylen -= lac_size;
            }
          // Only afterwards look at the main stack.
          // We simulate popping elements by incrementing lac_top.
          lac_top += yylen;
        }
        // Keep top_state in sync with the updated stack.
        top_state = (yylac_stack_.empty ()
                     ? yystack_[lac_top].state
                     : yylac_stack_.back ());
        // Push the resulting state of the reduction.
        state_type state = yy_lr_goto_state_ (top_state, yyr1_[yyrule]);
        YYCDEBUG << " G" << int (state);
        yylac_stack_.push_back (state);
      }
  }

  // Establish the initial context if no initial context currently exists.
  bool
  Parser::yy_lac_establish_ (symbol_kind_type yytoken)
  {
    /* Establish the initial context for the current lookahead if no initial
       context is currently established.

       We define a context as a snapshot of the parser stacks.  We define
       the initial context for a lookahead as the context in which the
       parser initially examines that lookahead in order to select a
       syntactic action.  Thus, if the lookahead eventually proves
       syntactically unacceptable (possibly in a later context reached via a
       series of reductions), the initial context can be used to determine
       the exact set of tokens that would be syntactically acceptable in the
       lookahead's place.  Moreover, it is the context after which any
       further semantic actions would be erroneous because they would be
       determined by a syntactically unacceptable token.

       yy_lac_establish_ should be invoked when a reduction is about to be
       performed in an inconsistent state (which, for the purposes of LAC,
       includes consistent states that don't know they're consistent because
       their default reductions have been disabled).

       For parse.lac=full, the implementation of yy_lac_establish_ is as
       follows.  If no initial context is currently established for the
       current lookahead, then check if that lookahead can eventually be
       shifted if syntactic actions continue from the current context.  */
    if (yy_lac_established_)
      return true;
    else
      {
#if YYDEBUG
        YYCDEBUG << "LAC: initial context established for "
                 << symbol_name (yytoken) << '\n';
#endif
        yy_lac_established_ = true;
        return yy_lac_check_ (yytoken);
      }
  }

  // Discard any previous initial lookahead context.
  void
  Parser::yy_lac_discard_ (const char* event)
  {
   /* Discard any previous initial lookahead context because of Event,
      which may be a lookahead change or an invalidation of the currently
      established initial context for the current lookahead.

      The most common example of a lookahead change is a shift.  An example
      of both cases is syntax error recovery.  That is, a syntax error
      occurs when the lookahead is syntactically erroneous for the
      currently established initial context, so error recovery manipulates
      the parser stacks to try to find a new initial context in which the
      current lookahead is syntactically acceptable.  If it fails to find
      such a context, it discards the lookahead.  */
    if (yy_lac_established_)
      {
        YYCDEBUG << "LAC: initial context discarded due to "
                 << event << '\n';
        yy_lac_established_ = false;
      }
  }


  int
  Parser::yy_syntax_error_arguments_ (const context& yyctx,
                                                 symbol_kind_type yyarg[], int yyargn) const
  {
    /* There are many possibilities here to consider:
       - If this state is a consistent state with a default action, then
         the only way this function was invoked is if the default action
         is an error action.  In that case, don't check for expected
         tokens because there are none.
       - The only way there can be no lookahead present (in yyla) is
         if this state is a consistent state with a default action.
         Thus, detecting the absence of a lookahead is sufficient to
         determine that there is no unexpected or expected token to
         report.  In that case, just report a simple "syntax error".
       - Don't assume there isn't a lookahead just because this state is
         a consistent state with a default action.  There might have
         been a previous inconsistent state, consistent state with a
         non-default action, or user semantic action that manipulated
         yyla.  (However, yyla is currently not documented for users.)
         In the first two cases, it might appear that the current syntax
         error should have been detected in the previous state when
         yy_lac_check was invoked.  However, at that time, there might
         have been a different syntax error that discarded a different
         initial context during error recovery, leaving behind the
         current lookahead.
    */

    if (!yyctx.lookahead ().empty ())
      {
        if (yyarg)
          yyarg[0] = yyctx.token ();
        int yyn = yyctx.expected_tokens (yyarg ? yyarg + 1 : yyarg, yyargn - 1);
        return yyn + 1;
      }
    return 0;
  }

  // Generate an error message.
  std::string
  Parser::yysyntax_error_ (const context& yyctx) const
  {
    // Its maximum.
    enum { YYARGS_MAX = 5 };
    // Arguments of yyformat.
    symbol_kind_type yyarg[YYARGS_MAX];
    int yycount = yy_syntax_error_arguments_ (yyctx, yyarg, YYARGS_MAX);

    char const* yyformat = YY_NULLPTR;
    switch (yycount)
      {
#define YYCASE_(N, S)                         \
        case N:                               \
          yyformat = S;                       \
        break
      default: // Avoid compiler warnings.
        YYCASE_ (0, YY_("syntax error"));
        YYCASE_ (1, YY_("syntax error, unexpected %s"));
        YYCASE_ (2, YY_("syntax error, unexpected %s, expecting %s"));
        YYCASE_ (3, YY_("syntax error, unexpected %s, expecting %s or %s"));
        YYCASE_ (4, YY_("syntax error, unexpected %s, expecting %s or %s or %s"));
        YYCASE_ (5, YY_("syntax error, unexpected %s, expecting %s or %s or %s or %s"));
#undef YYCASE_
      }

    std::string yyres;
    // Argument number.
    std::ptrdiff_t yyi = 0;
    for (char const* yyp = yyformat; *yyp; ++yyp)
      if (yyp[0] == '%' && yyp[1] == 's' && yyi < yycount)
        {
          yyres += symbol_name (yyarg[yyi++]);
          ++yyp;
        }
      else
        yyres += *yyp;
    return yyres;
  }


  const signed char Parser::yypact_ninf_ = -41;

  const signed char Parser::yytable_ninf_ = -1;

  const short
  Parser::yypact_[] =
  {
     143,   -15,   245,    14,    36,   245,   -41,   -41,   245,   245,
     245,   245,   256,   -41,   -41,   -41,    60,   -41,   -41,   -41,
     -41,   -41,   -41,   -41,   -41,   -41,   -41,   -41,    90,   -41,
      44,   329,   -41,   -41,   -41,   -41,   -41,   -41,   -41,   -41,
      55,    78,    62,   245,   245,   -41,   -41,   -41,   303,   -41,
      -1,    -1,    -1,   -41,   -41,   -41,   -41,    21,   194,   245,
     -41,   -41,   -41,   245,   245,   245,   245,   245,   245,   245,
     245,   245,   245,   245,   245,   245,   245,   245,   245,   245,
     245,   245,   245,   -41,   329,   -12,   -41,   -11,   -41,   -41,
     -41,    79,   256,   -41,   -41,    61,    72,   375,     4,   355,
     103,   103,   -41,   -41,   -41,   395,   415,   435,    70,    70,
     149,   149,    96,    96,    96,    96,    80,    85,   143,   -41,
     245,   -41,   -41,   -41,   -41,   -41,   -41,   -41,   143,   -41,
     -41,    10,   245,    88,    89,   -41,   -41,   109,   110,   -41,
     -41
  };

  const signed char
  Parser::yydefact_[] =
  {
       0,     0,     0,     0,     0,     0,    20,    21,     0,     0,
       0,     0,     0,    14,    15,    16,    13,    22,    23,    24,
      25,    26,    27,    28,    29,    30,    31,    18,     0,     2,
       0,     8,     9,    17,    19,    10,    41,    42,     7,    11,
       0,    13,     0,     0,     0,    44,    43,    45,     0,    46,
       0,     0,     0,    37,    32,    36,    39,     0,     0,     0,
       1,     3,     6,     0,     0,     0,     0,     0,     0,     0,
       0,     0,     0,     0,     0,     0,     0,     0,     0,     0,
       0,     0,     0,    73,    77,     0,    75,     0,    12,    33,
      34,     0,     0,    38,    65,     0,     0,    66,    78,    79,
      48,    47,    49,    50,    51,    53,    54,    52,    61,    62,
      55,    56,    59,    60,    57,    58,     0,     0,     0,    63,
       0,    67,    35,    40,    64,     4,     5,    71,    74,    76,
      68,    69,     0,     0,     0,    73,    73,     0,     0,    70,
      72
  };

  const signed char
  Parser::yypgoto_[] =
  {
     -41,     1,   -26,    -2,    -4,   -41,    -9,   -40,    37,   -41,
     -41,   -41,   -41,   -41,   -41,   -41,   -41,   -28,   -41,    34,
      32,   -41
  };

  const unsigned char
  Parser::yydefgoto_[] =
  {
       0,    28,    29,    30,    31,    32,    33,    55,    56,    34,
      57,    35,    36,    37,    38,   130,   131,   117,   118,    85,
      86,    39
  };

  const unsigned char
  Parser::yytable_[] =
  {
      42,    45,    61,    54,    46,    47,    48,    49,   119,   121,
      89,    90,    91,    63,    50,    51,   132,   133,    52,    66,
      67,    68,    69,   120,   120,    70,    71,    72,    73,    40,
      74,    75,    76,    43,    77,    78,    79,    80,    81,    84,
      84,    54,    54,    54,    17,    18,    19,    20,    21,    22,
      23,    24,    25,    26,    84,    44,    92,    96,    93,    97,
      98,    99,   100,   101,   102,   103,   104,   105,   106,   107,
     108,   109,   110,   111,   112,   113,   114,   115,    87,    58,
     116,   124,    62,    54,    82,    66,    67,    68,    69,    59,
      60,    70,    95,     1,     2,     3,   120,    58,     4,   122,
       5,    83,    61,     6,     7,     8,     9,   137,   138,    10,
     125,    66,    67,    68,    69,    11,    84,    70,   126,   128,
      68,    69,    74,    75,    70,   127,    12,   135,   136,   123,
     134,    13,    14,    15,    16,    17,    18,    19,    20,    21,
      22,    23,    24,    25,    26,    27,     1,     2,     3,   139,
     140,     4,   129,     5,     0,     0,     6,     7,     8,     9,
       0,     0,    10,     0,    66,    67,    68,    69,    11,     0,
      70,     0,     0,     0,     0,    74,    75,     0,     0,    12,
      78,    79,    80,    81,    13,    14,    15,    16,    17,    18,
      19,    20,    21,    22,    23,    24,    25,    26,    27,     3,
       0,     0,     4,     0,     5,     0,     0,     6,     7,     8,
       9,     0,     0,    10,    94,     0,     0,     0,     0,    11,
       0,     0,     0,     0,     0,     0,     0,     0,     0,     0,
      12,     0,     0,     0,     0,    13,    14,    15,    41,    17,
      18,    19,    20,    21,    22,    23,    24,    25,    26,    27,
       3,     0,     0,     4,     0,     5,     0,     0,     6,     7,
       8,     9,     0,     0,    10,     0,     0,     0,     0,     0,
      11,    50,    51,     0,     0,    52,     0,     0,     0,     0,
       0,    12,     0,     0,     0,     0,    13,    14,    15,    41,
      17,    18,    19,    20,    21,    22,    23,    24,    25,    26,
      27,    17,    18,    19,    20,    21,    22,    23,    24,    25,
      26,    53,    63,     0,    64,    65,     0,     0,    66,    67,
      68,    69,     0,    88,    70,    71,    72,    73,     0,    74,
      75,    76,     0,    77,    78,    79,    80,    81,    63,     0,
      64,    65,     0,     0,    66,    67,    68,    69,     0,     0,
      70,    71,    72,    73,     0,    74,    75,    76,     0,    77,
      78,    79,    80,    81,    63,     0,    64,     0,     0,     0,
      66,    67,    68,    69,     0,     0,    70,    71,    72,    73,
       0,    74,    75,    76,     0,    77,    78,    79,    80,    81,
      66,    67,    68,    69,     0,     0,    70,    71,    72,    73,
       0,    74,    75,    76,     0,    77,    78,    79,    80,    81,
      66,    67,    68,    69,     0,     0,    70,     0,    72,    73,
       0,    74,    75,    76,     0,    77,    78,    79,    80,    81,
      66,    67,    68,    69,     0,     0,    70,     0,     0,    73,
       0,    74,    75,    76,     0,    77,    78,    79,    80,    81,
      66,    67,    68,    69,     0,     0,    70,     0,     0,     0,
       0,    74,    75,    76,     0,    77,    78,    79,    80,    81
  };

  const short
  Parser::yycheck_[] =
  {
       2,     5,    28,    12,     8,     9,    10,    11,    20,    20,
      50,    51,    52,     9,    15,    16,     6,     7,    19,    15,
      16,    17,    18,    35,    35,    21,    22,    23,    24,    44,
      26,    27,    28,    19,    30,    31,    32,    33,    34,    43,
      44,    50,    51,    52,    45,    46,    47,    48,    49,    50,
      51,    52,    53,    54,    58,    19,    35,    59,    37,    63,
      64,    65,    66,    67,    68,    69,    70,    71,    72,    73,
      74,    75,    76,    77,    78,    79,    80,    81,    44,    19,
      82,    20,    38,    92,    29,    15,    16,    17,    18,    29,
       0,    21,    58,     3,     4,     5,    35,    19,     8,    20,
      10,    39,   128,    13,    14,    15,    16,   135,   136,    19,
      38,    15,    16,    17,    18,    25,   120,    21,    38,   118,
      17,    18,    26,    27,    21,    40,    36,    39,    39,    92,
     132,    41,    42,    43,    44,    45,    46,    47,    48,    49,
      50,    51,    52,    53,    54,    55,     3,     4,     5,    40,
      40,     8,   120,    10,    -1,    -1,    13,    14,    15,    16,
      -1,    -1,    19,    -1,    15,    16,    17,    18,    25,    -1,
      21,    -1,    -1,    -1,    -1,    26,    27,    -1,    -1,    36,
      31,    32,    33,    34,    41,    42,    43,    44,    45,    46,
      47,    48,    49,    50,    51,    52,    53,    54,    55,     5,
      -1,    -1,     8,    -1,    10,    -1,    -1,    13,    14,    15,
      16,    -1,    -1,    19,    20,    -1,    -1,    -1,    -1,    25,
      -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,    -1,
      36,    -1,    -1,    -1,    -1,    41,    42,    43,    44,    45,
      46,    47,    48,    49,    50,    51,    52,    53,    54,    55,
       5,    -1,    -1,     8,    -1,    10,    -1,    -1,    13,    14,
      15,    16,    -1,    -1,    19,    -1,    -1,    -1,    -1,    -1,
      25,    15,    16,    -1,    -1,    19,    -1,    -1,    -1,    -1,
      -1,    36,    -1,    -1,    -1,    -1,    41,    42,    43,    44,
      45,    46,    47,    48,    49,    50,    51,    52,    53,    54,
      55,    45,    46,    47,    48,    49,    50,    51,    52,    53,
      54,    55,     9,    -1,    11,    12,    -1,    -1,    15,    16,
      17,    18,    -1,    20,    21,    22,    23,    24,    -1,    26,
      27,    28,    -1,    30,    31,    32,    33,    34,     9,    -1,
      11,    12,    -1,    -1,    15,    16,    17,    18,    -1,    -1,
      21,    22,    23,    24,    -1,    26,    27,    28,    -1,    30,
      31,    32,    33,    34,     9,    -1,    11,    -1,    -1,    -1,
      15,    16,    17,    18,    -1,    -1,    21,    22,    23,    24,
      -1,    26,    27,    28,    -1,    30,    31,    32,    33,    34,
      15,    16,    17,    18,    -1,    -1,    21,    22,    23,    24,
      -1,    26,    27,    28,    -1,    30,    31,    32,    33,    34,
      15,    16,    17,    18,    -1,    -1,    21,    -1,    23,    24,
      -1,    26,    27,    28,    -1,    30,    31,    32,    33,    34,
      15,    16,    17,    18,    -1,    -1,    21,    -1,    -1,    24,
      -1,    26,    27,    28,    -1,    30,    31,    32,    33,    34,
      15,    16,    17,    18,    -1,    -1,    21,    -1,    -1,    -1,
      -1,    26,    27,    28,    -1,    30,    31,    32,    33,    34
  };

  const signed char
  Parser::yystos_[] =
  {
       0,     3,     4,     5,     8,    10,    13,    14,    15,    16,
      19,    25,    36,    41,    42,    43,    44,    45,    46,    47,
      48,    49,    50,    51,    52,    53,    54,    55,    58,    59,
      60,    61,    62,    63,    66,    68,    69,    70,    71,    78,
      44,    44,    60,    19,    19,    61,    61,    61,    61,    61,
      15,    16,    19,    55,    63,    64,    65,    67,    19,    29,
       0,    59,    38,     9,    11,    12,    15,    16,    17,    18,
      21,    22,    23,    24,    26,    27,    28,    30,    31,    32,
      33,    34,    29,    39,    61,    76,    77,    76,    20,    64,
      64,    64,    35,    37,    20,    76,    60,    61,    61,    61,
      61,    61,    61,    61,    61,    61,    61,    61,    61,    61,
      61,    61,    61,    61,    61,    61,    60,    74,    75,    20,
      35,    20,    20,    65,    20,    38,    38,    40,    58,    77,
      72,    73,     6,     7,    60,    39,    39,    74,    74,    40,
      40
  };

  const signed char
  Parser::yyr1_[] =
  {
       0,    57,    58,    58,    59,    59,    59,    59,    60,    61,
      61,    61,    61,    61,    61,    61,    61,    62,    62,    62,
      62,    62,    63,    63,    63,    63,    63,    63,    63,    63,
      63,    63,    64,    64,    64,    64,    65,    65,    66,    67,
      67,    68,    68,    69,    69,    69,    69,    69,    69,    69,
      69,    69,    69,    69,    69,    69,    69,    69,    69,    69,
      69,    69,    69,    70,    70,    70,    70,    70,    71,    72,
      72,    73,    73,    75,    74,    76,    76,    77,    78,    78
  };

  const signed char
  Parser::yyr2_[] =
  {
       0,     2,     1,     2,     4,     5,     2,     1,     1,     1,
       1,     1,     3,     1,     1,     1,     1,     1,     1,     1,
       1,     1,     1,     1,     1,     1,     1,     1,     1,     1,
       1,     1,     1,     2,     2,     3,     1,     1,     3,     1,
       3,     1,     1,     2,     2,     2,     2,     3,     3,     3,
       3,     3,     3,     3,     3,     3,     3,     3,     3,     3,
       3,     3,     3,     4,     4,     3,     3,     4,     6,     1,
       5,     0,     6,     0,     2,     1,     3,     1,     3,     3
  };




#if YYDEBUG
  const short
  Parser::yyrline_[] =
  {
       0,   204,   204,   208,   214,   215,   216,   217,   219,   223,
     224,   225,   226,   227,   235,   236,   237,   241,   242,   243,
     244,   245,   249,   250,   251,   252,   253,   254,   255,   256,
     257,   258,   262,   263,   264,   265,   269,   270,   274,   278,
     283,   293,   294,   299,   300,   301,   302,   303,   304,   305,
     306,   307,   308,   309,   310,   311,   312,   313,   314,   315,
     316,   317,   318,   322,   323,   324,   325,   331,   335,   350,
     351,   358,   359,   367,   367,   371,   375,   382,   386,   387
  };

  void
  Parser::yy_stack_print_ () const
  {
    *yycdebug_ << "Stack now";
    for (stack_type::const_iterator
           i = yystack_.begin (),
           i_end = yystack_.end ();
         i != i_end; ++i)
      *yycdebug_ << ' ' << int (i->state);
    *yycdebug_ << '\n';
  }

  void
  Parser::yy_reduce_print_ (int yyrule) const
  {
    int yylno = yyrline_[yyrule];
    int yynrhs = yyr2_[yyrule];
    // Print the symbols being reduced, and their result.
    *yycdebug_ << "Reducing stack by rule " << yyrule - 1
               << " (line " << yylno << "):\n";
    // The symbols being reduced.
    for (int yyi = 0; yyi < yynrhs; yyi++)
      YY_SYMBOL_PRINT ("   $" << yyi + 1 << " =",
                       yystack_[(yynrhs) - (yyi + 1)]);
  }
#endif // YYDEBUG


#line 10 "parser.yy"
} // athena
#line 2230 "parser.cc"

#line 389 "parser.yy"


void athena::Parser::error(const location_type &l, const std::string &m) {
  jitfusion::Diagnostic diag(jitfusion::Diagnostic::Level::kError, m,
                             jitfusion::SourceLocation{builder.GetSourceCode(), l.begin.line, l.begin.column,
                                                       l.end.line, l.end.column});
  builder.parser_error_message_ = diag.Render();
}
