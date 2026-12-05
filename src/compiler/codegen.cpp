#include "../../include/compiler/codegen.hpp"
#include <cstring>
#include <sstream>

namespace quartz {

CodeGen::CodeGen() {}

// ============================================================
//  HELPERS
// ============================================================
u32 CodeGen::emit(OpCode op, u32 a0, u32 a1, u32 a2) {
    u32 ip = current_ip();
    module_.code.emplace_back(op, a0, a1, a2);
    return ip;
}

u32 CodeGen::emit_const(const QValue& v) {
    u32 idx = (u32)module_.constants.size();
    module_.constants.push_back(v);
    return idx;
}

u32 CodeGen::emit_str_const(const std::string& s) {
    u32 idx = (u32)module_.strings.size();
    module_.strings.push_back(s);
    return idx;
}

u32 CodeGen::emit_ident(const std::string& name) {
    // Check if already in identifiers list
    for (u32 i = 0; i < (u32)module_.identifiers.size(); ++i)
        if (module_.identifiers[i] == name) return i;
    u32 idx = (u32)module_.identifiers.size();
    module_.identifiers.push_back(name);
    return idx;
}

void CodeGen::patch_jump(u32 instr_idx, u32 target) {
    if (instr_idx < module_.code.size()) {
        module_.code[instr_idx].arg0 = target;
    }
}

void CodeGen::push_scope() {
    Scope s;
    s.base = (u32)module_.identifiers.size();
    scopes_.push_back(std::move(s));
}

void CodeGen::pop_scope() {
    if (!scopes_.empty()) scopes_.pop_back();
}

u32 CodeGen::declare_var(const std::string& name) {
    if (!scopes_.empty()) {
        u32 idx = (u32)scopes_.back().vars.size();
        scopes_.back().vars[name] = idx;
        return idx;
    }
    return 0;
}

u32 CodeGen::resolve_var(const std::string& name) {
    for (int i = (int)scopes_.size() - 1; i >= 0; --i) {
        auto it = scopes_[i].vars.find(name);
        if (it != scopes_[i].vars.end()) return it->second;
    }
    return 0;
}

void CodeGen::push_error(const std::string& msg, SourceLoc loc) {
    errors_.emplace_back(QErrorKind::QE_SEMANTIC, msg, loc);
}

u64 CodeGen::compute_checksum(const std::vector<Instruction>& code) const {
    u64 h = 0xCBF29CE484222325ULL;
    for (auto& instr : code) {
        h ^= (u64)static_cast<u32>(instr.op);
        h *= 0x100000001B3ULL;
        h ^= (u64)instr.arg0;
        h *= 0x100000001B3ULL;
    }
    return h;
}

// ============================================================
//  GENERATE
// ============================================================
QResult<BytecodeModule> CodeGen::generate(ASTNode* root, const std::string& module_name) {
    module_.name = module_name;
    module_.entry_point = 0;
    
    push_scope();
    visit(root);
    pop_scope();
    
    // Final HALT
    emit(OpCode::OP_HALT);
    
    module_.checksum = compute_checksum(module_.code);
    
    if (!errors_.empty())
        return QResult<BytecodeModule>(errors_.front());
    
    return QResult<BytecodeModule>(std::move(module_));
}

// ============================================================
//  VISITOR DISPATCH
// ============================================================
void CodeGen::visit(ASTNode* node) {
    if (!node) return;
    switch (node->kind) {
        case NodeKind::NK_PROGRAM:      visit_program(node);   break;
        case NodeKind::NK_BLOCK:        visit_block(node);     break;
        case NodeKind::NK_FUNC_DEF:     visit_func_def(node);  break;
        case NodeKind::NK_FUNC_CALL:    visit_func_call(node); break;
        case NodeKind::NK_VAR_DECL:     visit_var_decl(node);  break;
        case NodeKind::NK_ASSIGN:       visit_assign(node);    break;
        case NodeKind::NK_RETURN:       visit_return(node);    break;
        case NodeKind::NK_IF:           visit_if(node);        break;
        case NodeKind::NK_LOOP:         visit_loop(node);      break;
        case NodeKind::NK_FOR:          visit_for(node);       break;
        case NodeKind::NK_WHILE:        visit_while(node);     break;
        case NodeKind::NK_FOREACH:      visit_foreach(node);   break;
        case NodeKind::NK_REPEAT:       visit_repeat(node);    break;
        case NodeKind::NK_BREAK:        visit_break(node);     break;
        case NodeKind::NK_CONTINUE:     visit_continue(node);  break;
        case NodeKind::NK_BINARY_OP:    visit_binary_op(node); break;
        case NodeKind::NK_UNARY_OP:     visit_unary_op(node);  break;
        case NodeKind::NK_INT_LITERAL:  visit_int_lit(node);   break;
        case NodeKind::NK_FLOAT_LITERAL:visit_float_lit(node); break;
        case NodeKind::NK_STRING_LITERAL:visit_str_lit(node);  break;
        case NodeKind::NK_BOOL_LITERAL: visit_bool_lit(node);  break;
        case NodeKind::NK_NAN_LITERAL:  visit_nan_lit(node);   break;
        case NodeKind::NK_IDENT:        visit_ident(node);     break;
        case NodeKind::NK_ARRAY_LITERAL:visit_array_lit(node); break;
        case NodeKind::NK_MAP_LITERAL:  visit_map_lit(node);   break;
        case NodeKind::NK_INDEX:        visit_index(node);     break;
        case NodeKind::NK_PRINT:        visit_print(node);     break;
        case NodeKind::NK_INPUT:        visit_input(node);     break;
        case NodeKind::NK_SPLIT:        visit_split(node);     break;
        case NodeKind::NK_POINT:        visit_point(node);     break;
        case NodeKind::NK_SAVE:         visit_save(node);      break;
        case NodeKind::NK_MOV:          visit_mov(node);       break;
        case NodeKind::NK_MATH_EXPR:    visit_math_expr(node); break;
        case NodeKind::NK_GPU_RENDER:   visit_gpu_render(node);break;
        case NodeKind::NK_HW_OP:        visit_hw_op(node);     break;
        case NodeKind::NK_CPU_OP:       visit_cpu_op(node);    break;
        case NodeKind::NK_GPU_OP:       visit_gpu_op(node);    break;
        case NodeKind::NK_ASM_BLOCK:    visit_asm_block(node); break;
        case NodeKind::NK_MEM_OP:       visit_mem_op(node);    break;
        case NodeKind::NK_FILE_OP:      visit_file_op(node);   break;
        case NodeKind::NK_CPP_CALL:     visit_cpp_call(node);  break;
        case NodeKind::NK_ML_OP:        visit_ml_op(node);     break;
        case NodeKind::NK_IMPORT:       visit_import(node);    break;
        case NodeKind::NK_USING:        visit_using(node);     break;
        case NodeKind::NK_QH_INCLUDE:   visit_qh_include(node); break;  // v1.3
        // Quartz API (v1.3.1) — all 10 API nodes handled generically
        case NodeKind::NK_API_GET:
        case NodeKind::NK_API_POST:
        case NodeKind::NK_API_PUT:
        case NodeKind::NK_API_DELETE:
        case NodeKind::NK_API_ROUTE:
        case NodeKind::NK_API_SERVE:
        case NodeKind::NK_API_JSON:
        case NodeKind::NK_API_HEADER:
        case NodeKind::NK_API_RESPONSE:
        case NodeKind::NK_API_MIDDLEWARE:  visit_api_call(node); break;
        case NodeKind::NK_NONE_LITERAL:
            emit(OpCode::OP_PUSH_NONE);
            break;
        // ---- Field access / method call (OOP dot notation) ----
        case NodeKind::NK_FIELD_ACCESS:
            visit_field_access(node);
            break;
        case NodeKind::NK_FIELD_SET:
            visit_field_set(node);
            break;
        // ---- v1.2 OOP ----
        case NodeKind::NK_CLASS_DEF:
        case NodeKind::NK_CLASS_BODY:
        case NodeKind::NK_CLASS_METHOD:
        case NodeKind::NK_CLASS_FIELD:
        case NodeKind::NK_CLASS_INIT:
        case NodeKind::NK_CLASS_DEINIT: visit_class_def(node); break;
        case NodeKind::NK_CLASS_NEW:    visit_class_new(node); break;
        case NodeKind::NK_CLASS_DELETE: {
            if (!node->children.empty()) visit(node->children[0].get());
            emit(OpCode::OP_CLASS_DELETE, 0, 0);
            break;
        }
        case NodeKind::NK_THIS_REF:
            emit(OpCode::OP_THIS_REF, 0, 0);
            break;
        case NodeKind::NK_TYPEOF_EXPR:
            if (!node->children.empty()) visit(node->children[0].get());
            emit(OpCode::OP_TYPEOF, 0, 0);
            break;
        case NodeKind::NK_INSTANCEOF_EXPR: {
            if (!node->children.empty()) visit(node->children[0].get());
            u32 idx = emit_const(QValue::from_str(node->str_val));
            emit(OpCode::OP_INSTANCEOF, idx, 0);
            break;
        }
        case NodeKind::NK_CAST_EXPR: {
            if (!node->children.empty()) visit(node->children[0].get());
            u32 idx = emit_const(QValue::from_str(node->str_val));
            emit(OpCode::OP_CAST, idx, 0);
            break;
        }
        // ---- v1.2 Inline C++ ----
        case NodeKind::NK_CPP_INLINE: {
            u32 idx = emit_const(QValue::from_str(node->cpp_code));
            emit(OpCode::OP_CPP_INLINE, idx, 0);
            break;
        }
        case NodeKind::NK_CPP_INLINE_BLOCK: {
            u32 idx = emit_const(QValue::from_str(node->cpp_code));
            emit(OpCode::OP_CPP_INLINE_BLK, idx, 0);
            break;
        }
        // ---- v1.2 GFX Renderer ----
        case NodeKind::NK_GFXRENDER_OP:
        case NodeKind::NK_GFXRENDER_LOAD: {
            u32 argc = (u32)node->children.size();
            for (auto& a : node->children) visit(a.get());
            OpCode op;
            switch (node->op_kind) {
                case TokenKind::TK_GFXRENDER_LOAD:   op = OpCode::OP_GFXRENDER_LOAD;   break;
                case TokenKind::TK_GFXRENDER_DETECT: op = OpCode::OP_GFXRENDER_DETECT; break;
                case TokenKind::TK_GFXRENDER_CALL:   op = OpCode::OP_GFXRENDER_CALL;   break;
                case TokenKind::TK_GFXRENDER_PASS:   op = OpCode::OP_GFXRENDER_PASS;   break;
                case TokenKind::TK_GFXRENDER_SYNC:   op = OpCode::OP_GFXRENDER_SYNC;   break;
                default:                              op = OpCode::OP_GFXRENDER_CALL;   break;
            }
            emit(op, argc, 0);
            break;
        }
        // ---- v1.2 HW low-level ----
        case NodeKind::NK_HW_LOWLEVEL: {
            u32 argc = (u32)node->children.size();
            for (auto& a : node->children) visit(a.get());
            OpCode op = map_hw_token_to_op(node->op_kind);
            emit(op, argc, 0);
            break;
        }
        default: break;
    }
}

// ============================================================
//  VISITORS
// ============================================================
void CodeGen::visit_program(ASTNode* node) {
    for (auto& child : node->children) visit(child.get());
}

void CodeGen::visit_block(ASTNode* node) {
    push_scope();
    for (auto& child : node->children) visit(child.get());
    pop_scope();
}

void CodeGen::visit_func_def(ASTNode* node) {
    std::string name = node->str_val;
    // OP_JUMP skips over entire function body when encountered normally
    u32 jump_over = emit(OpCode::OP_JUMP, 0);   // patched later
    
    // func_start = first real instruction of the body
    // We reserve a slot for OP_FUNC_DEF at jump_over+1, body starts after it
    u32 def_ip = emit(OpCode::OP_FUNC_DEF, 0, 0);   // arg0/arg1 patched below
    u32 func_start = current_ip();   // body starts HERE (after OP_FUNC_DEF)
    
    // Record in function table
    module_.functions[name] = func_start;
    
    // Patch OP_FUNC_DEF with the real func_start
    {
        QValue fn_name = QValue::from_str(name);
        module_.code[def_ip].operand = fn_name;
        module_.code[def_ip].arg0    = func_start;
    }
    
    // Push scope for func body
    push_scope();
    
    // Parse param names from func_name (stored in params)
    for (auto& param : node->params) {
        declare_var(param);
    }
    
    // Visit body
    if (!node->children.empty()) visit(node->children[0].get());
    
    // Implicit return
    emit(OpCode::OP_PUSH_NONE);
    emit(OpCode::OP_FUNC_RET);
    
    pop_scope();
    
    u32 func_end = current_ip();
    // Patch the jump-over and OP_FUNC_DEF end
    patch_jump(jump_over, func_end);
    module_.code[def_ip].arg1 = func_end;
}

void CodeGen::visit_func_call(ASTNode* node) {
    u32 argc = (u32)node->children.size();
    for (auto& arg : node->children) visit(arg.get());
    u32 ip = emit(OpCode::OP_FUNC_CALL, argc);
    QValue fn_name = QValue::from_str(node->str_val);
    module_.code[ip].operand = fn_name;
}

void CodeGen::visit_var_decl(ASTNode* node) {
    // Evaluate initializer
    if (!node->children.empty()) {
        visit(node->children[0].get());
    } else {
        emit(OpCode::OP_PUSH_NONE);
    }
    // Declare variable
    declare_var(node->str_val);
    u32 ip = emit(OpCode::OP_VAR_DECL);
    QValue name_v = QValue::from_str(node->str_val);
    module_.code[ip].operand = name_v;
}

void CodeGen::visit_assign(ASTNode* node) {
    // Index assignment: arr[idx] = val
    if (node->op_kind == TokenKind::TK_LBRACKET && node->children.size() >= 2) {
        // Load array onto stack
        u32 load_ip = emit(OpCode::OP_VAR_LOAD);
        module_.code[load_ip].operand = QValue::from_str(node->str_val);
        // Push index
        visit(node->children[0].get());
        // Push new value
        visit(node->children[1].get());
        // OP_ARRAY_SET modifies TOS-2 (array) at TOS-1 (idx) with TOS (val)
        emit(OpCode::OP_ARRAY_SET);
        // Store modified array back
        u32 store_ip = emit(OpCode::OP_VAR_STORE);
        module_.code[store_ip].operand = QValue::from_str(node->str_val);
        return;
    }
    // Visit RHS
    if (!node->children.empty()) {
        visit(node->children[0].get());
    } else {
        emit(OpCode::OP_PUSH_NONE);
    }
    
    // Handle compound assignment: load, op, store
    if (node->op_kind == TokenKind::TK_PLUS_ASSIGN  ||
        node->op_kind == TokenKind::TK_MINUS_ASSIGN ||
        node->op_kind == TokenKind::TK_STAR_ASSIGN  ||
        node->op_kind == TokenKind::TK_SLASH_ASSIGN) {
        // Load current value
        u32 load_ip = emit(OpCode::OP_VAR_LOAD);
        module_.code[load_ip].operand = QValue::from_str(node->str_val);
        // Reorder: value is TOS, loaded is below → need to swap
        emit(OpCode::OP_SWAP);
        // Apply op
        switch (node->op_kind) {
            case TokenKind::TK_PLUS_ASSIGN:  emit(OpCode::OP_ADD); break;
            case TokenKind::TK_MINUS_ASSIGN: emit(OpCode::OP_SUB); break;
            case TokenKind::TK_STAR_ASSIGN:  emit(OpCode::OP_MUL); break;
            case TokenKind::TK_SLASH_ASSIGN: emit(OpCode::OP_DIV); break;
            default: break;
        }
    }
    
    u32 ip = emit(OpCode::OP_VAR_STORE);
    module_.code[ip].operand = QValue::from_str(node->str_val);
}

void CodeGen::visit_return(ASTNode* node) {
    if (!node->children.empty()) visit(node->children[0].get());
    else emit(OpCode::OP_PUSH_NONE);
    emit(OpCode::OP_FUNC_RET);
}

void CodeGen::visit_if(ASTNode* node) {
    // condition
    if (node->children.size() > 0) visit(node->children[0].get());
    u32 jump_false = emit(OpCode::OP_JUMP_IF_NOT, 0);

    // Record sp before then-body (we don't track sp statically, use 0 as sentinel)
    // then body
    if (node->children.size() > 1) visit(node->children[1].get());
    // Drain any expression results left on stack by the then-body (sp sentinel=0 means: don't drain)

    // else
    if (node->children.size() > 2) {
        u32 jump_end = emit(OpCode::OP_JUMP, 0);
        patch_jump(jump_false, current_ip());
        visit(node->children[2].get());
        patch_jump(jump_end, current_ip());
    } else {
        patch_jump(jump_false, current_ip());
    }
}

void CodeGen::visit_loop(ASTNode* node) {
    u32 loop_start = current_ip();
    u32 loop_begin_ip = emit(OpCode::OP_LOOP_BEGIN, loop_start, 0);
    
    loop_stack_.push({});
    loop_stack_.top().loop_start = loop_start;
    
    if (!node->children.empty()) visit(node->children[0].get());
    
    // Unconditional jump back
    emit(OpCode::OP_JUMP, loop_start);
    
    u32 loop_end = current_ip();
    emit(OpCode::OP_LOOP_END);
    
    // Patch breaks
    auto& ctx = loop_stack_.top();
    for (u32 bp : ctx.break_patches)    patch_jump(bp, loop_end);
    for (u32 cp : ctx.continue_patches) patch_jump(cp, loop_start);
    loop_stack_.pop();
    
    module_.code[loop_begin_ip].arg1 = loop_end;
}

void CodeGen::visit_for(ASTNode* node) {
    // for var in iterable: body
    std::string var_name = node->str_val;
    
    // Evaluate iterable
    if (!node->children.empty()) visit(node->children[0].get());
    else { emit(OpCode::OP_PUSH_NONE); }
    
    // Store iterable
    std::string iter_name = "__iter_" + var_name;
    u32 store_ip = emit(OpCode::OP_VAR_DECL);
    module_.code[store_ip].operand = QValue::from_str(iter_name);
    
    // Index counter
    std::string idx_name = "__idx_" + var_name;
    emit(OpCode::OP_PUSH_INT);
    module_.code.back().operand = QValue::from_int(0);
    u32 idx_decl = emit(OpCode::OP_VAR_DECL);
    module_.code[idx_decl].operand = QValue::from_str(idx_name);
    
    u32 loop_start = current_ip();
    u32 loop_begin_ip = emit(OpCode::OP_LOOP_BEGIN, loop_start, 0);
    
    loop_stack_.push({});
    loop_stack_.top().loop_start = loop_start;
    
    // Check: idx < len(iterable)
    u32 load_idx = emit(OpCode::OP_VAR_LOAD);
    module_.code[load_idx].operand = QValue::from_str(idx_name);
    u32 load_iter = emit(OpCode::OP_VAR_LOAD);
    module_.code[load_iter].operand = QValue::from_str(iter_name);
    emit(OpCode::OP_ARRAY_LEN);
    u32 cmp_ip = emit(OpCode::OP_GEQ);
    u32 jump_end = emit(OpCode::OP_JUMP_IF, 0);
    
    // Load element: iterable[idx]
    u32 ld_iter2 = emit(OpCode::OP_VAR_LOAD);
    module_.code[ld_iter2].operand = QValue::from_str(iter_name);
    u32 ld_idx2 = emit(OpCode::OP_VAR_LOAD);
    module_.code[ld_idx2].operand = QValue::from_str(idx_name);
    emit(OpCode::OP_ARRAY_GET);
    
    // Store as loop variable
    declare_var(var_name);
    u32 var_decl_ip = emit(OpCode::OP_VAR_DECL);
    module_.code[var_decl_ip].operand = QValue::from_str(var_name);
    
    // Visit body
    if (node->children.size() > 1) visit(node->children[1].get());
    
    // Increment idx
    u32 ld_idx3 = emit(OpCode::OP_VAR_LOAD);
    module_.code[ld_idx3].operand = QValue::from_str(idx_name);
    emit(OpCode::OP_PUSH_INT);
    module_.code.back().operand = QValue::from_int(1);
    emit(OpCode::OP_ADD);
    u32 store_idx = emit(OpCode::OP_VAR_STORE);
    module_.code[store_idx].operand = QValue::from_str(idx_name);
    
    // Jump back
    emit(OpCode::OP_JUMP, loop_start);
    
    u32 loop_end = current_ip();
    emit(OpCode::OP_LOOP_END);
    
    patch_jump(jump_end, loop_end);
    auto& ctx = loop_stack_.top();
    for (u32 bp : ctx.break_patches)    patch_jump(bp, loop_end);
    for (u32 cp : ctx.continue_patches) patch_jump(cp, loop_start);
    loop_stack_.pop();
    module_.code[loop_begin_ip].arg1 = loop_end;
}

void CodeGen::visit_while(ASTNode* node) {
    u32 loop_start = current_ip();
    u32 loop_begin_ip = emit(OpCode::OP_LOOP_BEGIN, loop_start, 0);
    
    loop_stack_.push({});
    loop_stack_.top().loop_start = loop_start;
    
    // Condition
    if (!node->children.empty()) visit(node->children[0].get());
    u32 jump_end = emit(OpCode::OP_JUMP_IF_NOT, 0);
    
    // Body
    if (node->children.size() > 1) visit(node->children[1].get());
    
    emit(OpCode::OP_JUMP, loop_start);
    
    u32 loop_end = current_ip();
    emit(OpCode::OP_LOOP_END);
    
    patch_jump(jump_end, loop_end);
    auto& ctx = loop_stack_.top();
    for (u32 bp : ctx.break_patches)    patch_jump(bp, loop_end);
    for (u32 cp : ctx.continue_patches) patch_jump(cp, loop_start);
    loop_stack_.pop();
    module_.code[loop_begin_ip].arg1 = loop_end;
}

void CodeGen::visit_foreach(ASTNode* node) {
    // Same as for
    visit_for(node);
}

void CodeGen::visit_repeat(ASTNode* node) {
    // repeat N times: body
    if (!node->children.empty()) visit(node->children[0].get());
    
    // Store count
    std::string cnt_name = "__repeat_cnt";
    u32 decl_ip = emit(OpCode::OP_VAR_DECL);
    module_.code[decl_ip].operand = QValue::from_str(cnt_name);
    
    // idx = 0
    std::string idx_name = "__repeat_idx";
    emit(OpCode::OP_PUSH_INT);
    module_.code.back().operand = QValue::from_int(0);
    u32 idx_decl = emit(OpCode::OP_VAR_DECL);
    module_.code[idx_decl].operand = QValue::from_str(idx_name);
    
    u32 loop_start = current_ip();
    u32 loop_begin_ip = emit(OpCode::OP_LOOP_BEGIN, loop_start, 0);
    
    loop_stack_.push({});
    loop_stack_.top().loop_start = loop_start;
    
    // Check idx < count
    u32 ld_idx = emit(OpCode::OP_VAR_LOAD);
    module_.code[ld_idx].operand = QValue::from_str(idx_name);
    u32 ld_cnt = emit(OpCode::OP_VAR_LOAD);
    module_.code[ld_cnt].operand = QValue::from_str(cnt_name);
    emit(OpCode::OP_GEQ);
    u32 jump_end = emit(OpCode::OP_JUMP_IF, 0);
    
    // Body
    if (node->children.size() > 1) visit(node->children[1].get());
    
    // Increment
    u32 ld2 = emit(OpCode::OP_VAR_LOAD);
    module_.code[ld2].operand = QValue::from_str(idx_name);
    emit(OpCode::OP_PUSH_INT);
    module_.code.back().operand = QValue::from_int(1);
    emit(OpCode::OP_ADD);
    u32 st2 = emit(OpCode::OP_VAR_STORE);
    module_.code[st2].operand = QValue::from_str(idx_name);
    
    emit(OpCode::OP_JUMP, loop_start);
    
    u32 loop_end = current_ip();
    emit(OpCode::OP_LOOP_END);
    patch_jump(jump_end, loop_end);
    
    auto& ctx = loop_stack_.top();
    for (u32 bp : ctx.break_patches)    patch_jump(bp, loop_end);
    for (u32 cp : ctx.continue_patches) patch_jump(cp, loop_start);
    loop_stack_.pop();
    module_.code[loop_begin_ip].arg1 = loop_end;
}

void CodeGen::visit_break(ASTNode* node) {
    if (!loop_stack_.empty()) {
        u32 ip = emit(OpCode::OP_JUMP, 0);
        loop_stack_.top().break_patches.push_back(ip);
    }
}

void CodeGen::visit_continue(ASTNode* node) {
    if (!loop_stack_.empty()) {
        u32 ip = emit(OpCode::OP_JUMP, loop_stack_.top().loop_start);
        loop_stack_.top().continue_patches.push_back(ip);
    }
}

void CodeGen::visit_binary_op(ASTNode* node) {
    visit(node->children[0].get());
    visit(node->children[1].get());
    switch (node->op_kind) {
        case TokenKind::TK_PLUS:    emit(OpCode::OP_ADD);     break;
        case TokenKind::TK_MINUS:   emit(OpCode::OP_SUB);     break;
        case TokenKind::TK_STAR:    emit(OpCode::OP_MUL);     break;
        case TokenKind::TK_SLASH:   emit(OpCode::OP_DIV);     break;
        case TokenKind::TK_PERCENT: emit(OpCode::OP_MOD);     break;
        case TokenKind::TK_CARET:   emit(OpCode::OP_POW);     break;
        case TokenKind::TK_EQ:      emit(OpCode::OP_EQ);      break;
        case TokenKind::TK_NEQ:     emit(OpCode::OP_NEQ);     break;
        case TokenKind::TK_LT:      emit(OpCode::OP_LT);      break;
        case TokenKind::TK_GT:      emit(OpCode::OP_GT);      break;
        case TokenKind::TK_LEQ:     emit(OpCode::OP_LEQ);     break;
        case TokenKind::TK_GEQ:     emit(OpCode::OP_GEQ);     break;
        case TokenKind::TK_AND:     emit(OpCode::OP_AND);     break;
        case TokenKind::TK_OR:      emit(OpCode::OP_OR);      break;
        case TokenKind::TK_AMP:     emit(OpCode::OP_BIT_AND); break;
        case TokenKind::TK_PIPE:    emit(OpCode::OP_BIT_OR);  break;
        case TokenKind::TK_LSHIFT:  emit(OpCode::OP_LSHIFT);  break;
        case TokenKind::TK_RSHIFT:  emit(OpCode::OP_RSHIFT);  break;
        default:                    emit(OpCode::OP_NOP);      break;
    }
}

void CodeGen::visit_unary_op(ASTNode* node) {
    visit(node->children[0].get());
    switch (node->op_kind) {
        case TokenKind::TK_MINUS:    emit(OpCode::OP_NEG);     break;
        case TokenKind::TK_BANG:     emit(OpCode::OP_NOT);     break;
        case TokenKind::TK_NOT:      emit(OpCode::OP_NOT);     break;
        case TokenKind::TK_TILDE:    emit(OpCode::OP_BIT_NOT); break;
        default:                     emit(OpCode::OP_NOP);     break;
    }
}

void CodeGen::visit_int_lit(ASTNode* node) {
    u32 ip = emit(OpCode::OP_PUSH_INT);
    module_.code[ip].operand = QValue::from_int(node->int_val);
}

void CodeGen::visit_float_lit(ASTNode* node) {
    u32 ip = emit(OpCode::OP_PUSH_FLOAT);
    module_.code[ip].operand = QValue::from_float(node->float_val);
}

void CodeGen::visit_str_lit(ASTNode* node) {
    u32 ip = emit(OpCode::OP_PUSH_STR);
    module_.code[ip].operand = QValue::from_str(node->str_val);
}

void CodeGen::visit_bool_lit(ASTNode* node) {
    emit(OpCode::OP_PUSH_BOOL, node->bool_val ? 1 : 0);
}

void CodeGen::visit_nan_lit(ASTNode* node) {
    emit(OpCode::OP_PUSH_NAN);
}

void CodeGen::visit_ident(ASTNode* node) {
    u32 ip = emit(OpCode::OP_VAR_LOAD);
    module_.code[ip].operand = QValue::from_str(node->str_val);
}

void CodeGen::visit_array_lit(ASTNode* node) {
    u32 n = (u32)node->children.size();
    for (auto& child : node->children) visit(child.get());
    emit(OpCode::OP_ARRAY_CREATE, n);
}

void CodeGen::visit_map_lit(ASTNode* node) {
    emit(OpCode::OP_MAP_CREATE, (u32)node->children.size() / 2);
    for (usize i = 0; i + 1 < node->children.size(); i += 2) {
        visit(node->children[i].get());
        visit(node->children[i+1].get());
        emit(OpCode::OP_MAP_SET);
    }
}

void CodeGen::visit_index(ASTNode* node) {
    visit(node->children[0].get());
    if (node->children.size() > 1) visit(node->children[1].get());
    emit(OpCode::OP_ARRAY_GET);
}

void CodeGen::visit_print(ASTNode* node) {
    u32 argc = (u32)node->children.size();
    for (auto& child : node->children) visit(child.get());
    emit(OpCode::OP_PRINT, argc);
}

void CodeGen::visit_input(ASTNode* node) {
    std::string prompt = node->children.empty() ? "" :
        (node->children[0]->kind == NodeKind::NK_STRING_LITERAL ? node->children[0]->str_val : "");
    u32 ip = emit(OpCode::OP_INPUT);
    module_.code[ip].operand = QValue::from_str(prompt);
}

void CodeGen::visit_split(ASTNode* node) {
    u32 nargs = (u32)node->children.size();
    // Push args: first = string, second (optional) = delimiter
    // For OP_SPLIT: stack order = [str, delim?] with delim on top
    // Push string first, then delimiter if present
    if (nargs >= 1) visit(node->children[0].get());  // string
    if (nargs >= 2) visit(node->children[1].get());  // delimiter
    emit(OpCode::OP_SPLIT, nargs);
}

void CodeGen::visit_point(ASTNode* node) {
    if (!node->children.empty()) visit(node->children[0].get());
    u32 ip = emit(OpCode::OP_POINT);
    module_.code[ip].operand = QValue::from_str(node->str_val);
}

void CodeGen::visit_save(ASTNode* node) {
    if (!node->children.empty()) visit(node->children[0].get());
    u32 ip = emit(OpCode::OP_SAVE);
    module_.code[ip].operand = QValue::from_str(node->str_val);
}

void CodeGen::visit_mov(ASTNode* node) {
    if (!node->children.empty()) visit(node->children[0].get());
    u32 ip = emit(OpCode::OP_MOV);
    module_.code[ip].operand = QValue::from_str(node->str_val);
}

void CodeGen::visit_math_expr(ASTNode* node) {
    u32 ip = emit(OpCode::OP_UTIL_MATH);
    module_.code[ip].operand = QValue::from_str(node->str_val);
}

void CodeGen::visit_gpu_render(ASTNode* node) {
    u32 ip = emit(OpCode::OP_GPU_RENDER);
    module_.code[ip].operand = QValue::from_str(node->str_val);
}

void CodeGen::visit_hw_op(ASTNode* node) {
    for (auto& child : node->children) visit(child.get());
    switch (node->op_kind) {
        case TokenKind::TK_HW_READ:  emit(OpCode::OP_HW_READ);  break;
        case TokenKind::TK_HW_WRITE: emit(OpCode::OP_HW_WRITE); break;
        case TokenKind::TK_HW_IOCTL: emit(OpCode::OP_HW_IOCTL); break;
        default:                     emit(OpCode::OP_NOP);       break;
    }
}

void CodeGen::visit_cpu_op(ASTNode* node) {
    for (auto& child : node->children) visit(child.get());
    switch (node->op_kind) {
        case TokenKind::TK_CPU_FENCE:   emit(OpCode::OP_CPU_FENCE);  break;
        case TokenKind::TK_CPU_PAUSE:   emit(OpCode::OP_CPU_PAUSE);  break;
        case TokenKind::TK_CPU_RDTSC:   emit(OpCode::OP_CPU_RDTSC);  break;
        case TokenKind::TK_CPU_SYSCALL: emit(OpCode::OP_CPU_SYSCALL);break;
        default:                        emit(OpCode::OP_NOP);         break;
    }
}

void CodeGen::visit_gpu_op(ASTNode* node) {
    for (auto& child : node->children) visit(child.get());
    emit(OpCode::OP_GPU_DISPATCH);
}

void CodeGen::visit_asm_block(ASTNode* node) {
    u32 ip = emit(OpCode::OP_ASM_BLOCK);
    module_.code[ip].operand = QValue::from_str(node->str_val);
}

void CodeGen::visit_mem_op(ASTNode* node) {
    for (auto& child : node->children) visit(child.get());
    switch (node->op_kind) {
        case TokenKind::TK_MEM_ALLOC: emit(OpCode::OP_MEM_ALLOC); break;
        case TokenKind::TK_MEM_FREE:  emit(OpCode::OP_MEM_FREE);  break;
        case TokenKind::TK_MEM_ZERO:  emit(OpCode::OP_MEM_ZERO);  break;
        case TokenKind::TK_MEM_COPY:  emit(OpCode::OP_MEM_COPY);  break;
        default:                      emit(OpCode::OP_NOP);        break;
    }
}

void CodeGen::visit_file_op(ASTNode* node) {
    for (auto& child : node->children) visit(child.get());
    switch (node->op_kind) {
        case TokenKind::TK_FILE_READ:     emit(OpCode::OP_FILE_READ);  break;
        case TokenKind::TK_FILE_WRITE:    emit(OpCode::OP_FILE_WRITE); break;
        case TokenKind::TK_FILE_READ_ALL: emit(OpCode::OP_FILE_READ);  break;
        case TokenKind::TK_FILE_EXISTS:   emit(OpCode::OP_FILE_EXISTS);break;
        default:                          emit(OpCode::OP_NOP);         break;
    }
}

void CodeGen::visit_cpp_call(ASTNode* node) {
    u32 argc = (u32)node->children.size();
    for (auto& child : node->children) visit(child.get());
    u32 ip = emit(OpCode::OP_CPP_CALL, argc);
    module_.code[ip].operand = QValue::from_str(node->str_val);
}

void CodeGen::visit_ml_op(ASTNode* node) {
    for (auto& child : node->children) visit(child.get());
    u32 ip = emit(OpCode::OP_ML_FORWARD);
    module_.code[ip].operand = QValue::from_str(node->str_val);
}

void CodeGen::visit_import(ASTNode* node) {
    u32 ip = emit(OpCode::OP_IMPORT);
    module_.code[ip].operand = QValue::from_str(node->str_val);
}

void CodeGen::visit_using(ASTNode* node) {
    u32 ip = emit(OpCode::OP_USING);
    module_.code[ip].operand = QValue::from_str(node->str_val);
}

// v1.3: include "header.qh"
// Emits OP_QH_INCLUDE with the header path as operand.
// The runtime loads, compiles, and merges the .qh functions.
void CodeGen::visit_qh_include(ASTNode* node) {
    u32 ip = emit(OpCode::OP_QH_INCLUDE);
    module_.code[ip].operand = QValue::from_str(node->str_val);
}

// v1.3.1: Quartz API — generic visitor for all 10 api_* keywords.
// Pushes each argument onto the stack, then emits the appropriate OP_API_*.
// The opcode is stored in node->int_val (set by parse_api_call).
void CodeGen::visit_api_call(ASTNode* node) {
    // Visit and push all argument expressions
    for (auto& child : node->children) {
        visit(child.get());
    }
    u32 argc = (u32)node->children.size();
    OpCode op = (OpCode)(u32)node->int_val;
    u32 ip = emit(op);
    module_.code[ip].arg0 = argc;           // argc
    module_.code[ip].operand = QValue::from_str(node->str_val);  // keyword name
}

void CodeGen::visit_wait(ASTNode* node) {
    if (!node->children.empty()) {
        visit(node->children[0].get());
        // sleep(val)
        u32 ip = emit(OpCode::OP_FUNC_CALL, 1);
        module_.code[ip].operand = QValue::from_str("sleep");
    }
}


// ============================================================
//  v1.2 OOP visitors
// ============================================================

// ============================================================
//  v1.2 Field access / method call codegen
// ============================================================
void CodeGen::visit_field_access(ASTNode* node) {
    // obj.field or obj.method(args...)
    // child[0] = object expression
    // str_val = field/method name
    // is_variadic = true means method CALL, false means field GET
    if (!node->children.empty())
        visit(node->children[0].get());  // push object

    std::string member = node->str_val;
    u32 name_idx = emit_ident(member);

    if (node->is_variadic) {
        // Method call: child[1..N] are arguments
        u32 argc = (u32)node->children.size() - 1;
        for (u32 i = 1; i <= argc; ++i)
            visit(node->children[i].get());
        emit(OpCode::OP_METHOD_CALL, name_idx, argc);
    } else if (node->children.size() > 1) {
        // Field SET: last child is the value being assigned
        visit(node->children.back().get());  // value
        emit(OpCode::OP_SET_FIELD, name_idx, 0);
    } else {
        // Field GET
        emit(OpCode::OP_GET_FIELD, name_idx, 0);
    }
}

void CodeGen::visit_field_set(ASTNode* node) {
    // obj.field = value
    // child[0] = object, child[1] = value
    if (node->children.size() >= 2) {
        visit(node->children[0].get());  // object
        visit(node->children[1].get());  // value
    }
    u32 name_idx = emit_ident(node->str_val);
    emit(OpCode::OP_SET_FIELD, name_idx, 0);
}

void CodeGen::visit_class_def(ASTNode* node) {
    std::string cname = node->class_name.empty() ? node->str_val : node->class_name;

    // Emit OP_JUMP to skip class body when encountered at runtime
    u32 jump_over = emit(OpCode::OP_JUMP, 0);

    // Record class start IP
    u32 class_start = current_ip();

    // Emit OP_CLASS_DEF with class name in identifiers
    u32 name_idx = emit_ident(cname);
    emit(OpCode::OP_CLASS_DEF, name_idx, 0);

    // Emit base class inheritance
    for (auto& base : node->base_classes) {
        u32 bidx = emit_ident(base);
        emit(OpCode::OP_CLASS_INHERIT, bidx, 0);
    }

    // Register class in functions table so methods can be found
    module_.functions[cname] = class_start;

    // Visit class body — register each method in the functions table
    for (auto& ch : node->children) {
        if (!ch) continue;
        // NK_CLASS_BODY: visit members
        if (ch->kind == NodeKind::NK_CLASS_BODY) {
            for (auto& member : ch->children) {
                if (!member) continue;
                // NK_CLASS_METHOD / NK_CLASS_INIT: compile as function
                if (member->kind == NodeKind::NK_CLASS_METHOD ||
                    member->kind == NodeKind::NK_CLASS_INIT   ||
                    member->kind == NodeKind::NK_CLASS_DEINIT) {

                    std::string mname = member->func_name.empty()
                                        ? member->str_val : member->func_name;
                    std::string qualified = cname + "_" + mname;

                    // Skip over method body at runtime
                    u32 m_jump = emit(OpCode::OP_JUMP, 0);
                    u32 m_start = current_ip();

                    // Register method in functions table (both qualified and bare)
                    module_.functions[qualified] = m_start;
                    module_.functions[mname]     = m_start;

                    // Emit method body
                    push_scope();
                    declare_var("this");  // 'this' is available inside methods
                    if (!member->children.empty()) visit(member->children[0].get());
                    emit(OpCode::OP_PUSH_NONE);
                    emit(OpCode::OP_FUNC_RET);
                    pop_scope();

                    // Patch jump over method
                    u32 m_end = current_ip();
                    module_.code[m_jump].arg0 = m_end;

                } else if (member->kind == NodeKind::NK_CLASS_FIELD) {
                    // Field: emit as class-level var init
                    u32 fidx = emit_ident(member->str_val);
                    emit(OpCode::OP_CLASS_FIELD, fidx, member->is_static ? 1 : 0);
                    if (!member->children.empty()) visit(member->children[0].get());
                }
            }
        } else {
            // Direct method node (not wrapped in body)
            visit(ch.get());
        }
    }

    // Patch jump over entire class block
    u32 class_end = current_ip();
    module_.code[jump_over].arg0 = class_end;
}

void CodeGen::visit_class_new(ASTNode* node) {
    // Push constructor args
    u32 argc = (u32)node->children.size();
    for (auto& a : node->children) visit(a.get());
    // Emit OP_CLASS_NEW with class name in identifiers
    u32 name_idx = emit_ident(node->class_name);
    emit(OpCode::OP_CLASS_NEW, name_idx, argc);
}

OpCode CodeGen::map_hw_token_to_op(TokenKind k) {
    switch (k) {
        case TokenKind::TK_HW_REG_READ:       return OpCode::OP_HW_REG_READ;
        case TokenKind::TK_HW_REG_WRITE:      return OpCode::OP_HW_REG_WRITE;
        case TokenKind::TK_HW_PORT_IN:        return OpCode::OP_HW_PORT_IN;
        case TokenKind::TK_HW_PORT_OUT:       return OpCode::OP_HW_PORT_OUT;
        case TokenKind::TK_HW_MMIO_MAP:       return OpCode::OP_HW_MMIO_MAP;
        case TokenKind::TK_HW_MMIO_UNMAP:     return OpCode::OP_HW_MMIO_UNMAP;
        case TokenKind::TK_HW_CACHE_INV:      return OpCode::OP_HW_CACHE_INV;
        case TokenKind::TK_HW_CACHE_CLEAN:    return OpCode::OP_HW_CACHE_CLEAN;
        case TokenKind::TK_HW_TLB_INV:        return OpCode::OP_HW_TLB_INV;
        case TokenKind::TK_HW_FENCE_SY:       return OpCode::OP_HW_FENCE_SY;
        case TokenKind::TK_HW_FENCE_ST:       return OpCode::OP_HW_FENCE_ST;
        case TokenKind::TK_HW_FENCE_LD:       return OpCode::OP_HW_FENCE_LD;
        case TokenKind::TK_HW_BARRIER_ISB:    return OpCode::OP_HW_BARRIER_ISB;
        case TokenKind::TK_HW_BARRIER_DSB:    return OpCode::OP_HW_BARRIER_DSB;
        case TokenKind::TK_HW_BARRIER_DMB:    return OpCode::OP_HW_BARRIER_DMB;
        case TokenKind::TK_HW_PREFETCH_L1:    return OpCode::OP_HW_PREFETCH_L1;
        case TokenKind::TK_HW_PREFETCH_L2:    return OpCode::OP_HW_PREFETCH_L2;
        case TokenKind::TK_HW_PREFETCH_L3:    return OpCode::OP_HW_PREFETCH_L3;
        case TokenKind::TK_HW_ATOMIC_OR:      return OpCode::OP_HW_ATOMIC_OR;
        case TokenKind::TK_HW_ATOMIC_AND:     return OpCode::OP_HW_ATOMIC_AND;
        case TokenKind::TK_HW_ATOMIC_XOR:     return OpCode::OP_HW_ATOMIC_XOR;
        case TokenKind::TK_HW_ATOMIC_NAND:    return OpCode::OP_HW_ATOMIC_NAND;
        case TokenKind::TK_HW_ATOMIC_MIN:     return OpCode::OP_HW_ATOMIC_MIN;
        case TokenKind::TK_HW_ATOMIC_MAX:     return OpCode::OP_HW_ATOMIC_MAX;
        case TokenKind::TK_HW_SPINLOCK_INIT:  return OpCode::OP_HW_SPINLOCK_INIT;
        case TokenKind::TK_HW_SPINLOCK_LOCK:  return OpCode::OP_HW_SPINLOCK_LOCK;
        case TokenKind::TK_HW_SPINLOCK_UNLOCK:return OpCode::OP_HW_SPINLOCK_UNLOCK;
        case TokenKind::TK_HW_SPINLOCK_TRY:   return OpCode::OP_HW_SPINLOCK_TRY;
        case TokenKind::TK_HW_CAS_LOOP:       return OpCode::OP_HW_CAS_LOOP;
        case TokenKind::TK_HW_LL_SC:          return OpCode::OP_HW_LL_SC;
        case TokenKind::TK_HW_LOAD_ACQUIRE:   return OpCode::OP_HW_LOAD_ACQUIRE;
        case TokenKind::TK_HW_STORE_RELEASE:  return OpCode::OP_HW_STORE_RELEASE;
        case TokenKind::TK_HW_WFE:            return OpCode::OP_HW_WFE;
        case TokenKind::TK_HW_SEV:            return OpCode::OP_HW_SEV;
        default:                              return OpCode::OP_NOP;
    }
}

} // namespace quartz
