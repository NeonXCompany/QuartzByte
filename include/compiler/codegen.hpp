#pragma once
#ifndef QUARTZ_CODEGEN_HPP
#define QUARTZ_CODEGEN_HPP

#include "quartz_types.hpp"
#include "ast_node.hpp"
#include <unordered_map>
#include <stack>

namespace quartz {

// ============================================================
//  QUARTZ CODE GENERATOR
//  AST → BytecodeModule (instruction stream with numeric opcodes)
// ============================================================
class CodeGen {
public:
    explicit CodeGen();
    
    QResult<BytecodeModule> generate(ASTNode* root, const std::string& module_name);
    const std::vector<QError>& errors() const { return errors_; }

private:
    BytecodeModule         module_;
    std::vector<QError>    errors_;
    
    // Symbol tables (scope stacks)
    struct Scope {
        std::unordered_map<std::string, u32> vars;  // name → constant index
        u32 base = 0;
    };
    std::vector<Scope> scopes_;
    
    // Loop context (for break/continue)
    struct LoopCtx {
        std::vector<u32> break_patches;
        std::vector<u32> continue_patches;
        u32 loop_start = 0;
    };
    std::stack<LoopCtx> loop_stack_;
    
    // Current instruction position
    u32 current_ip() const { return (u32)module_.code.size(); }
    
    // Emit helpers
    u32  emit(OpCode op, u32 a0 = 0, u32 a1 = 0, u32 a2 = 0);
    u32  emit_const(const QValue& v);
    u32  emit_str_const(const std::string& s);
    u32  emit_ident(const std::string& name);
    void patch_jump(u32 instr_idx, u32 target);
    
    // Scope management
    void push_scope();
    void pop_scope();
    u32  declare_var(const std::string& name);
    u32  resolve_var(const std::string& name);
    
    // Visit functions
    void visit(ASTNode* node);
    void visit_program(ASTNode* node);
    void visit_block(ASTNode* node);
    void visit_func_def(ASTNode* node);
    void visit_func_call(ASTNode* node);
    void visit_var_decl(ASTNode* node);
    void visit_assign(ASTNode* node);
    void visit_return(ASTNode* node);
    void visit_if(ASTNode* node);
    void visit_loop(ASTNode* node);
    void visit_for(ASTNode* node);
    void visit_while(ASTNode* node);
    void visit_foreach(ASTNode* node);
    void visit_repeat(ASTNode* node);
    void visit_break(ASTNode* node);
    void visit_continue(ASTNode* node);
    void visit_binary_op(ASTNode* node);
    void visit_unary_op(ASTNode* node);
    void visit_int_lit(ASTNode* node);
    void visit_float_lit(ASTNode* node);
    void visit_str_lit(ASTNode* node);
    void visit_bool_lit(ASTNode* node);
    void visit_nan_lit(ASTNode* node);
    void visit_ident(ASTNode* node);
    void visit_array_lit(ASTNode* node);
    void visit_map_lit(ASTNode* node);
    void visit_index(ASTNode* node);
    void visit_print(ASTNode* node);
    void visit_input(ASTNode* node);
    void visit_split(ASTNode* node);
    void visit_point(ASTNode* node);
    void visit_save(ASTNode* node);
    void visit_mov(ASTNode* node);
    void visit_util(ASTNode* node);
    void visit_gpu_render(ASTNode* node);
    void visit_hw_op(ASTNode* node);
    void visit_cpu_op(ASTNode* node);
    void visit_gpu_op(ASTNode* node);
    void visit_asm_block(ASTNode* node);
    void visit_mem_op(ASTNode* node);
    void visit_file_op(ASTNode* node);
    void visit_cpp_call(ASTNode* node);
    void visit_ml_op(ASTNode* node);
    void visit_import(ASTNode* node);
    void visit_using(ASTNode* node);
    void visit_qh_include(ASTNode* node);  // v1.3
    void visit_api_call(ASTNode* node);    // v1.3.1 — Quartz API
    void visit_wait(ASTNode* node);
    // v1.2 OOP + field access
    void    visit_field_access(ASTNode* node);
    void    visit_field_set(ASTNode* node);
    void    visit_class_def(ASTNode* node);
    void    visit_class_new(ASTNode* node);
    OpCode  map_hw_token_to_op(TokenKind k);
    void visit_math_expr(ASTNode* node);
    
    void push_error(const std::string& msg, SourceLoc loc);
    
    // Checksum for bytecode integrity
    u64 compute_checksum(const std::vector<Instruction>& code) const;
};

} // namespace quartz

#endif // QUARTZ_CODEGEN_HPP
