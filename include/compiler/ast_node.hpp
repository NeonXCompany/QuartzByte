#pragma once
#ifndef QUARTZ_AST_NODE_HPP
#define QUARTZ_AST_NODE_HPP

#include "quartz_types.hpp"
#include <memory>
#include <vector>
#include <string>
#include <variant>

namespace quartz {

// ============================================================
//  AST NODE TYPES
// ============================================================
enum class NodeKind : u16 {
    // Statements
    NK_PROGRAM = 0,
    NK_BLOCK,
    NK_FUNC_DEF,
    NK_FUNC_CALL,
    NK_VAR_DECL,
    NK_ASSIGN,
    NK_RETURN,
    NK_IF,
    NK_ELSE,
    NK_LOOP,
    NK_FOR,
    NK_WHILE,
    NK_DO_WHILE,
    NK_REPEAT,
    NK_FOREACH,
    NK_BREAK,
    NK_CONTINUE,
    NK_WAIT,
    NK_IMPORT,
    NK_USING,
    NK_QH_INCLUDE,      // v1.3: include "header.qh"
    // Quartz API (v1.3.1)
    NK_API_GET,
    NK_API_POST,
    NK_API_PUT,
    NK_API_DELETE,
    NK_API_ROUTE,
    NK_API_SERVE,
    NK_API_JSON,
    NK_API_HEADER,
    NK_API_RESPONSE,
    NK_API_MIDDLEWARE,

    // Expressions
    NK_BINARY_OP,
    NK_UNARY_OP,
    NK_INT_LITERAL,
    NK_FLOAT_LITERAL,
    NK_STRING_LITERAL,
    NK_BOOL_LITERAL,
    NK_NAN_LITERAL,
    NK_NONE_LITERAL,
    NK_IDENT,
    NK_INDEX,
    NK_FIELD_ACCESS,
    NK_ARRAY_LITERAL,
    NK_MAP_LITERAL,

    // Built-in statements
    NK_PRINT,
    NK_INPUT,
    NK_SPLIT,
    NK_POINT,
    NK_SAVE,
    NK_MOV,
    NK_ADD,
    NK_UTIL,
    NK_GPU_RENDER,

    // Math util node
    NK_MATH_EXPR,

    // Data structure nodes
    NK_ARRAY_DECL,
    NK_MAP_DECL,
    NK_STRUCT_DECL,
    NK_TUPLE_DECL,

    // Hardware / CPU / GPU
    NK_HW_OP,
    NK_CPU_OP,
    NK_GPU_OP,
    NK_ASM_BLOCK,
    NK_MEM_OP,
    NK_FILE_OP,

    // C++ interop
    NK_CPP_CALL,
    NK_CPP_INCLUDE,

    // AI / ML
    NK_ML_OP,


    // OOP nodes (v1.2 new)
    NK_CLASS_DEF,       // class definition
    NK_CLASS_BODY,      // class body block
    NK_CLASS_METHOD,    // method inside class
    NK_CLASS_FIELD,     // field inside class
    NK_CLASS_INIT,      // constructor
    NK_CLASS_DEINIT,    // destructor
    NK_CLASS_NEW,       // new ClassName(...)
    NK_CLASS_DELETE,    // delete obj
    NK_THIS_REF,        // this
    NK_SUPER_CALL,      // super.method()
    NK_FIELD_SET,       // obj.field = val
    NK_CAST_EXPR,       // cast(type, val)
    NK_TYPEOF_EXPR,     // typeof(val)
    NK_INSTANCEOF_EXPR, // instanceof(val, Type)

    // Inline C++ (v1.2 new)
    NK_CPP_INLINE,      // inline_cpp: single-line
    NK_CPP_INLINE_BLOCK,// inline_cpp_block: multi-line

    // Graphic Renderer Bridge (v1.2 new)
    NK_GFXRENDER_LOAD,  // gfx_load
    NK_GFXRENDER_OP,    // gfx_detect / gfx_call / gfx_pass / gfx_sync

    // Low-level HW (v1.2 new)
    NK_HW_LOWLEVEL,     // all 34 new hw_ ops share this node, differentiated by op_kind

    NK_COUNT
};

struct ASTNode;
using ASTNodePtr = std::unique_ptr<ASTNode>;
using ASTNodeList = std::vector<ASTNodePtr>;

struct ASTNode {
    NodeKind kind;
    SourceLoc loc;
    
    // Children list (most nodes)
    ASTNodeList children;
    
    // Value payloads
    std::string  str_val;
    i64          int_val  = 0;
    f64          float_val = 0.0;
    bool         bool_val  = false;
    TokenKind    op_kind   = TokenKind::TK_ERROR;
    
    // For function definitions
    std::string              func_name;
    std::vector<std::string> params;
    bool                     is_variadic = false;
    std::string              class_name;    // v1.2: for class def/method/new
    std::vector<std::string> base_classes;  // v1.2: extends/implements list
    bool                     is_static   = false;  // v1.2: static member
    bool                     is_virtual  = false;  // v1.2: virtual method
    bool                     is_abstract = false;  // v1.2: abstract class
    std::string              access_mod;    // v1.2: public/private/protected
    std::string              cpp_code;      // v1.2: raw inline C++ source
    std::string              renderer_name; // v1.2: gfx renderer name

    ASTNode(NodeKind k, SourceLoc l)
        : kind(k), loc(l) {}
    
    // Helpers
    ASTNode* child(usize i) const {
        return i < children.size() ? children[i].get() : nullptr;
    }
};

// ============================================================
//  HELPERS TO BUILD AST NODES
// ============================================================
inline ASTNodePtr make_node(NodeKind k, SourceLoc l) {
    return std::make_unique<ASTNode>(k, l);
}

inline ASTNodePtr make_int(i64 v, SourceLoc l) {
    auto n = make_node(NodeKind::NK_INT_LITERAL, l);
    n->int_val = v;
    return n;
}

inline ASTNodePtr make_float(f64 v, SourceLoc l) {
    auto n = make_node(NodeKind::NK_FLOAT_LITERAL, l);
    n->float_val = v;
    return n;
}

inline ASTNodePtr make_str(std::string s, SourceLoc l) {
    auto n = make_node(NodeKind::NK_STRING_LITERAL, l);
    n->str_val = std::move(s);
    return n;
}

inline ASTNodePtr make_bool(bool v, SourceLoc l) {
    auto n = make_node(NodeKind::NK_BOOL_LITERAL, l);
    n->bool_val = v;
    return n;
}

inline ASTNodePtr make_ident(std::string name, SourceLoc l) {
    auto n = make_node(NodeKind::NK_IDENT, l);
    n->str_val = std::move(name);
    return n;
}

} // namespace quartz

#endif // QUARTZ_AST_NODE_HPP
