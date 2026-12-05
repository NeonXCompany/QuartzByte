#include "../../include/compiler/parser.hpp"
#include <stdexcept>
#include <sstream>

namespace quartz {

// ============================================================
//  TOKEN ACCESS HELPERS
// ============================================================
Parser::Parser(std::vector<Token> tokens)
    : tokens_(std::move(tokens)), pos_(0) {}

Token& Parser::current() {
    if (pos_ >= tokens_.size()) return tokens_.back();  // EOF
    return tokens_[pos_];
}

Token& Parser::peek(usize off) {
    usize idx = pos_ + off;
    if (idx >= tokens_.size()) return tokens_.back();
    return tokens_[idx];
}

Token Parser::consume() {
    if (pos_ < tokens_.size()) return tokens_[pos_++];
    return tokens_.back();
}

Token Parser::expect(TokenKind k, const char* msg) {
    if (current().kind != k) {
        push_error(std::string(msg) + " (got '" + current().value + "')", current().loc);
        // Return dummy token so parsing can continue
        return Token(k, current().loc, "");
    }
    return consume();
}

bool Parser::check(TokenKind k) const {
    if (pos_ >= tokens_.size()) return false;
    return tokens_[pos_].kind == k;
}

bool Parser::match(TokenKind k) {
    if (check(k)) { consume(); return true; }
    return false;
}

bool Parser::at_end() const {
    return pos_ >= tokens_.size() || tokens_[pos_].kind == TokenKind::TK_EOF;
}

void Parser::skip_newlines() {
    // Only skip bare newlines — INDENT/DEDENT are structural and must NOT be consumed here
    while (check(TokenKind::TK_NEWLINE))
        consume();
}

void Parser::push_error(const std::string& msg, SourceLoc loc) {
    errors_.emplace_back(QErrorKind::QE_SYNTAX, msg, loc, false);
}

ASTNodePtr Parser::error_node(const std::string& msg) {
    push_error(msg, current().loc);
    auto n = make_node(NodeKind::NK_PROGRAM, current().loc);
    return n;
}

// ============================================================
//  OPERATOR PRECEDENCE (Pratt)
// ============================================================
int Parser::get_prec(TokenKind k) const {
    switch (k) {
        case TokenKind::TK_OR:        return 1;
        case TokenKind::TK_AND:       return 2;
        case TokenKind::TK_PIPE:      return 3;
        case TokenKind::TK_CARET:     return 4;
        case TokenKind::TK_AMP:       return 5;
        case TokenKind::TK_EQ:
        case TokenKind::TK_NEQ:       return 6;
        case TokenKind::TK_LT:
        case TokenKind::TK_GT:
        case TokenKind::TK_LEQ:
        case TokenKind::TK_GEQ:       return 7;
        case TokenKind::TK_LSHIFT:
        case TokenKind::TK_RSHIFT:    return 8;
        case TokenKind::TK_PLUS:
        case TokenKind::TK_MINUS:     return 9;
        case TokenKind::TK_STAR:
        case TokenKind::TK_SLASH:
        case TokenKind::TK_PERCENT:   return 10;
        // TK_CARET already handled above at prec 4 (XOR); for power use POW keyword
        default:                      return -1;
    }
}

bool Parser::is_right_assoc(TokenKind k) const {
    return k == TokenKind::TK_CARET;
}

// ============================================================
//  EXPRESSION PARSING (Pratt)
// ============================================================
ASTNodePtr Parser::parse_expr(int min_prec) {
    ASTNodePtr left = parse_unary();
    
    while (!at_end()) {
        TokenKind op = current().kind;
        int prec = get_prec(op);
        if (prec < min_prec) break;
        
        SourceLoc loc = current().loc;
        consume();
        
        int next_prec = is_right_assoc(op) ? prec : prec + 1;
        ASTNodePtr right = parse_expr(next_prec);
        
        auto node = make_node(NodeKind::NK_BINARY_OP, loc);
        node->op_kind = op;
        node->children.push_back(std::move(left));
        node->children.push_back(std::move(right));
        left = std::move(node);
    }
    
    return left;
}

ASTNodePtr Parser::parse_unary() {
    SourceLoc loc = current().loc;
    
    if (match(TokenKind::TK_MINUS)) {
        auto node = make_node(NodeKind::NK_UNARY_OP, loc);
        node->op_kind = TokenKind::TK_MINUS;
        node->children.push_back(parse_unary());
        return node;
    }
    if (match(TokenKind::TK_BANG) || match(TokenKind::TK_NOT)) {
        auto node = make_node(NodeKind::NK_UNARY_OP, loc);
        node->op_kind = TokenKind::TK_BANG;
        node->children.push_back(parse_unary());
        return node;
    }
    if (match(TokenKind::TK_TILDE)) {
        auto node = make_node(NodeKind::NK_UNARY_OP, loc);
        node->op_kind = TokenKind::TK_TILDE;
        node->children.push_back(parse_unary());
        return node;
    }
    
    return parse_primary();
}

ASTNodePtr Parser::parse_primary() {
    SourceLoc loc = current().loc;
    
    // ---- Keyword built-ins usable as expressions ----
    // These can appear on the RHS of assignments, as function args, etc.
    switch (current().kind) {
        // Math keywords
        case TokenKind::TK_MATH_ABS:    case TokenKind::TK_MATH_SQRT:
        case TokenKind::TK_MATH_SIN:    case TokenKind::TK_MATH_COS:
        case TokenKind::TK_MATH_TAN:    case TokenKind::TK_MATH_LOG:
        case TokenKind::TK_MATH_EXP:    case TokenKind::TK_MATH_FLOOR:
        case TokenKind::TK_MATH_CEIL:   case TokenKind::TK_MATH_ROUND:
        case TokenKind::TK_MATH_FACTORIAL: case TokenKind::TK_MATH_PRIME:
        case TokenKind::TK_MATH_GCD:    case TokenKind::TK_MATH_LCM:
        case TokenKind::TK_MATH_MIN:    case TokenKind::TK_MATH_MAX:
        case TokenKind::TK_MATH_SUM:    case TokenKind::TK_MATH_AVG:
        case TokenKind::TK_MATH_POW:    case TokenKind::TK_MATH_CLAMP:
        case TokenKind::TK_MATH_LERP:   case TokenKind::TK_MATH_FFT:
        case TokenKind::TK_MATH_STDDEV: case TokenKind::TK_MATH_VARIANCE:
        { TokenKind k = current().kind; consume(); return parse_math_keyword(k); }
        // String keywords
        case TokenKind::TK_STR_LEN:    case TokenKind::TK_STR_UPPER:
        case TokenKind::TK_STR_LOWER:  case TokenKind::TK_STR_TRIM:
        case TokenKind::TK_STR_CONCAT: case TokenKind::TK_STR_SLICE:
        case TokenKind::TK_STR_FIND:   case TokenKind::TK_STR_REPLACE:
        case TokenKind::TK_STR_FORMAT: case TokenKind::TK_STR_HASH:
        { TokenKind k = current().kind; consume(); return parse_str_keyword(k); }
        // Built-in call keywords usable in expressions
        case TokenKind::TK_SPLIT: {
            // split(str, delim) → emit as OP_SPLIT, returns array value
            consume();
            return parse_split();
        }
        case TokenKind::TK_INPUT: {
            // input(prompt) → returns string
            consume();
            auto n = make_node(NodeKind::NK_INPUT, loc);
            if (check(TokenKind::TK_LPAREN)) {
                consume();
                if (!check(TokenKind::TK_RPAREN)) n->children.push_back(parse_expr());
                match(TokenKind::TK_RPAREN);
            }
            return n;
        }
        // Data structure constructors as expressions
        case TokenKind::TK_DATA_ARRAY: case TokenKind::TK_DATA_LIST:
        case TokenKind::TK_DATA_MAP:   case TokenKind::TK_DATA_MATRIX:
        case TokenKind::TK_DATA_TENSOR:
        { TokenKind dk = current().kind; consume(); return parse_data_keyword(dk); }

        // cpp_call as expression (v1.3.1 fix — was statement-only before)
        // var x = cpp_call(sqrt, 2.0) now works
        case TokenKind::TK_CPP_CALL:
        case TokenKind::TK_CPP_INCLUDE:
        { return parse_cpp_call(); }  // parse_cpp_call consumes keyword itself

        // Quartz API keywords as expressions (v1.3.1)
        // All api_* calls return a value and can appear on RHS of assignments,
        // as function arguments, in conditions, etc.
        case TokenKind::TK_API_GET:
            consume(); return parse_api_call(NodeKind::NK_API_GET,        OpCode::OP_API_GET,        "api_get",        1, 2);
        case TokenKind::TK_API_POST:
            consume(); return parse_api_call(NodeKind::NK_API_POST,       OpCode::OP_API_POST,       "api_post",       2, 3);
        case TokenKind::TK_API_PUT:
            consume(); return parse_api_call(NodeKind::NK_API_PUT,        OpCode::OP_API_PUT,        "api_put",        2, 3);
        case TokenKind::TK_API_DELETE:
            consume(); return parse_api_call(NodeKind::NK_API_DELETE,     OpCode::OP_API_DELETE,     "api_delete",     1, 2);
        case TokenKind::TK_API_ROUTE:
            consume(); return parse_api_call(NodeKind::NK_API_ROUTE,      OpCode::OP_API_ROUTE,      "api_route",      3, 3);
        case TokenKind::TK_API_SERVE:
            consume(); return parse_api_call(NodeKind::NK_API_SERVE,      OpCode::OP_API_SERVE,      "api_serve",      1, 1);
        case TokenKind::TK_API_JSON:
            consume(); return parse_api_call(NodeKind::NK_API_JSON,       OpCode::OP_API_JSON,       "api_json",       1, 1);
        case TokenKind::TK_API_HEADER:
            consume(); return parse_api_call(NodeKind::NK_API_HEADER,     OpCode::OP_API_HEADER,     "api_header",     2, 2);
        case TokenKind::TK_API_RESPONSE:
            consume(); return parse_api_call(NodeKind::NK_API_RESPONSE,   OpCode::OP_API_RESPONSE,   "api_response",   2, 2);
        case TokenKind::TK_API_MIDDLEWARE:
            consume(); return parse_api_call(NodeKind::NK_API_MIDDLEWARE, OpCode::OP_API_MIDDLEWARE, "api_middleware", 1, 1);
        // ---- v1.2 OOP as expressions ----
        case TokenKind::TK_OOP_THIS:
        case TokenKind::TK_OOP_SELF: {
            auto n = make_node(NodeKind::NK_THIS_REF, loc);
            consume();
            // Chain dot access: this.field, this.method(), this.a.b
            while (check(TokenKind::TK_DOT)) {
                n = parse_field_expr(std::move(n));
            }
            return n;
        }
        case TokenKind::TK_OOP_NEW:
            return parse_new_expr();
        case TokenKind::TK_OOP_TYPEOF:
            return parse_typeof_expr();
        case TokenKind::TK_OOP_INSTANCEOF:
            return parse_instanceof_expr();
        case TokenKind::TK_OOP_CAST:
            return parse_cast_expr();
        case TokenKind::TK_OOP_IS: {
            // val is TypeName — handled as postfix in parse_expr; skip here
            break;
        }
        // ---- v1.2 HW as expressions (for use in RHS: var x = hw_port_in(0x80)) ----
        case TokenKind::TK_HW_REG_READ:
        case TokenKind::TK_HW_PORT_IN:
        case TokenKind::TK_HW_MMIO_MAP:
        case TokenKind::TK_HW_LOAD_ACQUIRE:
        case TokenKind::TK_HW_SPINLOCK_TRY:
        case TokenKind::TK_HW_CAS_LOOP:
        case TokenKind::TK_HW_LL_SC: {
            TokenKind k = current().kind;
            consume();
            auto n = make_node(NodeKind::NK_HW_LOWLEVEL, loc);
            n->op_kind = k;
            if (check(TokenKind::TK_LPAREN)) {
                consume();
                while (!check(TokenKind::TK_RPAREN) && !at_end()) {
                    n->children.push_back(parse_expr());
                    match(TokenKind::TK_COMMA);
                }
                match(TokenKind::TK_RPAREN);
            }
            return n;
        }
        // ---- v1.2 GFX as expressions (var ok = gfx_load("opengl")) ----
        case TokenKind::TK_GFXRENDER_LOAD:
        case TokenKind::TK_GFXRENDER_DETECT:
        case TokenKind::TK_GFXRENDER_CALL:
        case TokenKind::TK_GFXRENDER_PASS:
        case TokenKind::TK_GFXRENDER_SYNC: {
            TokenKind k = current().kind;
            consume();
            auto n = make_node(NodeKind::NK_GFXRENDER_OP, loc);
            n->op_kind = k;
            if (check(TokenKind::TK_LPAREN)) {
                consume();
                while (!check(TokenKind::TK_RPAREN) && !at_end()) {
                    n->children.push_back(parse_expr());
                    match(TokenKind::TK_COMMA);
                }
                match(TokenKind::TK_RPAREN);
            }
            return n;
        }
        // ---- inline_cpp as expression ----
        case TokenKind::TK_CPP_INLINE: {
            consume();
            auto n = make_node(NodeKind::NK_CPP_INLINE, loc);
            match(TokenKind::TK_COLON);
            if (check(TokenKind::TK_STRING_LIT)) {
                n->cpp_code = current().value; consume();
            } else {
                std::string code;
                while (!at_end() && !check(TokenKind::TK_NEWLINE)) {
                    code += current().value + " "; consume();
                }
                n->cpp_code = code;
            }
            return n;
        }
        default: break;
    }
    
    switch (current().kind) {
        case TokenKind::TK_INT_LIT: {
            auto n = make_int(current().int_val, loc);
            consume();
            return n;
        }
        case TokenKind::TK_FLOAT_LIT: {
            auto n = make_float(current().float_val, loc);
            consume();
            return n;
        }
        case TokenKind::TK_STRING_LIT: {
            auto n = make_str(current().value, loc);
            consume();
            return n;
        }
        case TokenKind::TK_TRUE: {
            auto n = make_bool(true, loc);
            consume();
            return n;
        }
        case TokenKind::TK_FALSE: {
            auto n = make_bool(false, loc);
            consume();
            return n;
        }
        case TokenKind::TK_NAN: {
            auto n = make_node(NodeKind::NK_NAN_LITERAL, loc);
            consume();
            return n;
        }
        case TokenKind::TK_LPAREN: {
            consume();
            auto e = parse_expr();
            match(TokenKind::TK_RPAREN);
            return e;
        }
        case TokenKind::TK_LBRACKET: {
            return parse_array_literal();
        }
        case TokenKind::TK_LBRACE: {
            return parse_map_literal();
        }
        case TokenKind::TK_IDENT: {
            std::string name = current().value;
            consume();
            // Check for function call
            if (check(TokenKind::TK_LPAREN)) {
                return parse_func_call(name, loc);
            }
            auto n = make_ident(name, loc);
            // Field access / index
            while (check(TokenKind::TK_DOT) || check(TokenKind::TK_LBRACKET)) {
                if (check(TokenKind::TK_DOT)) {
                    n = parse_field_expr(std::move(n));
                } else {
                    n = parse_index_expr(std::move(n));
                }
            }
            return n;
        }
        default:
            break;
    }
    
    // Fallback
    auto n = make_node(NodeKind::NK_NONE_LITERAL, loc);
    if (!at_end()) consume();  // skip unknown
    return n;
}

ASTNodePtr Parser::parse_array_literal() {
    SourceLoc loc = current().loc;
    expect(TokenKind::TK_LBRACKET, "Expected '['");
    auto n = make_node(NodeKind::NK_ARRAY_LITERAL, loc);
    while (!at_end() && !check(TokenKind::TK_RBRACKET)) {
        // skip whitespace/newlines inside brackets
        while (check(TokenKind::TK_NEWLINE) || check(TokenKind::TK_INDENT) || check(TokenKind::TK_DEDENT))
            consume();
        if (check(TokenKind::TK_RBRACKET)) break;
        n->children.push_back(parse_expr());
        while (check(TokenKind::TK_NEWLINE) || check(TokenKind::TK_INDENT) || check(TokenKind::TK_DEDENT))
            consume();
        if (!match(TokenKind::TK_COMMA)) break;
    }
    // skip trailing whitespace
    while (check(TokenKind::TK_NEWLINE) || check(TokenKind::TK_INDENT) || check(TokenKind::TK_DEDENT))
        consume();
    match(TokenKind::TK_RBRACKET);
    return n;
}

ASTNodePtr Parser::parse_map_literal() {
    SourceLoc loc = current().loc;
    expect(TokenKind::TK_LBRACE, "Expected '{'");
    auto n = make_node(NodeKind::NK_MAP_LITERAL, loc);
    while (!at_end() && !check(TokenKind::TK_RBRACE)) {
        while (check(TokenKind::TK_NEWLINE) || check(TokenKind::TK_INDENT) || check(TokenKind::TK_DEDENT)) consume();
        if (check(TokenKind::TK_RBRACE)) break;
        n->children.push_back(parse_expr());   // key
        expect(TokenKind::TK_COLON, "Expected ':'");
        n->children.push_back(parse_expr());   // value
        while (check(TokenKind::TK_NEWLINE) || check(TokenKind::TK_INDENT) || check(TokenKind::TK_DEDENT)) consume();
        if (!match(TokenKind::TK_COMMA)) break;
    }
    match(TokenKind::TK_RBRACE);
    return n;
}

ASTNodePtr Parser::parse_call_expr(ASTNodePtr callee) {
    SourceLoc loc = current().loc;
    expect(TokenKind::TK_LPAREN, "Expected '('");
    auto n = make_node(NodeKind::NK_FUNC_CALL, loc);
    n->str_val = callee->str_val;
    auto args = parse_arg_list();
    for (auto& a : args) n->children.push_back(std::move(a));
    match(TokenKind::TK_RPAREN);
    return n;
}

ASTNodePtr Parser::parse_index_expr(ASTNodePtr base) {
    SourceLoc loc = current().loc;
    expect(TokenKind::TK_LBRACKET, "Expected '['");
    auto n = make_node(NodeKind::NK_INDEX, loc);
    n->children.push_back(std::move(base));
    n->children.push_back(parse_expr());
    match(TokenKind::TK_RBRACKET);
    return n;
}

ASTNodePtr Parser::parse_field_expr(ASTNodePtr base) {
    SourceLoc loc = current().loc;
    expect(TokenKind::TK_DOT, "Expected '.'");
    auto n = make_node(NodeKind::NK_FIELD_ACCESS, loc);
    n->children.push_back(std::move(base));   // child[0] = object
    n->str_val = current().value;              // field / method name
    consume();

    // If followed by '(' → method call: is_variadic=true signals method call
    if (check(TokenKind::TK_LPAREN)) {
        n->is_variadic = true;  // signals this is a method CALL not a field GET
        consume();
        while (!check(TokenKind::TK_RPAREN) && !at_end() && !check(TokenKind::TK_NEWLINE)) {
            n->children.push_back(parse_expr());
            match(TokenKind::TK_COMMA);
        }
        match(TokenKind::TK_RPAREN);
    }

    // Chain: h.a.b.c()
    while (check(TokenKind::TK_DOT)) {
        n = parse_field_expr(std::move(n));
    }

    return n;
}

std::vector<ASTNodePtr> Parser::parse_arg_list() {
    std::vector<ASTNodePtr> args;
    while (!at_end() && !check(TokenKind::TK_RPAREN) && !check(TokenKind::TK_NEWLINE)) {
        args.push_back(parse_expr());
        if (!match(TokenKind::TK_COMMA)) break;
    }
    return args;
}

std::vector<std::string> Parser::parse_param_list() {
    std::vector<std::string> params;
    expect(TokenKind::TK_LPAREN, "Expected '(' in param list");
    while (!at_end() && !check(TokenKind::TK_RPAREN)) {
        if (check(TokenKind::TK_IDENT)) {
            params.push_back(current().value);
            consume();
        }
        if (!match(TokenKind::TK_COMMA)) break;
    }
    match(TokenKind::TK_RPAREN);
    return params;
}

ASTNodePtr Parser::parse_func_call(std::string name, SourceLoc loc) {
    expect(TokenKind::TK_LPAREN, "Expected '(' in function call");
    auto n = make_node(NodeKind::NK_FUNC_CALL, loc);
    n->str_val = name;
    auto args = parse_arg_list();
    for (auto& a : args) n->children.push_back(std::move(a));
    match(TokenKind::TK_RPAREN);
    return n;
}

ASTNodePtr Parser::parse_math_keyword(TokenKind k) {
    SourceLoc loc = current().loc;
    // Map keyword → native function name
    static const std::unordered_map<TokenKind, std::string> MATH_NAMES = {
        {TokenKind::TK_MATH_ABS,       "abs"},
        {TokenKind::TK_MATH_SQRT,      "sqrt"},
        {TokenKind::TK_MATH_SIN,       "sin"},
        {TokenKind::TK_MATH_COS,       "cos"},
        {TokenKind::TK_MATH_TAN,       "tan"},
        {TokenKind::TK_MATH_LOG,       "log"},
        {TokenKind::TK_MATH_EXP,       "exp"},
        {TokenKind::TK_MATH_FLOOR,     "floor"},
        {TokenKind::TK_MATH_CEIL,      "ceil"},
        {TokenKind::TK_MATH_ROUND,     "round"},
        {TokenKind::TK_MATH_FACTORIAL, "factorial"},
        {TokenKind::TK_MATH_PRIME,     "prime"},
        {TokenKind::TK_MATH_GCD,       "gcd"},
        {TokenKind::TK_MATH_LCM,       "lcm"},
        {TokenKind::TK_MATH_MIN,       "min"},
        {TokenKind::TK_MATH_MAX,       "max"},
        {TokenKind::TK_MATH_SUM,       "sum"},
        {TokenKind::TK_MATH_AVG,       "avg"},
        {TokenKind::TK_MATH_POW,       "pow"},
        {TokenKind::TK_MATH_CLAMP,     "clamp"},
        {TokenKind::TK_MATH_LERP,      "lerp"},
        {TokenKind::TK_MATH_FFT,       "fft"},
        {TokenKind::TK_MATH_STDDEV,    "stddev"},
        {TokenKind::TK_MATH_VARIANCE,  "stddev"},
    };
    auto it = MATH_NAMES.find(k);
    std::string fn = (it != MATH_NAMES.end()) ? it->second : "abs";
    return parse_func_call(fn, loc);
}

ASTNodePtr Parser::parse_str_keyword(TokenKind k) {
    SourceLoc loc = current().loc;
    static const std::unordered_map<TokenKind, std::string> STR_NAMES = {
        {TokenKind::TK_STR_LEN,     "strlen"},
        {TokenKind::TK_STR_UPPER,   "strupper"},
        {TokenKind::TK_STR_LOWER,   "strlower"},
        {TokenKind::TK_STR_TRIM,    "strtrim"},
        {TokenKind::TK_STR_CONCAT,  "strconcat"},
        {TokenKind::TK_STR_SLICE,   "strslice"},
        {TokenKind::TK_STR_FIND,    "strfind"},
        {TokenKind::TK_STR_REPLACE, "strreplace"},
        {TokenKind::TK_STR_FORMAT,  "strformat"},
        {TokenKind::TK_STR_HASH,    "strhash"},
    };
    auto it = STR_NAMES.find(k);
    std::string fn = (it != STR_NAMES.end()) ? it->second : "strlen";
    return parse_func_call(fn, loc);
}

ASTNodePtr Parser::parse_data_keyword(TokenKind k) {
    SourceLoc loc = current().loc;
    // Array / list / map creation
    auto n = make_node(NodeKind::NK_ARRAY_DECL, loc);
    if (check(TokenKind::TK_LPAREN)) {
        consume();
        auto args = parse_arg_list();
        for (auto& a : args) n->children.push_back(std::move(a));
        match(TokenKind::TK_RPAREN);
    }
    return n;
}

// ============================================================
//  STATEMENT PARSING
// ============================================================
ASTNodePtr Parser::parse_program() {
    auto root = make_node(NodeKind::NK_PROGRAM, {0, 0, 0, "<program>"});
    skip_newlines();
    
    // Expect int main():
    if (!check(TokenKind::TK_INT_MAIN)) {
        push_error("Program must start with 'int main():'", current().loc);
    } else {
        consume();
    }
    skip_newlines();
    
    // Parse body
    if (check(TokenKind::TK_INDENT)) consume();
    
    while (!at_end()) {
        skip_newlines();
        if (at_end()) break;
        if (check(TokenKind::TK_DEDENT)) { consume(); break; }
        auto stmt = parse_statement();
        if (stmt) root->children.push_back(std::move(stmt));
    }
    
    return root;
}

ASTNodePtr Parser::parse() {
    return parse_program();
}

// v1.3: parse_header — parse a .qh file (function definitions only)
// No 'int main():' required. All top-level items must be func definitions
// or other top-level statements (var, import, using).
ASTNodePtr Parser::parse_header() {
    auto root = make_node(NodeKind::NK_PROGRAM, {0, 0, 0, "<header>"});
    skip_newlines();

    while (!at_end()) {
        skip_newlines();
        if (at_end()) break;
        // .qh files only allow func definitions at top-level
        if (check(TokenKind::TK_FUNC)) {
            auto stmt = parse_func_def();
            if (stmt) root->children.push_back(std::move(stmt));
        } else if (check(TokenKind::TK_VAR)) {
            auto stmt = parse_var_decl();
            if (stmt) root->children.push_back(std::move(stmt));
        } else if (check(TokenKind::TK_IMPORT)) {
            auto stmt = parse_import();
            if (stmt) root->children.push_back(std::move(stmt));
        } else if (check(TokenKind::TK_USING)) {
            auto stmt = parse_using();
            if (stmt) root->children.push_back(std::move(stmt));
        } else if (check(TokenKind::TK_QH_INCLUDE)) {
            auto stmt = parse_qh_include();
            if (stmt) root->children.push_back(std::move(stmt));
        } else if (check(TokenKind::TK_NEWLINE) || check(TokenKind::TK_DEDENT)) {
            consume();
        } else {
            // Skip unexpected token with error
            push_error("Only 'func' definitions are allowed at top-level in .qh files", current().loc);
            consume();
        }
    }

    return root;
}

ASTNodePtr Parser::parse_block() {
    auto block = make_node(NodeKind::NK_BLOCK, current().loc);
    if (check(TokenKind::TK_INDENT)) consume();
    
    while (!at_end() && !check(TokenKind::TK_DEDENT) && !check(TokenKind::TK_END_BANG)) {
        skip_newlines();
        if (at_end() || check(TokenKind::TK_DEDENT) || check(TokenKind::TK_END_BANG)) break;
        auto stmt = parse_statement();
        if (stmt) block->children.push_back(std::move(stmt));
    }
    
    if (check(TokenKind::TK_DEDENT)) consume();
    return block;
}

ASTNodePtr Parser::parse_statement() {
    skip_newlines();
    if (at_end()) return nullptr;
    
    SourceLoc loc = current().loc;
    TokenKind k = current().kind;
    
    switch (k) {
        case TokenKind::TK_VAR:         return parse_var_decl();
        case TokenKind::TK_FUNC:        return parse_func_def();
        case TokenKind::TK_RETURN:      return parse_return();
        case TokenKind::TK_IF:          return parse_if();
        case TokenKind::TK_LOOP:        return parse_loop();
        case TokenKind::TK_FOR:         return parse_for();
        case TokenKind::TK_WHILE:       return parse_while();
        case TokenKind::TK_FOREACH:     return parse_foreach();
        case TokenKind::TK_REPEAT:      return parse_repeat();
        case TokenKind::TK_BREAK:       return parse_break();
        case TokenKind::TK_CONTINUE:    return parse_continue();
        case TokenKind::TK_IMPORT:      return parse_import();
        case TokenKind::TK_USING:       return parse_using();
        case TokenKind::TK_QH_INCLUDE:  return parse_qh_include();
        // Quartz API (v1.3.1) — consume keyword then delegate to parse_api_call
        case TokenKind::TK_API_GET:        consume(); return parse_api_call(NodeKind::NK_API_GET,        OpCode::OP_API_GET,        "api_get",        1, 2);
        case TokenKind::TK_API_POST:       consume(); return parse_api_call(NodeKind::NK_API_POST,       OpCode::OP_API_POST,       "api_post",       2, 3);
        case TokenKind::TK_API_PUT:        consume(); return parse_api_call(NodeKind::NK_API_PUT,        OpCode::OP_API_PUT,        "api_put",        2, 3);
        case TokenKind::TK_API_DELETE:     consume(); return parse_api_call(NodeKind::NK_API_DELETE,     OpCode::OP_API_DELETE,     "api_delete",     1, 2);
        case TokenKind::TK_API_ROUTE:      consume(); return parse_api_call(NodeKind::NK_API_ROUTE,      OpCode::OP_API_ROUTE,      "api_route",      3, 3);
        case TokenKind::TK_API_SERVE:      consume(); return parse_api_call(NodeKind::NK_API_SERVE,      OpCode::OP_API_SERVE,      "api_serve",      1, 1);
        case TokenKind::TK_API_JSON:       consume(); return parse_api_call(NodeKind::NK_API_JSON,       OpCode::OP_API_JSON,       "api_json",       1, 1);
        case TokenKind::TK_API_HEADER:     consume(); return parse_api_call(NodeKind::NK_API_HEADER,     OpCode::OP_API_HEADER,     "api_header",     2, 2);
        case TokenKind::TK_API_RESPONSE:   consume(); return parse_api_call(NodeKind::NK_API_RESPONSE,   OpCode::OP_API_RESPONSE,   "api_response",   2, 2);
        case TokenKind::TK_API_MIDDLEWARE: consume(); return parse_api_call(NodeKind::NK_API_MIDDLEWARE, OpCode::OP_API_MIDDLEWARE, "api_middleware", 1, 1);
        case TokenKind::TK_PRINT:       return parse_print();
        case TokenKind::TK_INPUT: {
            // var x = input(...)
            return parse_var_decl();
        }
        case TokenKind::TK_SPLIT: {
            consume();  // consume 'split' keyword
            auto stmt = parse_split();
            match(TokenKind::TK_NEWLINE);
            return stmt;
        }
        case TokenKind::TK_POINT:       return parse_point();
        case TokenKind::TK_SAVE:        return parse_save();
        case TokenKind::TK_MOV:         return parse_mov();
        case TokenKind::TK_UTIL: {
            consume();
            expect(TokenKind::TK_DOUBLE_COLON, "Expected '::' after util");
            return parse_util();
        }
        case TokenKind::TK_GPU_RENDER: {
            consume();
            expect(TokenKind::TK_DOUBLE_COLON, "Expected '::' after GPUrender");
            return parse_gpu_render();
        }
        case TokenKind::TK_WAIT:        return parse_wait();
        case TokenKind::TK_END_BANG:    consume(); return nullptr;
        
        // Data structure declarations
        case TokenKind::TK_DATA_ARRAY:
        case TokenKind::TK_DATA_LIST:
        case TokenKind::TK_DATA_MAP:
        case TokenKind::TK_DATA_MATRIX:
        case TokenKind::TK_DATA_TENSOR:
        {
            TokenKind dk = current().kind;
            consume();
            return parse_data_keyword(dk);
        }
        
        // HW/CPU/GPU/MEM/File ops as statements
        case TokenKind::TK_HW_READ:  case TokenKind::TK_HW_WRITE:  {
            TokenKind hk = current().kind; consume();
            return parse_hw_op(hk);
        }
        case TokenKind::TK_CPU_FENCE: case TokenKind::TK_CPU_PAUSE:
        case TokenKind::TK_CPU_RDTSC: case TokenKind::TK_CPU_SYSCALL:
        {
            TokenKind ck = current().kind; consume();
            return parse_cpu_op(ck);
        }
        case TokenKind::TK_GPU_INIT: case TokenKind::TK_GPU_DRAW:
        case TokenKind::TK_GPU_DISPATCH: case TokenKind::TK_GPU_SHADER:
        {
            TokenKind gk = current().kind; consume();
            return parse_gpu_op(gk);
        }
        case TokenKind::TK_MEM_ALLOC: case TokenKind::TK_MEM_FREE:
        {
            TokenKind mk = current().kind; consume();
            return parse_mem_op(mk);
        }
        case TokenKind::TK_FILE_OPEN: case TokenKind::TK_FILE_READ:
        case TokenKind::TK_FILE_WRITE: case TokenKind::TK_FILE_READ_ALL:
        {
            TokenKind fk = current().kind; consume();
            return parse_file_op(fk);
        }
        case TokenKind::TK_CPP_CALL:
        case TokenKind::TK_CPP_INCLUDE: return parse_cpp_call();
        // OOP (v1.2)
        case TokenKind::TK_OOP_CLASS:   return parse_class_def();
        case TokenKind::TK_OOP_NEW:     return parse_new_expr_stmt();
        // Inline C++ (v1.2)
        case TokenKind::TK_CPP_INLINE:       return parse_cpp_inline();
        case TokenKind::TK_CPP_INLINE_BLOCK: return parse_cpp_inline_block();
        // Graphic Renderer (v1.2)
        case TokenKind::TK_GFXRENDER_LOAD:   return parse_gfx_op(TokenKind::TK_GFXRENDER_LOAD);
        case TokenKind::TK_GFXRENDER_DETECT: return parse_gfx_op(TokenKind::TK_GFXRENDER_DETECT);
        case TokenKind::TK_GFXRENDER_CALL:   return parse_gfx_op(TokenKind::TK_GFXRENDER_CALL);
        case TokenKind::TK_GFXRENDER_PASS:   return parse_gfx_op(TokenKind::TK_GFXRENDER_PASS);
        case TokenKind::TK_GFXRENDER_SYNC:   return parse_gfx_op(TokenKind::TK_GFXRENDER_SYNC);
        // Low-level HW (v1.2 — 34 new)
        case TokenKind::TK_HW_REG_READ:
        case TokenKind::TK_HW_REG_WRITE:
        case TokenKind::TK_HW_PORT_IN:
        case TokenKind::TK_HW_PORT_OUT:
        case TokenKind::TK_HW_MMIO_MAP:
        case TokenKind::TK_HW_MMIO_UNMAP:
        case TokenKind::TK_HW_CACHE_INV:
        case TokenKind::TK_HW_CACHE_CLEAN:
        case TokenKind::TK_HW_TLB_INV:
        case TokenKind::TK_HW_FENCE_SY:
        case TokenKind::TK_HW_FENCE_ST:
        case TokenKind::TK_HW_FENCE_LD:
        case TokenKind::TK_HW_BARRIER_ISB:
        case TokenKind::TK_HW_BARRIER_DSB:
        case TokenKind::TK_HW_BARRIER_DMB:
        case TokenKind::TK_HW_PREFETCH_L1:
        case TokenKind::TK_HW_PREFETCH_L2:
        case TokenKind::TK_HW_PREFETCH_L3:
        case TokenKind::TK_HW_ATOMIC_OR:
        case TokenKind::TK_HW_ATOMIC_AND:
        case TokenKind::TK_HW_ATOMIC_XOR:
        case TokenKind::TK_HW_ATOMIC_NAND:
        case TokenKind::TK_HW_ATOMIC_MIN:
        case TokenKind::TK_HW_ATOMIC_MAX:
        case TokenKind::TK_HW_SPINLOCK_INIT:
        case TokenKind::TK_HW_SPINLOCK_LOCK:
        case TokenKind::TK_HW_SPINLOCK_UNLOCK:
        case TokenKind::TK_HW_SPINLOCK_TRY:
        case TokenKind::TK_HW_CAS_LOOP:
        case TokenKind::TK_HW_LL_SC:
        case TokenKind::TK_HW_LOAD_ACQUIRE:
        case TokenKind::TK_HW_STORE_RELEASE:
        case TokenKind::TK_HW_WFE:
        case TokenKind::TK_HW_SEV:        return parse_hw_lowlevel();
        
        case TokenKind::TK_ML_OP:       return parse_ml_op(k);

        // ---- v1.2: this.field / self.field as statement ----
        case TokenKind::TK_OOP_THIS:
        case TokenKind::TK_OOP_SELF: {
            auto this_node = make_node(NodeKind::NK_THIS_REF, loc);
            consume(); // 'this' or 'self'
            if (check(TokenKind::TK_DOT)) {
                ASTNodePtr chain = parse_field_expr(std::move(this_node));
                // Assignment: this.field = val
                if (check(TokenKind::TK_ASSIGN)) {
                    consume();
                    auto rhs = parse_expr();
                    chain->is_variadic = false;
                    chain->children.push_back(std::move(rhs));
                }
                match(TokenKind::TK_NEWLINE);
                return chain;
            }
            match(TokenKind::TK_NEWLINE);
            return this_node;
        }

        // ---- v1.2: delete obj ----
        case TokenKind::TK_OOP_DELETE: {
            consume();
            auto n = make_node(NodeKind::NK_CLASS_DELETE, loc);
            if (!at_end() && !check(TokenKind::TK_NEWLINE)) {
                n->children.push_back(parse_expr());
            }
            match(TokenKind::TK_NEWLINE);
            return n;
        }

        case TokenKind::TK_ASM_BLOCK:   return parse_asm_block();
        
        // Math expressions as statements (util-style)
        case TokenKind::TK_MATH_ABS:    case TokenKind::TK_MATH_SQRT:
        case TokenKind::TK_MATH_FFT:    case TokenKind::TK_MATH_IFFT:
        {
            auto expr = parse_expr();
            match(TokenKind::TK_NEWLINE);
            return expr;
        }
        
        default: {
            // Could be: ident = expr  |  ident(args)  |  expr
            if (k == TokenKind::TK_IDENT) {
                std::string name = current().value;
                consume();

                // ---- v1.2 Dot notation: obj.method() / obj.field = val ----
                if (check(TokenKind::TK_DOT)) {
                    auto base = make_ident(name, loc);
                    ASTNodePtr chain = parse_field_expr(std::move(base));
                    // Handle assignment: obj.field = val
                    if (check(TokenKind::TK_ASSIGN)) {
                        consume();
                        auto rhs = parse_expr();
                        chain->is_variadic = false; // mark as SET not GET
                        chain->children.push_back(std::move(rhs));
                    }
                    match(TokenKind::TK_NEWLINE);
                    return chain;
                }

                // ---- Dot-qualified call: ClassName.staticMethod() ----
                // Index assignment: arr[i] = val
                if (check(TokenKind::TK_LBRACKET)) {
                    consume();
                    auto idx = parse_expr();
                    match(TokenKind::TK_RBRACKET);
                    if (check(TokenKind::TK_ASSIGN)) {
                        consume();
                        auto rhs = parse_expr();
                        // NK_ASSIGN with str_val=name, children=[idx, rhs]
                        auto n = make_node(NodeKind::NK_ASSIGN, loc);
                        n->str_val = name;
                        n->op_kind = TokenKind::TK_LBRACKET;  // signals index-assign
                        n->children.push_back(std::move(idx));
                        n->children.push_back(std::move(rhs));
                        match(TokenKind::TK_NEWLINE);
                        return n;
                    }
                    // Otherwise index-read expression followed by something else
                    auto base = make_ident(name, loc);
                    auto idxn = make_node(NodeKind::NK_INDEX, loc);
                    idxn->children.push_back(std::move(base));
                    idxn->children.push_back(std::move(idx));
                    match(TokenKind::TK_NEWLINE);
                    return idxn;
                }
            // Assignment?
                if (check(TokenKind::TK_ASSIGN)) {
                    consume();
                    auto rhs = parse_expr();
                    auto n = make_node(NodeKind::NK_ASSIGN, loc);
                    n->str_val = name;
                    n->children.push_back(std::move(rhs));
                    match(TokenKind::TK_NEWLINE);
                    return n;
                }
                // Compound assignment?
                if (check(TokenKind::TK_PLUS_ASSIGN) || check(TokenKind::TK_MINUS_ASSIGN) ||
                    check(TokenKind::TK_STAR_ASSIGN) || check(TokenKind::TK_SLASH_ASSIGN)) {
                    TokenKind op = current().kind;
                    consume();
                    auto rhs = parse_expr();
                    auto n = make_node(NodeKind::NK_ASSIGN, loc);
                    n->str_val = name;
                    n->op_kind = op;
                    n->children.push_back(std::move(rhs));
                    match(TokenKind::TK_NEWLINE);
                    return n;
                }
                // Function call as statement
                if (check(TokenKind::TK_LPAREN)) {
                    auto call = parse_func_call(name, loc);
                    match(TokenKind::TK_NEWLINE);
                    return call;
                }
                // Bare identifier expression
                auto ident = make_ident(name, loc);
                match(TokenKind::TK_NEWLINE);
                return ident;
            }
            
            // Generic expression statement
            auto expr = parse_expr();
            match(TokenKind::TK_NEWLINE);
            return expr;
        }
    }
}

// ============================================================
//  SPECIFIC STATEMENT PARSERS
// ============================================================
ASTNodePtr Parser::parse_var_decl() {
    SourceLoc loc = current().loc;
    // var name = value  |  var name = input(...)
    expect(TokenKind::TK_VAR, "Expected 'var'");
    
    std::string name = current().value;
    consume();
    
    auto n = make_node(NodeKind::NK_VAR_DECL, loc);
    n->str_val = name;
    
    if (match(TokenKind::TK_ASSIGN)) {
        // var name = input(prompt)  — special case
        if (check(TokenKind::TK_INPUT)) {
            consume();
            auto inp = make_node(NodeKind::NK_INPUT, loc);
            if (check(TokenKind::TK_LPAREN)) {
                consume();
                if (!check(TokenKind::TK_RPAREN)) inp->children.push_back(parse_expr());
                match(TokenKind::TK_RPAREN);
            }
            n->children.push_back(std::move(inp));
        } else {
            n->children.push_back(parse_expr());
        }
    }
    
    match(TokenKind::TK_NEWLINE);
    return n;
}

ASTNodePtr Parser::parse_func_def() {
    SourceLoc loc = current().loc;
    expect(TokenKind::TK_FUNC, "Expected 'func'");
    
    std::string name = current().value;
    consume();
    
    expect(TokenKind::TK_COLON, "Expected ':' after function name");
    
    auto n = make_node(NodeKind::NK_FUNC_DEF, loc);
    n->func_name = name;
    n->str_val   = name;
    
    skip_newlines();
    
    // Parse body until end!
    auto body = make_node(NodeKind::NK_BLOCK, current().loc);
    if (check(TokenKind::TK_INDENT)) consume();
    
    while (!at_end() && !check(TokenKind::TK_END_BANG) && !check(TokenKind::TK_DEDENT)) {
        skip_newlines();
        if (at_end() || check(TokenKind::TK_END_BANG) || check(TokenKind::TK_DEDENT)) break;
        auto stmt = parse_statement();
        if (stmt) body->children.push_back(std::move(stmt));
    }
    if (check(TokenKind::TK_DEDENT)) consume();
    if (check(TokenKind::TK_END_BANG)) consume();
    
    n->children.push_back(std::move(body));
    match(TokenKind::TK_NEWLINE);
    return n;
}

ASTNodePtr Parser::parse_return() {
    SourceLoc loc = current().loc;
    consume();  // 'return'
    auto n = make_node(NodeKind::NK_RETURN, loc);
    if (!check(TokenKind::TK_NEWLINE) && !at_end())
        n->children.push_back(parse_expr());
    match(TokenKind::TK_NEWLINE);
    return n;
}

ASTNodePtr Parser::parse_if() {
    SourceLoc loc = current().loc;
    consume();  // 'if'
    auto n = make_node(NodeKind::NK_IF, loc);
    n->children.push_back(parse_expr());   // condition
    match(TokenKind::TK_COLON);
    skip_newlines();
    n->children.push_back(parse_block());   // then-body
    
    // else branch
    skip_newlines();
    if (check(TokenKind::TK_ELSE)) {
        consume();
        match(TokenKind::TK_COLON);
        skip_newlines();
        n->children.push_back(parse_block());
    }
    return n;
}

ASTNodePtr Parser::parse_loop() {
    SourceLoc loc = current().loc;
    consume();  // 'loop'
    auto n = make_node(NodeKind::NK_LOOP, loc);
    match(TokenKind::TK_COLON);
    skip_newlines();
    n->children.push_back(parse_block());
    return n;
}

ASTNodePtr Parser::parse_for() {
    SourceLoc loc = current().loc;
    consume();  // 'for'
    auto n = make_node(NodeKind::NK_FOR, loc);
    
    // for var in range/array:
    std::string var_name = current().value;
    n->str_val = var_name;
    consume();
    
    if (match(TokenKind::TK_FROM) || (current().value == "in" && consume().kind != TokenKind::TK_EOF)) {
        n->children.push_back(parse_expr());  // iterable
    }
    match(TokenKind::TK_COLON);
    skip_newlines();
    n->children.push_back(parse_block());
    return n;
}

ASTNodePtr Parser::parse_while() {
    SourceLoc loc = current().loc;
    consume();  // 'while'
    auto n = make_node(NodeKind::NK_WHILE, loc);
    n->children.push_back(parse_expr());   // condition
    match(TokenKind::TK_COLON);
    skip_newlines();
    n->children.push_back(parse_block());
    return n;
}

ASTNodePtr Parser::parse_foreach() {
    SourceLoc loc = current().loc;
    consume();  // 'foreach'
    auto n = make_node(NodeKind::NK_FOREACH, loc);
    n->str_val = current().value;
    consume();
    if (current().value == "in") consume();
    n->children.push_back(parse_expr());
    match(TokenKind::TK_COLON);
    skip_newlines();
    n->children.push_back(parse_block());
    return n;
}

ASTNodePtr Parser::parse_repeat() {
    SourceLoc loc = current().loc;
    consume();  // 'repeat'
    auto n = make_node(NodeKind::NK_REPEAT, loc);
    n->children.push_back(parse_expr());   // count
    match(TokenKind::TK_TIMES);
    match(TokenKind::TK_COLON);
    skip_newlines();
    n->children.push_back(parse_block());
    return n;
}

ASTNodePtr Parser::parse_break() {
    SourceLoc loc = current().loc;
    consume();
    match(TokenKind::TK_NEWLINE);
    return make_node(NodeKind::NK_BREAK, loc);
}

ASTNodePtr Parser::parse_continue() {
    SourceLoc loc = current().loc;
    consume();
    match(TokenKind::TK_NEWLINE);
    return make_node(NodeKind::NK_CONTINUE, loc);
}

ASTNodePtr Parser::parse_import() {
    SourceLoc loc = current().loc;
    consume();
    auto n = make_node(NodeKind::NK_IMPORT, loc);
    n->str_val = current().value;
    consume();
    match(TokenKind::TK_NEWLINE);
    return n;
}

ASTNodePtr Parser::parse_using() {
    SourceLoc loc = current().loc;
    consume();
    auto n = make_node(NodeKind::NK_USING, loc);
    if (check(TokenKind::TK_LPAREN)) {
        consume();
        n->str_val = current().value;
        consume();
        match(TokenKind::TK_RPAREN);
    } else {
        n->str_val = current().value;
        consume();
    }
    match(TokenKind::TK_NEWLINE);
    return n;
}

// v1.3.1: Generic API call parser
// Parses: api_xxx(arg1, arg2, ...)
// Builds an NK_API_* node with children = arguments.
// op is stored in str_val for codegen dispatch.
ASTNodePtr Parser::parse_api_call(NodeKind nk, OpCode op, const char* name, int min_args, int max_args) {
    // NOTE: caller (parse_primary or statement dispatch) already consumed the keyword token.
    SourceLoc loc = current().loc;
    auto n = make_node(nk, loc);
    n->str_val = name;
    // Store opcode numerically so codegen can retrieve it
    n->int_val = (i64)(u32)op;

    // Expect '(' args ')'
    if (!check(TokenKind::TK_LPAREN)) {
        push_error(std::string("Expected '(' after '") + name + "'", loc);
        match(TokenKind::TK_NEWLINE);
        return n;
    }
    consume();  // eat '('

    int arg_count = 0;
    while (!check(TokenKind::TK_RPAREN) && !at_end()) {
        skip_newlines();
        if (check(TokenKind::TK_RPAREN)) break;
        auto arg = parse_expr();
        if (arg) { n->children.push_back(std::move(arg)); ++arg_count; }
        skip_newlines();
        if (check(TokenKind::TK_COMMA)) consume();
    }
    match(TokenKind::TK_RPAREN);
    match(TokenKind::TK_NEWLINE);

    if (arg_count < min_args) {
        push_error(std::string(name) + ": expected at least " +
                   std::to_string(min_args) + " argument(s), got " +
                   std::to_string(arg_count), loc);
    }
    return n;
}

// v1.3: include "header.qh" — Quartz Header
// Syntax:  include "mylib.qh"
//          include mylib.qh
// The .qh file must end with .qh extension; validated at runtime.
ASTNodePtr Parser::parse_qh_include() {
    SourceLoc loc = current().loc;
    consume();  // eat 'include'
    auto n = make_node(NodeKind::NK_QH_INCLUDE, loc);
    // Accept either a string literal or bare identifier path
    if (current().kind == TokenKind::TK_STRING_LIT || current().kind == TokenKind::TK_IDENT) {
        n->str_val = current().value;
        consume();
    } else {
        push_error("Expected header filename after 'include'", loc);
        n->str_val = "";
    }
    match(TokenKind::TK_NEWLINE);
    return n;
}

ASTNodePtr Parser::parse_print() {
    SourceLoc loc = current().loc;
    consume();
    auto n = make_node(NodeKind::NK_PRINT, loc);
    if (check(TokenKind::TK_LPAREN)) {
        consume();
        while (!at_end() && !check(TokenKind::TK_RPAREN)) {
            n->children.push_back(parse_expr());
            if (!match(TokenKind::TK_COMMA)) break;
        }
        match(TokenKind::TK_RPAREN);
    }
    match(TokenKind::TK_NEWLINE);
    return n;
}

ASTNodePtr Parser::parse_split() {
    // Called either from parse_statement (keyword already consumed via TK_SPLIT case)
    // or from parse_primary (keyword consumed there, loc already set).
    // "current" is now either '(' or something else.
    SourceLoc loc = current().loc;
    // If called from parse_statement, the keyword token was NOT yet consumed there,
    // so consume it here. If called from parse_primary, it was already consumed.
    // We detect: if current is '(' or not-keyword, we're already past the keyword.
    // Safe approach: just parse the argument list if '(' follows.
    auto n = make_node(NodeKind::NK_SPLIT, loc);
    if (check(TokenKind::TK_LPAREN)) {
        consume();
        if (!check(TokenKind::TK_RPAREN)) {
            n->children.push_back(parse_expr());
            if (match(TokenKind::TK_COMMA)) n->children.push_back(parse_expr());
        }
        match(TokenKind::TK_RPAREN);
    }
    // Don't consume newline here — may be called as sub-expression
    return n;
}

ASTNodePtr Parser::parse_point() {
    SourceLoc loc = current().loc;
    consume();
    auto n = make_node(NodeKind::NK_POINT, loc);
    n->str_val = current().value;  // variable name
    consume();
    expect(TokenKind::TK_ASSIGN, "Expected '=' after point varname");
    n->children.push_back(parse_expr());   // index
    match(TokenKind::TK_NEWLINE);
    return n;
}

ASTNodePtr Parser::parse_save() {
    SourceLoc loc = current().loc;
    consume();
    expect(TokenKind::TK_DOUBLE_COLON, "Expected '::' after save");
    auto n = make_node(NodeKind::NK_SAVE, loc);
    n->str_val = current().value;  // dest name
    consume();
    expect(TokenKind::TK_ASSIGN, "Expected '='");
    n->children.push_back(parse_expr());
    if (match(TokenKind::TK_ASSIGN)) n->children.push_back(parse_expr());
    match(TokenKind::TK_NEWLINE);
    return n;
}

ASTNodePtr Parser::parse_mov() {
    SourceLoc loc = current().loc;
    consume();
    auto n = make_node(NodeKind::NK_MOV, loc);
    n->str_val = current().value;
    consume();
    if (match(TokenKind::TK_COMMA)) n->children.push_back(parse_expr());
    match(TokenKind::TK_NEWLINE);
    return n;
}

ASTNodePtr Parser::parse_util() {
    SourceLoc loc = current().loc;
    // util:: expr — collect rest of line as math expression string
    std::string expr_str;
    while (!at_end() && !check(TokenKind::TK_NEWLINE)) {
        expr_str += current().value;
        consume();
    }
    match(TokenKind::TK_NEWLINE);
    auto n = make_node(NodeKind::NK_MATH_EXPR, loc);
    n->str_val = expr_str;
    return n;
}

ASTNodePtr Parser::parse_gpu_render() {
    SourceLoc loc = current().loc;
    std::string rest;
    while (!at_end() && !check(TokenKind::TK_NEWLINE)) { rest += current().value; consume(); }
    match(TokenKind::TK_NEWLINE);
    auto n = make_node(NodeKind::NK_GPU_RENDER, loc);
    n->str_val = rest;
    return n;
}

ASTNodePtr Parser::parse_hw_op(TokenKind k) {
    SourceLoc loc = current().loc;
    auto n = make_node(NodeKind::NK_HW_OP, loc);
    n->op_kind = k;
    if (check(TokenKind::TK_LPAREN)) {
        consume();
        auto args = parse_arg_list();
        for (auto& a : args) n->children.push_back(std::move(a));
        match(TokenKind::TK_RPAREN);
    }
    match(TokenKind::TK_NEWLINE);
    return n;
}

ASTNodePtr Parser::parse_cpu_op(TokenKind k) {
    SourceLoc loc = current().loc;
    auto n = make_node(NodeKind::NK_CPU_OP, loc);
    n->op_kind = k;
    if (check(TokenKind::TK_LPAREN)) {
        consume();
        auto args = parse_arg_list();
        for (auto& a : args) n->children.push_back(std::move(a));
        match(TokenKind::TK_RPAREN);
    }
    match(TokenKind::TK_NEWLINE);
    return n;
}

ASTNodePtr Parser::parse_gpu_op(TokenKind k) {
    SourceLoc loc = current().loc;
    auto n = make_node(NodeKind::NK_GPU_OP, loc);
    n->op_kind = k;
    if (check(TokenKind::TK_LPAREN)) {
        consume();
        auto args = parse_arg_list();
        for (auto& a : args) n->children.push_back(std::move(a));
        match(TokenKind::TK_RPAREN);
    }
    match(TokenKind::TK_NEWLINE);
    return n;
}

ASTNodePtr Parser::parse_mem_op(TokenKind k) {
    SourceLoc loc = current().loc;
    auto n = make_node(NodeKind::NK_MEM_OP, loc);
    n->op_kind = k;
    if (check(TokenKind::TK_LPAREN)) {
        consume();
        auto args = parse_arg_list();
        for (auto& a : args) n->children.push_back(std::move(a));
        match(TokenKind::TK_RPAREN);
    }
    match(TokenKind::TK_NEWLINE);
    return n;
}

ASTNodePtr Parser::parse_file_op(TokenKind k) {
    SourceLoc loc = current().loc;
    auto n = make_node(NodeKind::NK_FILE_OP, loc);
    n->op_kind = k;
    if (check(TokenKind::TK_LPAREN)) {
        consume();
        auto args = parse_arg_list();
        for (auto& a : args) n->children.push_back(std::move(a));
        match(TokenKind::TK_RPAREN);
    }
    match(TokenKind::TK_NEWLINE);
    return n;
}

ASTNodePtr Parser::parse_asm_block() {
    SourceLoc loc = current().loc;
    consume();
    auto n = make_node(NodeKind::NK_ASM_BLOCK, loc);
    if (check(TokenKind::TK_LPAREN)) {
        consume();
        n->str_val = current().value;
        consume();
        match(TokenKind::TK_RPAREN);
    }
    match(TokenKind::TK_NEWLINE);
    return n;
}

ASTNodePtr Parser::parse_cpp_call() {
    SourceLoc loc = current().loc;
    TokenKind kw = current().kind;
    consume();
    auto n = make_node(NodeKind::NK_CPP_CALL, loc);

    if (kw == TokenKind::TK_CPP_INCLUDE) {
        // cpp_include cmath        (bare identifier)
        // cpp_include "cmath"      (string literal)
        // cpp_include <cmath>      (angle brackets — lex gives TK_LT + ident + TK_GT)
        if (check(TokenKind::TK_STRING_LIT) || check(TokenKind::TK_IDENT)) {
            n->str_val = current().value;
            consume();
        } else if (check(TokenKind::TK_LT)) {
            // <header> form
            consume();
            while (!at_end() && !check(TokenKind::TK_GT) && !check(TokenKind::TK_NEWLINE)) {
                n->str_val += current().value;
                consume();
            }
            if (check(TokenKind::TK_GT)) consume();
        }
        // Register header in globals so inline_cpp_block preamble picks it up
        // (Runtime side handles the actual #include insertion)
        match(TokenKind::TK_NEWLINE);
        return n;
    }

    // cpp_call(func, arg1, arg2, ...)
    if (check(TokenKind::TK_LPAREN)) {
        consume();
        n->str_val = current().value;
        consume();
        match(TokenKind::TK_COMMA);
        auto args = parse_arg_list();
        for (auto& a : args) n->children.push_back(std::move(a));
        match(TokenKind::TK_RPAREN);
    }
    match(TokenKind::TK_NEWLINE);
    return n;
}

ASTNodePtr Parser::parse_ml_op(TokenKind k) {
    SourceLoc loc = current().loc;
    consume();
    auto n = make_node(NodeKind::NK_ML_OP, loc);
    n->op_kind = k;
    if (check(TokenKind::TK_LPAREN)) {
        consume();
        auto args = parse_arg_list();
        for (auto& a : args) n->children.push_back(std::move(a));
        match(TokenKind::TK_RPAREN);
    }
    match(TokenKind::TK_NEWLINE);
    return n;
}

ASTNodePtr Parser::parse_wait() {
    SourceLoc loc = current().loc;
    consume();
    auto n = make_node(NodeKind::NK_BLOCK, loc);  // reuse block
    n->str_val = "wait";
    if (!check(TokenKind::TK_NEWLINE)) n->children.push_back(parse_expr());
    match(TokenKind::TK_NEWLINE);
    return n;
}


// ============================================================
//  v1.2 — OOP: class definition
// ============================================================
ASTNodePtr Parser::parse_class_def() {
    SourceLoc loc = current().loc;
    consume(); // consume 'class'
    auto n = make_node(NodeKind::NK_CLASS_DEF, loc);

    // Optional access modifier before class name
    if (check(TokenKind::TK_OOP_PUBLIC) || check(TokenKind::TK_OOP_PRIVATE) ||
        check(TokenKind::TK_OOP_PROTECTED)) {
        n->access_mod = current().value;
        consume();
    }

    // Class name
    n->class_name = current().value;
    consume();

    // extends BaseClass
    if (match(TokenKind::TK_OOP_EXTENDS)) {
        n->base_classes.push_back(current().value);
        consume();
    }
    // implements Interface1, Interface2, ...
    if (match(TokenKind::TK_OOP_IMPLEMENTS)) {
        while (check(TokenKind::TK_IDENT)) {
            n->base_classes.push_back(current().value);
            consume();
            if (!match(TokenKind::TK_COMMA)) break;
        }
    }

    // is abstract
    if (check(TokenKind::TK_OOP_ABSTRACT)) { n->is_abstract = true; consume(); }

    // Colon then indented body
    match(TokenKind::TK_COLON);
    match(TokenKind::TK_NEWLINE);

    // Parse class body (methods and fields)
    auto body = make_node(NodeKind::NK_CLASS_BODY, current().loc);
    if (check(TokenKind::TK_INDENT)) {
        consume(); // consume INDENT
        while (!at_end() && !check(TokenKind::TK_DEDENT) && !check(TokenKind::TK_EOF)) {
            skip_newlines();
            if (at_end() || check(TokenKind::TK_DEDENT)) break;

            // Parse class members
            auto member = parse_class_member();
            if (member) body->children.push_back(std::move(member));
        }
        match(TokenKind::TK_DEDENT);
    }
    // Consume optional end! for class (Quartz style)
    match(TokenKind::TK_END_BANG);
    n->children.push_back(std::move(body));
    match(TokenKind::TK_NEWLINE);
    return n;
}

ASTNodePtr Parser::parse_class_member() {
    SourceLoc loc = current().loc;

    // Access modifier
    std::string acc_mod;
    if (check(TokenKind::TK_OOP_PUBLIC) || check(TokenKind::TK_OOP_PRIVATE) ||
        check(TokenKind::TK_OOP_PROTECTED)) {
        acc_mod = current().value;
        consume();
    }

    bool is_static = false;
    if (check(TokenKind::TK_OOP_STATIC_METHOD)) { is_static = true; consume(); }

    // init / deinit constructor/destructor
    if (check(TokenKind::TK_OOP_INIT) || check(TokenKind::TK_OOP_DEINIT)) {
        auto n = make_node(NodeKind::NK_CLASS_INIT, loc);
        n->str_val = current().value;
        n->access_mod = acc_mod;
        consume();
        match(TokenKind::TK_COLON);
        match(TokenKind::TK_NEWLINE);
        // Parse body block
        if (check(TokenKind::TK_INDENT)) {
            consume();
            auto block = make_node(NodeKind::NK_BLOCK, current().loc);
            while (!at_end() && !check(TokenKind::TK_DEDENT)) {
                skip_newlines();
                if (check(TokenKind::TK_DEDENT) || at_end()) break;
                block->children.push_back(parse_statement());
            }
            match(TokenKind::TK_DEDENT);
            n->children.push_back(std::move(block));
        }
        return n;
    }

    // method keyword → class method
    if (check(TokenKind::TK_OOP_METHOD) || check(TokenKind::TK_FUNC)) {
        consume(); // consume 'method' or 'func'
        auto n = make_node(NodeKind::NK_CLASS_METHOD, loc);
        n->func_name  = current().value;
        n->access_mod = acc_mod;
        n->is_static  = is_static;
        consume();
        // Optional virtual/override
        if (check(TokenKind::TK_OOP_OVERRIDE)) { n->is_virtual = true; consume(); }
        match(TokenKind::TK_COLON);
        match(TokenKind::TK_NEWLINE);
        // Parse body
        if (check(TokenKind::TK_INDENT)) {
            consume();
            auto block = make_node(NodeKind::NK_BLOCK, current().loc);
            while (!at_end() && !check(TokenKind::TK_DEDENT)) {
                skip_newlines();
                if (check(TokenKind::TK_DEDENT) || at_end()) break;
                block->children.push_back(parse_statement());
            }
            match(TokenKind::TK_DEDENT);
            n->children.push_back(std::move(block));
        }
        // end!
        match(TokenKind::TK_END_BANG);
        match(TokenKind::TK_NEWLINE);
        return n;
    }

    // var → class field
    if (check(TokenKind::TK_VAR) || check(TokenKind::TK_OOP_CLASS_VAR)) {
        consume();
        auto n = make_node(NodeKind::NK_CLASS_FIELD, loc);
        n->str_val    = current().value;
        n->access_mod = acc_mod;
        n->is_static  = is_static;
        consume();
        if (match(TokenKind::TK_ASSIGN)) {
            n->children.push_back(parse_expr());
        }
        match(TokenKind::TK_NEWLINE);
        return n;
    }

    // getter/setter
    if (check(TokenKind::TK_OOP_GETTER) || check(TokenKind::TK_OOP_SETTER)) {
        auto n = make_node(NodeKind::NK_CLASS_METHOD, loc);
        n->str_val    = current().value; // "getter" or "setter"
        n->access_mod = acc_mod;
        consume();
        n->func_name = current().value;
        consume();
        match(TokenKind::TK_COLON);
        match(TokenKind::TK_NEWLINE);
        if (check(TokenKind::TK_INDENT)) {
            consume();
            auto block = make_node(NodeKind::NK_BLOCK, current().loc);
            while (!at_end() && !check(TokenKind::TK_DEDENT)) {
                skip_newlines();
                if (check(TokenKind::TK_DEDENT) || at_end()) break;
                block->children.push_back(parse_statement());
            }
            match(TokenKind::TK_DEDENT);
            n->children.push_back(std::move(block));
        }
        match(TokenKind::TK_END_BANG);
        match(TokenKind::TK_NEWLINE);
        return n;
    }

    // Fall back to regular statement
    return parse_statement();
}

ASTNodePtr Parser::parse_new_expr_stmt() {
    auto n = parse_new_expr();
    match(TokenKind::TK_NEWLINE);
    return n;
}

ASTNodePtr Parser::parse_new_expr() {
    SourceLoc loc = current().loc;
    if (check(TokenKind::TK_OOP_NEW)) consume(); // consume 'new' if not yet consumed
    auto n = make_node(NodeKind::NK_CLASS_NEW, loc);
    // Class name — could be TK_IDENT or any keyword used as class name
    n->class_name = current().value;
    consume(); // class name ident
    // Optional dot-chain: new Foo.Bar() not supported, but handle gracefully
    if (check(TokenKind::TK_LPAREN)) {
        consume();
        while (!check(TokenKind::TK_RPAREN) && !at_end() && !check(TokenKind::TK_NEWLINE)) {
            n->children.push_back(parse_expr());
            match(TokenKind::TK_COMMA);
        }
        match(TokenKind::TK_RPAREN);
    }
    return n;
}

ASTNodePtr Parser::parse_typeof_expr() {
    SourceLoc loc = current().loc;
    consume(); // 'typeof'
    auto n = make_node(NodeKind::NK_TYPEOF_EXPR, loc);
    match(TokenKind::TK_LPAREN);
    n->children.push_back(parse_expr());
    match(TokenKind::TK_RPAREN);
    return n;
}

ASTNodePtr Parser::parse_instanceof_expr() {
    SourceLoc loc = current().loc;
    consume(); // 'instanceof'
    auto n = make_node(NodeKind::NK_INSTANCEOF_EXPR, loc);
    match(TokenKind::TK_LPAREN);
    n->children.push_back(parse_expr());
    match(TokenKind::TK_COMMA);
    n->str_val = current().value; // type name
    consume();
    match(TokenKind::TK_RPAREN);
    return n;
}

ASTNodePtr Parser::parse_cast_expr() {
    SourceLoc loc = current().loc;
    consume(); // 'cast'
    auto n = make_node(NodeKind::NK_CAST_EXPR, loc);
    match(TokenKind::TK_LPAREN);
    n->str_val = current().value; // target type
    consume();
    match(TokenKind::TK_COMMA);
    n->children.push_back(parse_expr());
    match(TokenKind::TK_RPAREN);
    return n;
}

// ============================================================
//  v1.2 — Inline C++
// ============================================================
ASTNodePtr Parser::parse_cpp_inline() {
    SourceLoc loc = current().loc;
    consume(); // 'inline_cpp'
    auto n = make_node(NodeKind::NK_CPP_INLINE, loc);
    // Expect a string literal with the C++ code
    if (check(TokenKind::TK_STRING_LIT)) {
        n->cpp_code = current().value;
        consume();
    } else if (check(TokenKind::TK_COLON)) {
        // inline_cpp: <code on same line>
        consume();
        // read rest of line as cpp code
        std::string code;
        while (!at_end() && !check(TokenKind::TK_NEWLINE)) {
            code += current().value + " ";
            consume();
        }
        n->cpp_code = code;
    }
    match(TokenKind::TK_NEWLINE);
    return n;
}

ASTNodePtr Parser::parse_cpp_inline_block() {
    // v1.3.1: Lexer now captures the raw C++ block body as a TK_STRING_LIT token.
    // The token stream after TK_CPP_INLINE_BLOCK is: [TK_STRING_LIT raw_body] ...
    // Parser just reads that one token — no reconstruction from sub-tokens needed.
    SourceLoc loc = current().loc;
    consume();  // eat 'inline_cpp_block' keyword (already consumed by dispatch)

    auto n = make_node(NodeKind::NK_CPP_INLINE_BLOCK, loc);

    // The lexer emits a TK_STRING_LIT with the raw C++ body right after the keyword.
    if (check(TokenKind::TK_STRING_LIT)) {
        n->cpp_code = current().value;
        consume();
    } else {
        // Fallback: old-style token reconstruction (should not be needed)
        match(TokenKind::TK_COLON);
        match(TokenKind::TK_NEWLINE);
        std::string code;
        if (check(TokenKind::TK_INDENT)) {
            consume();
            while (!at_end() && !check(TokenKind::TK_DEDENT)) {
                if (check(TokenKind::TK_NEWLINE)) { code += "\n"; consume(); continue; }
                code += current().value + " ";
                consume();
            }
            match(TokenKind::TK_DEDENT);
        }
        n->cpp_code = code;
    }
    match(TokenKind::TK_NEWLINE);
    return n;
}

// ============================================================
//  v1.2 — Graphic Renderer Bridge
// ============================================================
ASTNodePtr Parser::parse_gfx_op(TokenKind k) {
    SourceLoc loc = current().loc;
    consume();
    auto n = make_node(NodeKind::NK_GFXRENDER_OP, loc);
    n->op_kind = k;
    // Parse args: gfx_load "opengl", gfx_call func args, etc.
    if (!check(TokenKind::TK_NEWLINE) && !at_end()) {
        // Collect string or ident args
        while (!check(TokenKind::TK_NEWLINE) && !at_end()) {
            n->children.push_back(parse_expr());
            match(TokenKind::TK_COMMA);
        }
    }
    match(TokenKind::TK_NEWLINE);
    return n;
}

// ============================================================
//  v1.2 — Low-level hardware operations (34 new)
// ============================================================
ASTNodePtr Parser::parse_hw_lowlevel() {
    SourceLoc loc = current().loc;
    TokenKind k = current().kind;
    consume();
    auto n = make_node(NodeKind::NK_HW_LOWLEVEL, loc);
    n->op_kind = k;
    // Parse optional args
    if (check(TokenKind::TK_LPAREN)) {
        consume();
        auto args = parse_arg_list();
        for (auto& a : args) n->children.push_back(std::move(a));
        match(TokenKind::TK_RPAREN);
    } else if (!check(TokenKind::TK_NEWLINE) && !at_end()) {
        // Some HW ops can be bare (e.g. hw_wfe, hw_sev, hw_fence_sy)
        // Allow optional parenthesized args on same line
        while (!check(TokenKind::TK_NEWLINE) && !at_end()) {
            n->children.push_back(parse_expr());
            if (!match(TokenKind::TK_COMMA)) break;
        }
    }
    match(TokenKind::TK_NEWLINE);
    return n;
}

} // namespace quartz
