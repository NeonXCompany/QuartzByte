#pragma once
#ifndef QUARTZ_PARSER_HPP
#define QUARTZ_PARSER_HPP

#include "quartz_types.hpp"
#include "ast_node.hpp"
#include "lexer.hpp"

namespace quartz {

// ============================================================
//  QUARTZ PARSER
//  Converts token stream → AST
// ============================================================
class Parser {
public:
    explicit Parser(std::vector<Token> tokens);
    
    ASTNodePtr parse();
    ASTNodePtr parse_header();   // v1.3: parse .qh file (no int main(): required)
    const std::vector<QError>& errors() const { return errors_; }
    bool has_errors() const { return !errors_.empty(); }

private:
    std::vector<Token> tokens_;
    usize              pos_ = 0;
    std::vector<QError> errors_;
    u32                nest_depth_ = 0;

    // Token access
    Token&       current();
    Token&       peek(usize off = 1);
    Token        consume();
    Token        expect(TokenKind k, const char* msg);
    bool         check(TokenKind k) const;
    bool         match(TokenKind k);
    bool         at_end() const;
    void         skip_newlines();

    // Error handling
    void push_error(const std::string& msg, SourceLoc loc);
    ASTNodePtr   error_node(const std::string& msg);

    // Parse functions — by construct
    ASTNodePtr parse_program();
    ASTNodePtr parse_block();
    ASTNodePtr parse_statement();
    ASTNodePtr parse_int_main();
    ASTNodePtr parse_func_def();
    ASTNodePtr parse_func_call(std::string name, SourceLoc loc);
    ASTNodePtr parse_var_decl();
    ASTNodePtr parse_assign(ASTNodePtr lhs);
    ASTNodePtr parse_return();
    ASTNodePtr parse_if();
    ASTNodePtr parse_loop();
    ASTNodePtr parse_for();
    ASTNodePtr parse_while();
    ASTNodePtr parse_foreach();
    ASTNodePtr parse_repeat();
    ASTNodePtr parse_break();
    ASTNodePtr parse_continue();
    ASTNodePtr parse_import();
    ASTNodePtr parse_using();
    ASTNodePtr parse_qh_include();  // v1.3: include "header.qh"
    // Quartz API (v1.3.1)
    ASTNodePtr parse_api_call(NodeKind nk, quartz::OpCode op, const char* name, int min_args, int max_args);
    ASTNodePtr parse_print();
    ASTNodePtr parse_input();
    ASTNodePtr parse_split();
    ASTNodePtr parse_point();
    ASTNodePtr parse_save();
    ASTNodePtr parse_mov();
    ASTNodePtr parse_util();
    ASTNodePtr parse_gpu_render();
    ASTNodePtr parse_hw_op(TokenKind k);
    ASTNodePtr parse_cpu_op(TokenKind k);
    ASTNodePtr parse_gpu_op(TokenKind k);
    ASTNodePtr parse_asm_block();
    ASTNodePtr parse_mem_op(TokenKind k);
    ASTNodePtr parse_file_op(TokenKind k);
    ASTNodePtr parse_cpp_call();
    ASTNodePtr parse_ml_op(TokenKind k);
    ASTNodePtr parse_math_keyword(TokenKind k);
    ASTNodePtr parse_str_keyword(TokenKind k);
    ASTNodePtr parse_data_keyword(TokenKind k);
    ASTNodePtr parse_wait();

    // v1.2 OOP parse functions
    ASTNodePtr parse_class_def();
    ASTNodePtr parse_class_member();
    ASTNodePtr parse_new_expr_stmt();
    ASTNodePtr parse_new_expr();
    ASTNodePtr parse_typeof_expr();
    ASTNodePtr parse_instanceof_expr();
    ASTNodePtr parse_cast_expr();

    // v1.2 Inline C++
    ASTNodePtr parse_cpp_inline();
    ASTNodePtr parse_cpp_inline_block();

    // v1.2 Graphic Renderer Bridge
    ASTNodePtr parse_gfx_op(TokenKind k);

    // v1.2 Low-level HW (34 new)
    ASTNodePtr parse_hw_lowlevel();


    // Expression parsing (Pratt parser)
    ASTNodePtr parse_expr(int min_prec = 0);
    ASTNodePtr parse_unary();
    ASTNodePtr parse_primary();
    ASTNodePtr parse_call_expr(ASTNodePtr callee);
    ASTNodePtr parse_index_expr(ASTNodePtr base);
    ASTNodePtr parse_field_expr(ASTNodePtr base);
    ASTNodePtr parse_array_literal();
    ASTNodePtr parse_map_literal();
    
    int get_prec(TokenKind k) const;
    bool is_right_assoc(TokenKind k) const;
    
    // Argument list parsing
    std::vector<ASTNodePtr> parse_arg_list();
    std::vector<std::string> parse_param_list();
};

} // namespace quartz

#endif // QUARTZ_PARSER_HPP
