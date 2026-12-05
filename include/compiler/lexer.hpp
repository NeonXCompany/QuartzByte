#pragma once
#ifndef QUARTZ_LEXER_HPP
#define QUARTZ_LEXER_HPP

#include "quartz_types.hpp"
#include <string_view>
#include <unordered_map>
#include <functional>

namespace quartz {

// ============================================================
//  QUARTZ LEXER
//  Tokenizes .qua source files
//  Recognizes all Quartz symbols: @#$_&-+()/*"':;!?~'"
// ============================================================
class Lexer {
public:
    explicit Lexer(std::string source, const char* filename = "<stdin>");
    
    // Tokenize entire source → vector of tokens
    std::vector<Token> tokenize();
    
    // Single token advance
    Token next_token();
    Token peek_token();
    
    // Error access
    const std::vector<QError>& errors() const { return errors_; }
    bool has_errors() const { return !errors_.empty(); }

private:
    std::string  source_;
    const char*  filename_;
    usize        pos_     = 0;
    u32          line_    = 1;
    u32          col_     = 1;
    std::vector<QError>  errors_;
    
    // Keyword table
    static const std::unordered_map<std::string, TokenKind>& keyword_map();
    
    // Internal helpers
    char current()   const;
    char peek(usize offset = 1) const;
    char advance();
    bool match(char c);
    bool at_end()    const;
    
    void skip_whitespace_and_comments();
    Token lex_string();
    Token lex_number();
    Token lex_identifier_or_keyword();
    Token lex_symbol();
    
    SourceLoc make_loc(u32 line, u32 col, u32 off) const;
    void push_error(const std::string& msg, SourceLoc loc);
    
    // Indent tracking for Python-like indentation
    std::vector<u32> indent_stack_;
    u32 current_indent_ = 0;
    bool at_line_start_ = true;
    std::vector<Token> pending_tokens_;
    void handle_indent(u32 new_indent, u32 line, u32 col);
};

} // namespace quartz

#endif // QUARTZ_LEXER_HPP
