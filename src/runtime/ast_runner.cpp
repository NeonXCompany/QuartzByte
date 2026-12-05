#include "../../include/runtime/ast_runner.hpp"
#include "../../include/hardware/hardware_director.hpp"
// v1.3: compiler headers needed for .qh include at runtime
#include "../../include/compiler/lexer.hpp"
#include "../../include/compiler/parser.hpp"
#include "../../include/compiler/codegen.hpp"
#include <cstdio>
#include <cstring>
#include <iostream>
#include <sstream>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <sys/stat.h>
// v1.3.1: Quartz API — networking + dynamic loading
#include <dlfcn.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <unistd.h>
#include <fcntl.h>
#include <poll.h>
#include <map>
#include <thread>
#include <atomic>
#include <mutex>
#include <functional>

namespace quartz {

// ============================================================
//  QValue::to_string
// ============================================================
std::string QValue::to_string() const {
    switch (kind) {
        case QValueKind::QVK_INT:    return std::to_string(int_val);
        case QValueKind::QVK_FLOAT: {
            std::ostringstream oss;
            oss << float_val;
            return oss.str();
        }
        case QValueKind::QVK_BOOL:   return bool_val ? "true" : "false";
        case QValueKind::QVK_STRING: return str_val;
        case QValueKind::QVK_NAN:    return "NaN";
        case QValueKind::QVK_NONE:   return "none";
        case QValueKind::QVK_ARRAY: {
            std::string s = "[";
            for (usize i = 0; i < array_val.size(); ++i) {
                if (i) s += ", ";
                s += array_val[i].to_string();
            }
            return s + "]";
        }
        default: return "<value>";
    }
}

// ============================================================
//  QError::format
// ============================================================
std::string QError::format() const {
    if (is_ok()) return "OK";
    std::ostringstream oss;
    oss << "[Quartz Error] ";
    switch (kind) {
        case QErrorKind::QE_SYNTAX:     oss << "SyntaxError"; break;
        case QErrorKind::QE_RUNTIME:    oss << "RuntimeError"; break;
        case QErrorKind::QE_TYPE:       oss << "TypeError"; break;
        case QErrorKind::QE_MEMORY:     oss << "MemoryError"; break;
        case QErrorKind::QE_DIVIDE_ZERO:oss << "DivisionByZero"; break;
        case QErrorKind::QE_NULL_PTR:   oss << "NullPointer"; break;
        case QErrorKind::QE_OUT_OF_BOUNDS: oss << "OutOfBounds"; break;
        case QErrorKind::QE_IO:         oss << "IOError"; break;
        case QErrorKind::QE_UNDEFINED:  oss << "UndefinedVariable"; break;
        default:                        oss << "Error"; break;
    }
    if (loc.filename) oss << " at " << loc.filename;
    if (loc.line)     oss << ":" << loc.line << ":" << loc.col;
    oss << ": " << message;
    return oss.str();
}

// ============================================================
//  DATA PROCESSOR
// ============================================================
void DataProcessor::push_batch(const std::vector<QValue>& items) {
    if (data_.empty())
        start_time_ = std::chrono::high_resolution_clock::now();
    data_.insert(data_.end(), items.begin(), items.end());
    items_processed_ += items.size();
}

QValue DataProcessor::reduce_sum() {
    f64 s = 0.0;
    for (auto& v : data_) {
        if (v.kind == QValueKind::QVK_INT)   s += (f64)v.int_val;
        else if (v.kind == QValueKind::QVK_FLOAT) s += v.float_val;
    }
    return QValue::from_float(s);
}

QValue DataProcessor::reduce_avg() {
    if (data_.empty()) return QValue::nan_val();
    QValue s = reduce_sum();
    return QValue::from_float(s.float_val / (f64)data_.size());
}

QValue DataProcessor::reduce_max() {
    if (data_.empty()) return QValue::nan_val();
    f64 m = -1e308;
    for (auto& v : data_) {
        f64 x = (v.kind == QValueKind::QVK_INT) ? (f64)v.int_val : v.float_val;
        if (x > m) m = x;
    }
    return QValue::from_float(m);
}

QValue DataProcessor::reduce_min() {
    if (data_.empty()) return QValue::nan_val();
    f64 m = 1e308;
    for (auto& v : data_) {
        f64 x = (v.kind == QValueKind::QVK_INT) ? (f64)v.int_val : v.float_val;
        if (x < m) m = x;
    }
    return QValue::from_float(m);
}

std::vector<QValue> DataProcessor::filter(std::function<bool(const QValue&)> pred) {
    std::vector<QValue> out;
    out.reserve(data_.size());
    for (auto& v : data_) if (pred(v)) out.push_back(v);
    return out;
}

std::vector<QValue> DataProcessor::map_fn(std::function<QValue(const QValue&)> fn) {
    std::vector<QValue> out;
    out.reserve(data_.size());
    for (auto& v : data_) out.push_back(fn(v));
    return out;
}

void DataProcessor::sort_data(bool ascending) {
    std::sort(data_.begin(), data_.end(), [ascending](const QValue& a, const QValue& b) {
        f64 va = (a.kind == QValueKind::QVK_INT) ? (f64)a.int_val : a.float_val;
        f64 vb = (b.kind == QValueKind::QVK_INT) ? (f64)b.int_val : b.float_val;
        return ascending ? va < vb : va > vb;
    });
}

f64 DataProcessor::throughput() const {
    auto now = std::chrono::high_resolution_clock::now();
    f64 secs = std::chrono::duration<f64>(now - start_time_).count();
    if (secs <= 0.0) return 0.0;
    return (f64)items_processed_ / secs;
}

// ============================================================
//  AST RUNNER CONSTRUCTOR
// ============================================================
ASTRunner::ASTRunner()
    : logic_(LogicProcessor::instance()),
      mem_(MemoryManager::instance()),
      data_proc_(1 << 20)   // 1M item capacity
{
    stack_.resize(4096);
    sp_ = 0;
    
    // Register stdlib native functions
    register_stdlib();
}

ASTRunner::~ASTRunner() {
    reset();
}

void ASTRunner::reset() {
    sp_   = 0;
    ip_   = 0;
    error_flag_ = false;
    globals_.clear();
    while (!frames_.empty()) frames_.pop_back();
    while (!loop_bounds_.empty()) loop_bounds_.pop();
}

// ============================================================
//  STACK HELPERS
// ============================================================
QZ_INLINE void ASTRunner::push(QValue v) {
    if (QZ_UNLIKELY(sp_ >= stack_.size())) stack_.resize(stack_.size() * 2);
    stack_[sp_++] = std::move(v);
}

QZ_INLINE QValue ASTRunner::pop() {
    if (QZ_UNLIKELY(sp_ == 0)) {
        set_error(QErrorKind::QE_RUNTIME, "Stack underflow");
        return QValue::none_val();
    }
    return std::move(stack_[--sp_]);
}

QZ_INLINE QValue& ASTRunner::top() {
    if (QZ_UNLIKELY(sp_ == 0)) {
        set_error(QErrorKind::QE_RUNTIME, "Stack empty");
        static QValue dummy = QValue::none_val();
        return dummy;
    }
    return stack_[sp_ - 1];
}

QZ_INLINE QValue& ASTRunner::peek(usize off) {
    if (QZ_UNLIKELY(sp_ < off)) {
        static QValue dummy = QValue::none_val();
        return dummy;
    }
    return stack_[sp_ - off];
}

void ASTRunner::set_error(QErrorKind k, const std::string& msg) {
    error_flag_ = true;
    last_error_  = QError(k, msg);
    fprintf(stderr, "%s\n", last_error_.format().c_str());
}

// ============================================================
//  VARIABLE RESOLUTION
// ============================================================
QValue* ASTRunner::resolve_var(const std::string& name) {
    // Check call frames top-down
    for (int i = (int)frames_.size() - 1; i >= 0; --i) {
        auto& f = frames_[i];
        auto  it = f.locals.find(name);
        if (it != f.locals.end()) {
            u32 idx = it->second;
            if (idx < f.local_values.size()) return &f.local_values[idx];
        }
    }
    // Check globals
    auto git = globals_.find(name);
    if (git != globals_.end()) return &git->second;
    return nullptr;
}

void ASTRunner::set_var(const std::string& name, QValue v) {
    // Set in innermost frame if exists
    if (!frames_.empty()) {
        auto& f = frames_.back();
        auto it = f.locals.find(name);
        if (it != f.locals.end()) {
            u32 idx = it->second;
            if (idx < f.local_values.size()) {
                f.local_values[idx] = std::move(v);
                return;
            }
        }
    }
    globals_[name] = std::move(v);
}

// ============================================================
//  EXECUTE ONE INSTRUCTION
// ============================================================
QZ_HOT bool ASTRunner::execute_one(const Instruction& instr) {
    instr_count_.fetch_add(1, std::memory_order_relaxed);
    
    switch (instr.op) {
    // ---- Literals ----
    case OpCode::OP_NOP:        return true;
    case OpCode::OP_HALT:       return false;
    
    case OpCode::OP_PUSH_INT:
        push(instr.operand.kind != QValueKind::QVK_NONE
             ? instr.operand : QValue::from_int((i64)instr.arg0));
        return true;
    case OpCode::OP_PUSH_FLOAT:
        push(instr.operand);
        return true;
    case OpCode::OP_PUSH_STR:
        push(instr.operand);
        return true;
    case OpCode::OP_PUSH_BOOL:
        push(QValue::from_bool(instr.arg0 != 0));
        return true;
    case OpCode::OP_PUSH_NAN:
        push(QValue::nan_val());
        return true;
    case OpCode::OP_PUSH_NONE:
        push(QValue::none_val());
        return true;
    
    case OpCode::OP_POP:        pop(); return true;
    case OpCode::OP_DUP:        push(top()); return true;
    case OpCode::OP_SWAP: {
        if (sp_ < 2) { set_error(QErrorKind::QE_RUNTIME, "SWAP: not enough items"); return false; }
        std::swap(stack_[sp_-1], stack_[sp_-2]);
        return true;
    }
    
    // ---- Variable ops ----
    case OpCode::OP_VAR_DECL: {
        std::string name = instr.operand.str_val;
        QValue val = (sp_ > 0) ? pop() : QValue::none_val();
        if (!frames_.empty()) {
            auto& f = frames_.back();
            u32 idx = (u32)f.local_values.size();
            f.locals[name] = idx;
            f.local_values.push_back(std::move(val));
        } else {
            globals_[name] = std::move(val);
        }
        return true;
    }
    case OpCode::OP_VAR_LOAD: {
        std::string name = instr.operand.str_val;
        QValue* ptr = resolve_var(name);
        if (!ptr) {
            // Undefined: push none and warn
            push(QValue::none_val());
            fprintf(stderr, "[Quartz] Warning: undefined variable '%s'\n", name.c_str());
        } else {
            push(*ptr);
        }
        return true;
    }
    case OpCode::OP_VAR_STORE: {
        std::string name = instr.operand.str_val;
        QValue val = pop();
        set_var(name, std::move(val));
        return true;
    }
    
    // ---- Arithmetic ----
    case OpCode::OP_ADD: { QValue b = pop(); QValue a = pop(); push(logic_.eval_add(a, b)); return true; }
    case OpCode::OP_SUB: { QValue b = pop(); QValue a = pop(); push(logic_.eval_sub(a, b)); return true; }
    case OpCode::OP_MUL: { QValue b = pop(); QValue a = pop(); push(logic_.eval_mul(a, b)); return true; }
    case OpCode::OP_DIV: { QValue b = pop(); QValue a = pop(); push(logic_.eval_div(a, b)); return true; }
    case OpCode::OP_MOD: { QValue b = pop(); QValue a = pop(); push(logic_.eval_mod(a, b)); return true; }
    case OpCode::OP_POW: { QValue b = pop(); QValue a = pop(); push(logic_.eval_pow(a, b)); return true; }
    case OpCode::OP_NEG: { QValue a = pop(); push(logic_.eval_neg(a)); return true; }
    case OpCode::OP_ABS: { QValue a = pop(); push(logic_.eval_abs(a)); return true; }
    case OpCode::OP_SQRT:{ QValue a = pop(); push(logic_.eval_sqrt(a)); return true; }
    case OpCode::OP_FLOOR:{ QValue a = pop(); push(logic_.eval_floor(a)); return true; }
    case OpCode::OP_CEIL: { QValue a = pop(); push(logic_.eval_ceil(a)); return true; }
    case OpCode::OP_ROUND:{ QValue a = pop(); push(logic_.eval_round(a)); return true; }
    case OpCode::OP_TRUNC:{ QValue a = pop(); push(logic_.eval_trunc(a)); return true; }
    case OpCode::OP_FRAC: { QValue a = pop(); push(logic_.eval_frac(a)); return true; }
    
    // ---- Comparison ----
    case OpCode::OP_EQ:  { QValue b = pop(); QValue a = pop(); push(logic_.eval_eq(a,b));  return true; }
    case OpCode::OP_NEQ: { QValue b = pop(); QValue a = pop(); push(logic_.eval_neq(a,b)); return true; }
    case OpCode::OP_LT:  { QValue b = pop(); QValue a = pop(); push(logic_.eval_lt(a,b));  return true; }
    case OpCode::OP_GT:  { QValue b = pop(); QValue a = pop(); push(logic_.eval_gt(a,b));  return true; }
    case OpCode::OP_LEQ: { QValue b = pop(); QValue a = pop(); push(logic_.eval_leq(a,b)); return true; }
    case OpCode::OP_GEQ: { QValue b = pop(); QValue a = pop(); push(logic_.eval_geq(a,b)); return true; }
    
    // ---- Logical ----
    case OpCode::OP_AND: { QValue b = pop(); QValue a = pop(); push(logic_.eval_and(a,b)); return true; }
    case OpCode::OP_OR:  { QValue b = pop(); QValue a = pop(); push(logic_.eval_or(a,b));  return true; }
    case OpCode::OP_NOT: { QValue a = pop(); push(logic_.eval_not(a)); return true; }
    
    // ---- Bitwise ----
    case OpCode::OP_BIT_AND:{ QValue b=pop(); QValue a=pop(); push(logic_.eval_bit_and(a,b)); return true; }
    case OpCode::OP_BIT_OR: { QValue b=pop(); QValue a=pop(); push(logic_.eval_bit_or(a,b));  return true; }
    case OpCode::OP_BIT_XOR:{ QValue b=pop(); QValue a=pop(); push(logic_.eval_bit_xor(a,b)); return true; }
    case OpCode::OP_BIT_NOT:{ QValue a=pop(); push(logic_.eval_bit_not(a)); return true; }
    case OpCode::OP_LSHIFT: { QValue b=pop(); QValue a=pop(); push(logic_.eval_lshift(a,b)); return true; }
    case OpCode::OP_RSHIFT: { QValue b=pop(); QValue a=pop(); push(logic_.eval_rshift(a,b)); return true; }
    
    // ---- Jump ----
    case OpCode::OP_JUMP:
        ip_ = instr.arg0;
        return true;
    case OpCode::OP_JUMP_IF: {
        QValue cond = pop();
        if (cond.is_truthy()) ip_ = instr.arg0;
        return true;
    }
    case OpCode::OP_JUMP_IF_NOT: {
        QValue cond = pop();
        if (!cond.is_truthy()) ip_ = instr.arg0;
        return true;
    }
    // Stack balance marker — emitted by codegen around if/else bodies
    // arg0 = expected stack depth after this block
    // We use it to trim surplus values left by expression-statements inside blocks
    case OpCode::OP_YIELD: {
        // Repurpose YIELD as a stack-drain marker: pop down to saved sp (stored in arg0)
        u32 target_sp = instr.arg0;
        while (sp_ > target_sp) pop();
        return true;
    }
    
    // ---- Loop ----
    case OpCode::OP_LOOP_BEGIN: {
        loop_bounds_.push({ip_, instr.arg0});
        return true;
    }
    case OpCode::OP_LOOP_END:
        if (!loop_bounds_.empty()) loop_bounds_.pop();
        return true;
    case OpCode::OP_BREAK:
        if (!loop_bounds_.empty()) {
            ip_ = loop_bounds_.top().end_ip;
            loop_bounds_.pop();
        }
        return true;
    case OpCode::OP_CONTINUE:
        if (!loop_bounds_.empty()) {
            ip_ = loop_bounds_.top().start_ip;
        }
        return true;
    
    // ---- Function definition ----
    case OpCode::OP_FUNC_DEF: {
        // Register function pointer in globals — OP_JUMP before us already
        // skips the body during normal forward execution.
        // arg0 = first instruction of body (func_start)
        std::string name = instr.operand.str_val;
        QValue fv;
        fv.kind    = QValueKind::QVK_FUNCTION;
        fv.int_val = (i64)instr.arg0;  // instruction offset of body
        globals_[name] = fv;
        // Do NOT jump — the OP_JUMP ahead of us already skipped the body.
        // ip_ is already pointing to the next instruction after OP_FUNC_DEF.
        return true;
    }
    
    // ---- Function call ----
    case OpCode::OP_FUNC_CALL:
    case OpCode::OP_CALL: {
        std::string name = instr.operand.str_val;
        u32 argc = instr.arg0;
        
        // Check native first
        auto nit = native_fns_.find(name);
        if (nit != native_fns_.end()) {
            std::vector<QValue> args;
            args.resize(argc);
            for (int i = (int)argc - 1; i >= 0; --i) args[i] = pop();
            QValue result = nit->second(std::move(args));
            push(result);
            return true;
        }
        
        // Find function in globals
        auto fit = globals_.find(name);
        if (fit == globals_.end() || fit->second.kind != QValueKind::QVK_FUNCTION) {
            // Check module function table
            if (mod_) {
                auto mfit = mod_->functions.find(name);
                if (mfit != mod_->functions.end()) {
                    // Setup call frame
                    CallFrame frame;
                    frame.return_ip = ip_;
                    frame.func_name = name;
                    frame.base_stack_ptr = sp_ - argc;
                    
                    // Collect args
                    std::vector<QValue> args(argc);
                    for (int i = (int)argc - 1; i >= 0; --i) args[i] = pop();
                    
                    frames_.push_back(frame);
                    // Push args as locals
                    auto& f = frames_.back();
                    for (usize i = 0; i < args.size(); ++i) {
                        std::string pname = "arg" + std::to_string(i);
                        f.locals[pname] = (u32)f.local_values.size();
                        f.local_values.push_back(std::move(args[i]));
                    }
                    
                    ip_ = mfit->second;
                    return true;
                }
            }
            set_error(QErrorKind::QE_UNDEFINED, "Undefined function: " + name);
            push(QValue::none_val());
            return true;
        }
        
        // v1.3: Check if function is from a .qh module (str_val = "path.qh::funcname")
        // We call it inline in the same runner by temporarily switching mod_ context.
        const std::string& fn_ref = fit->second.str_val;
        auto sep = fn_ref.rfind("::");
        if (sep != std::string::npos) {
            std::string qh_path = fn_ref.substr(0, sep);
            auto qhit = qh_modules_.find(qh_path);
            if (qhit != qh_modules_.end()) {
                BytecodeModule& hdr_mod = qhit->second;
                auto fn_mfit = hdr_mod.functions.find(name);
                if (fn_mfit != hdr_mod.functions.end()) {
                    // Collect args from current module's stack
                    std::vector<QValue> args(argc);
                    for (int i = (int)argc - 1; i >= 0; --i) args[i] = pop();

                    // Switch to .qh module context temporarily
                    const BytecodeModule* saved_mod = mod_;
                    u32 saved_ip = ip_;

                    // Push call frame so OP_RETURN restores our context
                    CallFrame frame;
                    frame.return_ip = ip_;
                    frame.func_name = name;
                    frame.base_stack_ptr = sp_;
                    frames_.push_back(frame);
                    auto& f = frames_.back();
                    for (usize i = 0; i < args.size(); ++i) {
                        std::string pname = "arg" + std::to_string(i);
                        f.locals[pname] = (u32)f.local_values.size();
                        f.local_values.push_back(std::move(args[i]));
                    }

                    // Execute the .qh function inline to completion.
                    // Mirror the main run loop: pre-advance ip_ BEFORE execute_one
                    // so that jump/return instructions can override ip_ without
                    // a double-advance bug.
                    mod_ = &hdr_mod;
                    ip_  = fn_mfit->second;
                    u32 frame_depth = (u32)frames_.size();
                    bool ok = true;
                    while (ok && frames_.size() >= frame_depth &&
                           ip_ < (u32)hdr_mod.code.size()) {
                        const Instruction& hi = hdr_mod.code[ip_];
                        ip_++;                    // pre-advance (same as main loop)
                        ok = execute_one(hi);     // jumps/returns override ip_
                        if (error_flag_) break;
                    }

                    // Restore main module context.
                    // ip_ was set by OP_RETURN to saved_ip (the pre-advanced
                    // ip from the main loop), so the main loop continues correctly.
                    mod_ = saved_mod;
                    return true;
                }
            }
        }

        u32 func_ip = (u32)fit->second.int_val;
        CallFrame frame;
        frame.return_ip = ip_;
        frame.func_name = name;
        frame.base_stack_ptr = sp_ - argc;
        
        std::vector<QValue> args(argc);
        for (int i = (int)argc - 1; i >= 0; --i) args[i] = pop();
        
        frames_.push_back(frame);
        auto& f = frames_.back();
        for (usize i = 0; i < args.size(); ++i) {
            std::string pname = "arg" + std::to_string(i);
            f.locals[pname] = (u32)f.local_values.size();
            f.local_values.push_back(std::move(args[i]));
        }
        
        ip_ = func_ip;
        return true;
    }
    
    case OpCode::OP_RETURN:
    case OpCode::OP_FUNC_RET: {
        QValue ret_val = (sp_ > 0) ? pop() : QValue::none_val();
        if (!frames_.empty()) {
            bool was_ctor = frames_.back().is_ctor;
            u32 ret_ip    = frames_.back().return_ip;
            frames_.pop_back();
            ip_ = ret_ip;
            // If constructor returned, push the new object instead of none
            if (was_ctor && pending_new_obj_.kind == QValueKind::QVK_OBJECT) {
                push(pending_new_obj_);
                pending_new_obj_ = QValue::none_val();
                return true;
            }
        }
        push(ret_val);
        return true;
    }
    
    // ---- I/O ----
    case OpCode::OP_PRINT: {
        u32 argc = instr.arg0;
        std::vector<QValue> vals(argc);
        for (int i = (int)argc - 1; i >= 0; --i) vals[i] = pop();
        for (usize i = 0; i < vals.size(); ++i) {
            if (i) printf(" ");
            printf("%s", vals[i].to_string().c_str());
        }
        printf("\n");
        return true;
    }
    case OpCode::OP_INPUT: {
        std::string prompt = instr.operand.str_val;
        if (!prompt.empty()) printf("%s", prompt.c_str());
        std::string line;
        std::getline(std::cin, line);
        push(QValue::from_str(line));
        return true;
    }
    
    // ---- SPLIT ----
    case OpCode::OP_SPLIT: {
        // arg0: number of args (1 = str only, 2 = str + delimiter)
        u32 nargs = instr.arg0 > 0 ? instr.arg0 : 1;
        std::string delim = ",";
        if (nargs >= 2) {
            QValue dv = pop();
            delim = dv.to_string();
        }
        QValue val = pop();
        std::string s = val.to_string();
        QValue arr;
        arr.kind = QValueKind::QVK_ARRAY;
        if (delim.empty()) {
            // Split into individual characters
            for (char c : s) arr.array_val.push_back(QValue::from_str(std::string(1, c)));
        } else {
            usize start = 0, end;
            while ((end = s.find(delim, start)) != std::string::npos) {
                arr.array_val.push_back(QValue::from_str(s.substr(start, end - start)));
                start = end + delim.size();
            }
            arr.array_val.push_back(QValue::from_str(s.substr(start)));
        }
        push(arr);
        return true;
    }
    
    // ---- POINT ----
    case OpCode::OP_POINT: {
        // point varname = index -> prints element at index, rest to stack
        std::string varname = instr.operand.str_val;
        QValue idx = pop();
        QValue* ptr = resolve_var(varname);
        if (!ptr) { push(QValue::none_val()); return true; }
        if (ptr->kind == QValueKind::QVK_ARRAY) {
            i64 i = (idx.kind == QValueKind::QVK_INT) ? idx.int_val : 0;
            if (i >= 0 && i < (i64)ptr->array_val.size()) {
                printf("%s\n", ptr->array_val[i].to_string().c_str());
                // Push remaining
                QValue rest;
                rest.kind = QValueKind::QVK_ARRAY;
                for (usize j = i + 1; j < ptr->array_val.size(); ++j)
                    rest.array_val.push_back(ptr->array_val[j]);
                push(rest);
            } else {
                push(QValue::none_val());
            }
        } else {
            push(*ptr);
        }
        return true;
    }
    
    // ---- SAVE ----
    case OpCode::OP_SAVE: {
        std::string dest = instr.operand.str_val;
        QValue src = pop();
        globals_[dest] = src;
        return true;
    }
    
    // ---- MOV ----
    case OpCode::OP_MOV: {
        std::string dst = instr.operand.str_val;
        QValue src = pop();
        set_var(dst, src);
        return true;
    }
    
    // ---- UTIL (math expression) ----
    case OpCode::OP_UTIL_MATH:
    case OpCode::OP_UTIL_EVAL: {
        std::string expr = instr.operand.str_val;
        QValue result = logic_.eval_expression(expr);
        push(result);
        // Also print result for util::expr syntax
        printf("%s\n", result.to_string().c_str());
        return true;
    }
    
    // ---- GPU RENDER ----
    case OpCode::OP_GPU_RENDER: {
        std::string shader = instr.operand.str_val;
        fprintf(stderr, "[Quartz GPU] GPUrender:: %s\n", shader.c_str());
        return true;
    }
    
    // ---- ARRAY ops ----
    case OpCode::OP_ARRAY_CREATE: {
        u32 n = instr.arg0;
        QValue arr;
        arr.kind = QValueKind::QVK_ARRAY;
        arr.array_val.resize(n);
        for (int i = (int)n - 1; i >= 0; --i) arr.array_val[i] = pop();
        push(arr);
        return true;
    }
    case OpCode::OP_ARRAY_PUSH: {
        QValue item = pop();
        if (sp_ > 0 && stack_[sp_-1].kind == QValueKind::QVK_ARRAY)
            stack_[sp_-1].array_val.push_back(std::move(item));
        return true;
    }
    case OpCode::OP_ARRAY_POP: {
        if (sp_ > 0 && stack_[sp_-1].kind == QValueKind::QVK_ARRAY && !stack_[sp_-1].array_val.empty()) {
            QValue last = stack_[sp_-1].array_val.back();
            stack_[sp_-1].array_val.pop_back();
            push(last);
        } else {
            push(QValue::none_val());
        }
        return true;
    }
    case OpCode::OP_ARRAY_GET: {
        QValue idx = pop();
        QValue arr = pop();
        if (arr.kind == QValueKind::QVK_ARRAY) {
            i64 i = idx.int_val;
            if (i >= 0 && i < (i64)arr.array_val.size())
                push(arr.array_val[i]);
            else
                push(QValue::none_val());
        } else {
            push(QValue::none_val());
        }
        return true;
    }
    case OpCode::OP_ARRAY_SET: {
        // Stack layout: [array, idx, val] — TOS = val, TOS-1 = idx, TOS-2 = array
        QValue val = pop();
        QValue idx = pop();
        // TOS is now the array
        if (sp_ > 0 && stack_[sp_-1].kind == QValueKind::QVK_ARRAY) {
            i64 i = idx.kind == QValueKind::QVK_INT ? idx.int_val : (i64)idx.float_val;
            // Extend array if needed
            while (i >= (i64)stack_[sp_-1].array_val.size())
                stack_[sp_-1].array_val.push_back(QValue::none_val());
            if (i >= 0)
                stack_[sp_-1].array_val[i] = std::move(val);
        }
        // Leave the modified array on stack for VAR_STORE to consume
        return true;
    }
    case OpCode::OP_ARRAY_LEN: {
        QValue arr = pop();
        if (arr.kind == QValueKind::QVK_ARRAY)
            push(QValue::from_int((i64)arr.array_val.size()));
        else if (arr.kind == QValueKind::QVK_STRING)
            push(QValue::from_int((i64)arr.str_val.size()));
        else
            push(QValue::from_int(0));
        return true;
    }
    
    // ---- MAP ops ----
    case OpCode::OP_MAP_CREATE:
        push(QValue::none_val());  // placeholder
        return true;
    case OpCode::OP_MAP_GET:
    case OpCode::OP_MAP_SET:
        return true;
    
    // ---- File ops ----
    case OpCode::OP_FILE_READ: {
        std::string path = pop().to_string();
        std::ifstream f(path);
        if (!f.is_open()) { push(QValue::none_val()); return true; }
        std::string content((std::istreambuf_iterator<char>(f)), {});
        push(QValue::from_str(content));
        return true;
    }
    case OpCode::OP_FILE_WRITE: {
        QValue content = pop();
        std::string path = pop().to_string();
        std::ofstream f(path);
        if (f.is_open()) f << content.to_string();
        push(QValue::from_bool(f.good()));
        return true;
    }
    case OpCode::OP_FILE_EXISTS: {
        std::string path = pop().to_string();
        struct ::stat st;
        push(QValue::from_bool(::stat(path.c_str(), &st) == 0));
        return true;
    }
    
    // ---- String ops ----
    case OpCode::OP_STR_LEN: {
        QValue s = pop();
        push(QValue::from_int((i64)s.str_val.size()));
        return true;
    }
    case OpCode::OP_STR_UPPER: {
        QValue s = pop();
        std::string up = s.str_val;
        for (char& c : up) c = (char)toupper(c);
        push(QValue::from_str(up));
        return true;
    }
    case OpCode::OP_STR_LOWER: {
        QValue s = pop();
        std::string lo = s.str_val;
        for (char& c : lo) c = (char)tolower(c);
        push(QValue::from_str(lo));
        return true;
    }
    case OpCode::OP_STR_TRIM: {
        QValue s = pop();
        std::string t = s.str_val;
        auto beg = t.find_first_not_of(" \t\n\r");
        auto end = t.find_last_not_of(" \t\n\r");
        push(QValue::from_str(beg == std::string::npos ? "" : t.substr(beg, end - beg + 1)));
        return true;
    }
    case OpCode::OP_STR_CONCAT: {
        QValue b = pop(); QValue a = pop();
        push(QValue::from_str(a.to_string() + b.to_string()));
        return true;
    }
    case OpCode::OP_STR_SLICE: {
        QValue end_v = pop();
        QValue beg_v = pop();
        QValue s     = pop();
        usize  beg   = (usize)beg_v.int_val;
        usize  len   = (usize)end_v.int_val;
        if (beg < s.str_val.size())
            push(QValue::from_str(s.str_val.substr(beg, len)));
        else
            push(QValue::from_str(""));
        return true;
    }
    case OpCode::OP_STR_FIND: {
        QValue needle = pop();
        QValue haystack = pop();
        usize pos = haystack.str_val.find(needle.str_val);
        push(pos == std::string::npos ? QValue::from_int(-1) : QValue::from_int((i64)pos));
        return true;
    }
    case OpCode::OP_STR_FORMAT: {
        // Simple format: replace {} placeholders
        u32 argc = instr.arg0;
        std::vector<QValue> args(argc);
        for (int i = (int)argc-1; i >= 0; --i) args[i] = pop();
        QValue fmt_v = pop();
        std::string fmt = fmt_v.str_val;
        std::string result;
        usize ai = 0;
        for (usize i = 0; i < fmt.size(); ++i) {
            if (fmt[i] == '{' && i+1 < fmt.size() && fmt[i+1] == '}') {
                if (ai < args.size()) result += args[ai++].to_string();
                i++;
            } else {
                result += fmt[i];
            }
        }
        push(QValue::from_str(result));
        return true;
    }
    
    // ---- CPU ops ----
    case OpCode::OP_CPU_FENCE:
        HardwareDirector::instance().cpu_fence();
        return true;
    case OpCode::OP_CPU_PAUSE:
        HardwareDirector::instance().cpu_pause();
        return true;
    case OpCode::OP_CPU_RDTSC:
        push(QValue::from_int((i64)HardwareDirector::instance().cpu_rdtsc()));
        return true;
    
    // ---- Memory ops ----
    case OpCode::OP_MEM_ALLOC: {
        usize sz = (usize)pop().int_val;
        void* p = mem_.alloc(sz);
        QValue v;
        v.kind    = QValueKind::QVK_POINTER;
        v.ptr_val = p;
        push(v);
        return true;
    }
    case OpCode::OP_MEM_FREE: {
        QValue v = pop();
        usize sz = (usize)pop().int_val;
        if (v.kind == QValueKind::QVK_POINTER) mem_.free_mem(v.ptr_val, sz);
        return true;
    }
    case OpCode::OP_MEM_ZERO: {
        usize sz = (usize)pop().int_val;
        QValue v = pop();
        if (v.kind == QValueKind::QVK_POINTER && v.ptr_val)
            memset(v.ptr_val, 0, sz);
        return true;
    }
    case OpCode::OP_MEM_COPY: {
        usize sz  = (usize)pop().int_val;
        QValue dst = pop();
        QValue src = pop();
        if (src.kind == QValueKind::QVK_POINTER && dst.kind == QValueKind::QVK_POINTER)
            memcpy(dst.ptr_val, src.ptr_val, sz);
        return true;
    }
    
    // ---- HW ops ----
    case OpCode::OP_HW_READ: {
        u64 addr = (u64)pop().int_val;
        // Guard: only allow safe userspace addresses (>= 4096 and mapped via mmap)
        if (addr < 4096) {
            fprintf(stderr, "[Quartz HW] hw_read: address 0x%llx skipped (not mapped)\n",
                    (unsigned long long)addr);
            push(QValue::from_int(0));
            return true;
        }
        volatile u64* p = reinterpret_cast<volatile u64*>(addr);
        push(QValue::from_int((i64)HardwareDirector::instance().read64(p)));
        return true;
    }
    case OpCode::OP_HW_WRITE: {
        u64 val  = (u64)pop().int_val;
        u64 addr = (u64)pop().int_val;
        if (addr < 4096) {
            fprintf(stderr, "[Quartz HW] hw_write: address 0x%llx skipped (not mapped)\n",
                    (unsigned long long)addr);
            return true;
        }
        volatile u64* p = reinterpret_cast<volatile u64*>(addr);
        HardwareDirector::instance().write64(p, val);
        return true;
    }
    
    // ---- ML op ----
    case OpCode::OP_ML_FORWARD: {
        // Forward pass: pop model name and input array
        std::string model_name = instr.operand.str_val;
        QValue inp = pop();
        // Build input vector
        std::vector<f64> input_vec;
        if (inp.kind == QValueKind::QVK_ARRAY) {
            for (auto& v : inp.array_val) {
                f64 x = (v.kind == QValueKind::QVK_INT) ? (f64)v.int_val : v.float_val;
                input_vec.push_back(x);
            }
        }
        // Find model in globals
        // For now, push dummy output
        push(QValue::from_str("[ML prediction output]"));
        return true;
    }
    
    // ---- Import / Using ----
    case OpCode::OP_IMPORT:
    case OpCode::OP_USING: {
        std::string path = instr.operand.str_val;
        // v1.2 FIX: If this is a cpp_include, resolve its header functions
        // Check if path looks like a C++ header (no extension or no .qua)
        bool is_cpp_header = (path.find('.') == std::string::npos) ||
                             (path.rfind(".h",std::string::npos) != std::string::npos) ||
                             (path.rfind(".hpp",std::string::npos) != std::string::npos);
        if (is_cpp_header) {
            // Strip path components, get header base name
            std::string hdr = path;
            auto slash = hdr.rfind('/');
            if (slash != std::string::npos) hdr = hdr.substr(slash+1);
            auto dot = hdr.rfind('.');
            if (dot != std::string::npos) hdr = hdr.substr(0, dot);

            // v1.3.1: Register header so inline_cpp_block GCC preamble includes it
            // Key: __cpp_header_inc_N = header name (e.g. "cmath", "algorithm")
            static std::atomic<u32> hdr_counter{0};
            globals_["__cpp_header_inc" + std::to_string(++hdr_counter)] = QValue::from_str(hdr);

            // Call the resolver for native function registration
            auto resolver = native_fns_.find("__cpp_include_resolve__");
            if (resolver != native_fns_.end()) {
                std::vector<QValue> args = { QValue::from_str(hdr) };
                resolver->second(args);
            }
        } else {
            fprintf(stderr, "[Quartz] Import: %s\n", path.c_str());
        }
        return true;
    }
    
    // ---- v1.3: Quartz Header include (.qh) ----
    case OpCode::OP_QH_INCLUDE: {
        std::string hdr_path = instr.operand.str_val;
        // If no directory specified, resolve relative to current working dir
        // Validate extension: must end in .qh
        if (hdr_path.size() < 3 || hdr_path.substr(hdr_path.size() - 3) != ".qh") {
            fprintf(stderr, "[Quartz] include: file must end in .qh (got '%s')\n", hdr_path.c_str());
            return true;  // non-fatal, skip
        }
        // Read the header file
        std::ifstream hdr_file(hdr_path);
        if (!hdr_file.is_open()) {
            fprintf(stderr, "[Quartz] include: cannot open '%s'\n", hdr_path.c_str());
            return true;  // non-fatal
        }
        std::string src((std::istreambuf_iterator<char>(hdr_file)), {});
        hdr_file.close();

        // Compile the .qh source into a temporary BytecodeModule
        Lexer   hdr_lex(src, hdr_path.c_str());
        auto    hdr_toks = hdr_lex.tokenize();
        if (hdr_lex.has_errors()) {
            for (auto& e : hdr_lex.errors())
                fprintf(stderr, "[Quartz/.qh] %s\n", e.format().c_str());
            return true;
        }
        Parser hdr_parser(std::move(hdr_toks));
        auto   hdr_ast = hdr_parser.parse_header();  // v1.3: .qh mode — no int main(): required
        if (hdr_parser.has_errors()) {
            for (auto& e : hdr_parser.errors())
                fprintf(stderr, "[Quartz/.qh] %s\n", e.format().c_str());
            return true;
        }
        CodeGen hdr_cg;
        auto hdr_result = hdr_cg.generate(hdr_ast.get(), hdr_path);
        if (!hdr_result) {
            fprintf(stderr, "[Quartz/.qh] %s\n", hdr_result.error.format().c_str());
            return true;
        }

        // Merge the .qh function table into our current module's globals
        // Functions in .qh are appended to our instruction stream on first call
        // We merge the function offsets (adjusted by current code size) into globals_
        // as QValue::QVK_FUNCTION entries so func_call can find them.
        const BytecodeModule& hdr_mod = *hdr_result;
        // Store the compiled header module so we can call its functions
        // We store it indexed by header path to avoid re-compiling on second include
        qh_modules_[hdr_path] = std::move(*hdr_result);
        BytecodeModule& stored = qh_modules_[hdr_path];

        // Register each function from the header as a callable global
        for (auto& [fn_name, fn_ip] : stored.functions) {
            QValue fn_ref;
            fn_ref.kind    = QValueKind::QVK_FUNCTION;
            fn_ref.str_val = hdr_path + "::" + fn_name;
            fn_ref.int_val = (i64)fn_ip;
            globals_[fn_name] = fn_ref;
        }
        return true;
    }

    // ============================================================
    //  v1.3.1 — QUARTZ API (10 networking/backend opcodes)
    // ============================================================

    // ---- HTTP GET via curl subprocess ----
    case OpCode::OP_API_GET: {
        u32 argc = instr.arg0;
        // Pop args: url [, headers_json]
        std::string hdrs_str;
        if (argc >= 2) hdrs_str = pop().to_string();
        std::string url = (argc >= 1) ? pop().to_string() : "";

        if (url.empty()) { push(QValue::from_str("[api_get] Error: empty URL")); return true; }

        // Build curl command
        std::string cmd = "curl -s -S --max-time 10 -L";
        // If headers provided, parse key:value pairs
        if (!hdrs_str.empty() && hdrs_str != "none") {
            // expect "Key: Value;Key2: Value2"
            std::istringstream hs(hdrs_str);
            std::string h;
            while (std::getline(hs, h, ';')) {
                if (!h.empty()) cmd += " -H '" + h + "'";
            }
        }
        cmd += " '" + url + "' 2>&1";

        FILE* pipe = popen(cmd.c_str(), "r");
        std::string result;
        if (pipe) {
            char buf[4096];
            while (fgets(buf, sizeof(buf), pipe)) result += buf;
            int rc = pclose(pipe);
            if (rc != 0 && result.empty()) result = "[api_get] Error: request failed (code " + std::to_string(rc) + ")";
        } else {
            result = "[api_get] Error: cannot execute curl";
        }
        push(QValue::from_str(result));
        return true;
    }

    // ---- HTTP POST via curl subprocess ----
    case OpCode::OP_API_POST: {
        u32 argc = instr.arg0;
        std::string hdrs_str;
        if (argc >= 3) hdrs_str = pop().to_string();
        std::string body = (argc >= 2) ? pop().to_string() : "";
        std::string url  = (argc >= 1) ? pop().to_string() : "";

        if (url.empty()) { push(QValue::from_str("[api_post] Error: empty URL")); return true; }

        std::string cmd = "curl -s -S --max-time 10 -X POST";
        if (!hdrs_str.empty() && hdrs_str != "none") {
            std::istringstream hs(hdrs_str);
            std::string h;
            while (std::getline(hs, h, ';')) {
                if (!h.empty()) cmd += " -H '" + h + "'";
            }
        }
        // Escape single quotes in body
        std::string safe_body = body;
        size_t p = 0;
        while ((p = safe_body.find('\'', p)) != std::string::npos) {
            safe_body.replace(p, 1, "'\\''");
            p += 4;
        }
        cmd += " -H 'Content-Type: application/json'";
        cmd += " -d '" + safe_body + "'";
        cmd += " '" + url + "' 2>&1";

        FILE* pipe = popen(cmd.c_str(), "r");
        std::string result;
        if (pipe) {
            char buf[4096];
            while (fgets(buf, sizeof(buf), pipe)) result += buf;
            int rc = pclose(pipe);
            if (rc != 0 && result.empty()) result = "[api_post] Error: request failed (code " + std::to_string(rc) + ")";
        } else {
            result = "[api_post] Error: cannot execute curl";
        }
        push(QValue::from_str(result));
        return true;
    }

    // ---- HTTP PUT via curl subprocess ----
    case OpCode::OP_API_PUT: {
        u32 argc = instr.arg0;
        std::string hdrs_str;
        if (argc >= 3) hdrs_str = pop().to_string();
        std::string body = (argc >= 2) ? pop().to_string() : "";
        std::string url  = (argc >= 1) ? pop().to_string() : "";

        if (url.empty()) { push(QValue::from_str("[api_put] Error: empty URL")); return true; }

        std::string cmd = "curl -s -S --max-time 10 -X PUT";
        if (!hdrs_str.empty() && hdrs_str != "none") {
            std::istringstream hs(hdrs_str);
            std::string h;
            while (std::getline(hs, h, ';')) {
                if (!h.empty()) cmd += " -H '" + h + "'";
            }
        }
        std::string safe_body = body;
        size_t p = 0;
        while ((p = safe_body.find('\'', p)) != std::string::npos) {
            safe_body.replace(p, 1, "'\\''"); p += 4;
        }
        cmd += " -H 'Content-Type: application/json' -d '" + safe_body + "' '" + url + "' 2>&1";

        FILE* pipe = popen(cmd.c_str(), "r");
        std::string result;
        if (pipe) {
            char buf[4096];
            while (fgets(buf, sizeof(buf), pipe)) result += buf;
            pclose(pipe);
        } else {
            result = "[api_put] Error: cannot execute curl";
        }
        push(QValue::from_str(result));
        return true;
    }

    // ---- HTTP DELETE via curl subprocess ----
    case OpCode::OP_API_DELETE: {
        u32 argc = instr.arg0;
        std::string hdrs_str;
        if (argc >= 2) hdrs_str = pop().to_string();
        std::string url = (argc >= 1) ? pop().to_string() : "";

        if (url.empty()) { push(QValue::from_str("[api_delete] Error: empty URL")); return true; }

        std::string cmd = "curl -s -S --max-time 10 -X DELETE";
        if (!hdrs_str.empty() && hdrs_str != "none") {
            std::istringstream hs(hdrs_str);
            std::string h;
            while (std::getline(hs, h, ';')) {
                if (!h.empty()) cmd += " -H '" + h + "'";
            }
        }
        cmd += " '" + url + "' 2>&1";

        FILE* pipe = popen(cmd.c_str(), "r");
        std::string result;
        if (pipe) {
            char buf[4096];
            while (fgets(buf, sizeof(buf), pipe)) result += buf;
            pclose(pipe);
        } else {
            result = "[api_delete] Error: cannot execute curl";
        }
        push(QValue::from_str(result));
        return true;
    }

    // ---- api_route(method, path, handler_name) ----
    // Registers a route in the global route table for api_serve.
    case OpCode::OP_API_ROUTE: {
        // argc=3: handler_name, path, method (popped in reverse)
        std::string handler = pop().to_string();
        std::string path    = pop().to_string();
        std::string method  = pop().to_string();

        // Store in globals: __route__METHOD__path → handler_name
        std::string key = "__route__" + method + "__" + path;
        globals_[key] = QValue::from_str(handler);

        // Also keep a list of registered routes for api_serve
        std::string routes_key = "__routes__";
        auto& rv = globals_[routes_key];
        if (rv.kind != QValueKind::QVK_ARRAY) {
            rv.kind = QValueKind::QVK_ARRAY;
            rv.array_val.clear();
        }
        rv.array_val.push_back(QValue::from_str(method + " " + path + " → " + handler));

        printf("[api_route] Registered: %s %s → %s\n", method.c_str(), path.c_str(), handler.c_str());
        push(QValue::from_str("OK"));
        return true;
    }

    // ---- api_serve(port) ----
    // Starts a simple HTTP server on the given port.
    // Handles incoming connections and dispatches to registered routes.
    case OpCode::OP_API_SERVE: {
        i64 port_val = 8080;
        if (instr.arg0 >= 1) {
            QValue pv = pop();
            port_val = (pv.kind == QValueKind::QVK_INT) ? pv.int_val : (i64)pv.float_val;
        }
        int port = (int)port_val;

        // Print registered routes
        auto& rv = globals_["__routes__"];
        printf("[api_serve] Quartz HTTP Server starting on port %d\n", port);
        if (rv.kind == QValueKind::QVK_ARRAY) {
            for (auto& r : rv.array_val) printf("  Route: %s\n", r.to_string().c_str());
        } else {
            printf("  (no routes registered)\n");
        }

        // Create TCP socket
        int server_fd = socket(AF_INET, SOCK_STREAM, 0);
        if (server_fd < 0) {
            fprintf(stderr, "[api_serve] Error: cannot create socket\n");
            push(QValue::from_str("Error: socket"));
            return true;
        }

        int opt = 1;
        setsockopt(server_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));

        struct sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_addr.s_addr = INADDR_ANY;
        addr.sin_port = htons((u16)port);

        if (bind(server_fd, (struct sockaddr*)&addr, sizeof(addr)) < 0) {
            fprintf(stderr, "[api_serve] Error: bind failed on port %d\n", port);
            close(server_fd);
            push(QValue::from_str("Error: bind"));
            return true;
        }

        listen(server_fd, 10);
        printf("[api_serve] Server listening. Press Ctrl+C to stop.\n");

        // Simple blocking accept loop
        while (true) {
            struct sockaddr_in client_addr{};
            socklen_t client_len = sizeof(client_addr);
            int client_fd = accept(server_fd, (struct sockaddr*)&client_addr, &client_len);
            if (client_fd < 0) continue;

            // Read HTTP request (up to 8KB)
            char req_buf[8192] = {};
            ssize_t n = recv(client_fd, req_buf, sizeof(req_buf)-1, 0);
            if (n <= 0) { close(client_fd); continue; }

            // Parse method and path from first line
            std::string req(req_buf, n);
            std::string method, path;
            {
                size_t sp1 = req.find(' ');
                size_t sp2 = (sp1 != std::string::npos) ? req.find(' ', sp1+1) : std::string::npos;
                if (sp1 != std::string::npos && sp2 != std::string::npos) {
                    method = req.substr(0, sp1);
                    path   = req.substr(sp1+1, sp2-sp1-1);
                    // Strip query string
                    size_t q = path.find('?');
                    if (q != std::string::npos) path = path.substr(0, q);
                }
            }

            // Find route handler
            std::string route_key = "__route__" + method + "__" + path;
            auto rit = globals_.find(route_key);

            std::string resp_body;
            int resp_code = 200;

            if (rit != globals_.end()) {
                // Handler registered — call the Quartz function
                std::string handler_name = rit->second.to_string();
                // Store request info in globals for handler to access
                globals_["__request_method__"] = QValue::from_str(method);
                globals_["__request_path__"]   = QValue::from_str(path);
                globals_["__request_body__"]   = QValue::from_str(req);

                auto fit = globals_.find(handler_name);
                if (fit != globals_.end() && fit->second.kind == QValueKind::QVK_FUNCTION) {
                    u32 fn_ip = (u32)fit->second.int_val;
                    CallFrame frame;
                    frame.return_ip = ip_;
                    frame.func_name = handler_name;
                    frame.base_stack_ptr = sp_;
                    frames_.push_back(frame);
                    u32 saved_ip = ip_;
                    const BytecodeModule* saved_mod = mod_;
                    u32 frame_depth = (u32)frames_.size();
                    ip_ = fn_ip;
                    while (frames_.size() >= frame_depth && ip_ < (u32)mod_->code.size()) {
                        const Instruction& hi = mod_->code[ip_];
                        ip_++;
                        if (!execute_one(hi)) break;
                        if (error_flag_) break;
                    }
                    mod_ = saved_mod;
                    // Get response from globals if api_response was called
                    auto rsp = globals_.find("__api_response__");
                    if (rsp != globals_.end()) resp_body = rsp->second.to_string();
                    else resp_body = "OK";
                    auto rsc = globals_.find("__api_response_code__");
                    if (rsc != globals_.end()) resp_code = (int)rsc->second.int_val;
                } else {
                    resp_body = "Handler not found: " + handler_name;
                    resp_code = 500;
                }
            } else {
                resp_body = "{\"error\": \"404 Not Found\", \"path\": \"" + path + "\"}";
                resp_code = 404;
            }

            // Send HTTP response
            std::string http_resp =
                "HTTP/1.1 " + std::to_string(resp_code) + " OK\r\n"
                "Content-Type: application/json\r\n"
                "Content-Length: " + std::to_string(resp_body.size()) + "\r\n"
                "Connection: close\r\n"
                "\r\n" + resp_body;
            send(client_fd, http_resp.c_str(), http_resp.size(), 0);
            close(client_fd);
        }

        close(server_fd);
        push(QValue::none_val());
        return true;
    }

    // ---- api_json(data) ----
    // Serializes QValue to JSON string, or parses JSON string to QValue.
    case OpCode::OP_API_JSON: {
        QValue v = pop();
        std::string result;

        if (v.kind == QValueKind::QVK_STRING) {
            // If input is a string, treat as JSON parse request
            // For now: return as-is (full JSON parser would be a separate module)
            // Parse simple JSON: {"key": "value"} → store in globals as __json_key__
            const std::string& s = v.str_val;
            result = s;  // passthrough; full parse available via inline_cpp
        } else if (v.kind == QValueKind::QVK_INT) {
            result = std::to_string(v.int_val);
        } else if (v.kind == QValueKind::QVK_FLOAT) {
            char buf[64]; snprintf(buf, sizeof(buf), "%g", v.float_val);
            result = buf;
        } else if (v.kind == QValueKind::QVK_BOOL) {
            result = v.bool_val ? "true" : "false";
        } else if (v.kind == QValueKind::QVK_ARRAY) {
            result = "[";
            for (size_t i = 0; i < v.array_val.size(); ++i) {
                if (i > 0) result += ",";
                auto& el = v.array_val[i];
                if (el.kind == QValueKind::QVK_STRING) result += "\"" + el.str_val + "\"";
                else result += el.to_string();
            }
            result += "]";
        } else if (v.kind == QValueKind::QVK_NONE) {
            result = "null";
        } else {
            result = "\"" + v.to_string() + "\"";
        }

        push(QValue::from_str(result));
        return true;
    }

    // ---- api_header(key, value) ----
    // Sets an HTTP header for the next outgoing request or current response.
    case OpCode::OP_API_HEADER: {
        std::string value = pop().to_string();
        std::string key   = pop().to_string();

        // Store in globals: __header__Key → value
        globals_["__header__" + key] = QValue::from_str(value);

        // Also append to pending headers list for use in api_get/api_post
        auto& hl = globals_["__pending_headers__"];
        if (hl.kind != QValueKind::QVK_STRING) hl = QValue::from_str("");
        if (!hl.str_val.empty()) hl.str_val += ";";
        hl.str_val += key + ": " + value;

        printf("[api_header] Set: %s: %s\n", key.c_str(), value.c_str());
        push(QValue::from_str("OK"));
        return true;
    }

    // ---- api_response(code, body) ----
    // Sends an HTTP response (used inside api_route handlers).
    case OpCode::OP_API_RESPONSE: {
        std::string body = pop().to_string();
        QValue      code = pop();
        int resp_code = (code.kind == QValueKind::QVK_INT) ? (int)code.int_val : 200;

        // Store for api_serve to pick up
        globals_["__api_response__"]      = QValue::from_str(body);
        globals_["__api_response_code__"] = QValue::from_int(resp_code);

        printf("[api_response] %d: %s\n", resp_code, body.substr(0, 80).c_str());
        push(QValue::from_str("OK"));
        return true;
    }

    // ---- api_middleware(handler_name) ----
    // Registers a middleware function that runs before every route handler.
    case OpCode::OP_API_MIDDLEWARE: {
        std::string handler = pop().to_string();

        // Store in middleware chain
        auto& mw = globals_["__middlewares__"];
        if (mw.kind != QValueKind::QVK_ARRAY) {
            mw.kind = QValueKind::QVK_ARRAY;
            mw.array_val.clear();
        }
        mw.array_val.push_back(QValue::from_str(handler));

        printf("[api_middleware] Registered: %s\n", handler.c_str());
        push(QValue::from_str("OK"));
        return true;
    }

    // ---- ASM block (passthrough in interpreter mode) ----
    case OpCode::OP_ASM_BLOCK:
        fprintf(stderr, "[Quartz] asm_block executed\n");
        return true;
    
    // ---- CPP call ----
    case OpCode::OP_CPP_CALL: {
        std::string fn = instr.operand.str_val;
        u32 argc = instr.arg0;

        // If arg count is 0 and name looks like a C++ header (no spaces, no parens),
        // this came from "cpp_include <header>" — register and suppress warning.
        if (argc == 0 && !fn.empty()) {
            bool looks_like_header = fn.find('(') == std::string::npos &&
                                     fn.find(' ') == std::string::npos;
            if (looks_like_header) {
                // Register header for inline_cpp_block GCC preamble
                static std::atomic<u32> h2{0};
                globals_["__cpp_header_inc" + std::to_string(++h2)] = QValue::from_str(fn);
                // Also try to register its native functions
                auto resolver = native_fns_.find("__cpp_include_resolve__");
                if (resolver != native_fns_.end()) {
                    std::vector<QValue> rargs = { QValue::from_str(fn) };
                    resolver->second(rargs);
                }
                push(QValue::none_val());
                return true;
            }
        }

        auto nit = native_fns_.find(fn);
        if (nit != native_fns_.end()) {
            std::vector<QValue> args(argc);
            for (int i = (int)argc-1; i >= 0; --i) args[i] = pop();
            push(nit->second(args));
        } else {
            // Pop args to keep stack clean
            for (u32 i = 0; i < argc; ++i) pop();
            fprintf(stderr, "[Quartz] cpp_call: '%s' not registered\n", fn.c_str());
            push(QValue::none_val());
        }
        return true;
    }
    


    // ============================================================
    //  v1.2 — Field get / set / method call (dot notation)
    // ============================================================
    case OpCode::OP_GET_FIELD: {
        QValue obj = pop();
        u32 name_idx = instr.arg0;
        std::string fname = (name_idx < (u32)mod_->identifiers.size())
                             ? mod_->identifiers[name_idx] : "";

        // If obj has no str_val, resolve from current frame's this_obj
        if ((obj.kind == QValueKind::QVK_NONE || obj.str_val.empty()) &&
            !frames_.empty() &&
            frames_.back().this_obj.kind != QValueKind::QVK_NONE) {
            obj = frames_.back().this_obj;
        }

        // Try instance field first (Hewan#1::nama)
        std::string key = obj.str_val + "::" + fname;
        auto oit = obj_fields_.find(key);
        if (oit != obj_fields_.end()) {
            push(oit->second);
            return true;
        }

        // Try class-level default (Hewan::nama)
        std::string cname = obj.str_val;
        auto hash = cname.rfind('#');
        if (hash != std::string::npos) cname = cname.substr(0, hash);
        auto cit2 = globals_.find("__class__" + obj.str_val);
        if (cit2 != globals_.end()) cname = cit2->second.str_val;

        std::string class_key = cname + "::" + fname;
        auto coit = obj_fields_.find(class_key);
        if (coit != obj_fields_.end()) {
            push(coit->second);
            return true;
        }

        // Not found
        push(QValue::none_val());
        return true;
    }
    case OpCode::OP_SET_FIELD: {
        QValue val = pop();
        QValue obj = pop();
        u32 name_idx = instr.arg0;
        std::string fname = (name_idx < (u32)mod_->identifiers.size())
                             ? mod_->identifiers[name_idx] : "";
        // Resolve 'this' from current frame
        if ((obj.kind == QValueKind::QVK_NONE || obj.str_val.empty()) &&
            !frames_.empty() && frames_.back().this_obj.kind != QValueKind::QVK_NONE) {
            obj = frames_.back().this_obj;
        }
        // Also check globals __this__
        if (obj.kind == QValueKind::QVK_NONE || obj.str_val.empty()) {
            auto tit = globals_.find("__this__");
            if (tit != globals_.end()) obj = tit->second;
        }
        std::string key = obj.str_val + "::" + fname;
        obj_fields_[key] = val;
        return true;
    }
    case OpCode::OP_METHOD_CALL: {
        // Stack (bottom-to-top): object, arg0_val, arg1_val, ...argN_val
        // arg0 = method name idx, arg1 = argc
        u32 name_idx = instr.arg0;
        u32 argc     = instr.arg1;
        std::string mname = (name_idx < (u32)mod_->identifiers.size())
                             ? mod_->identifiers[name_idx] : "";
        // Pop args (in reverse)
        std::vector<QValue> args(argc);
        for (int i = (int)argc - 1; i >= 0; --i) args[i] = pop();
        // Pop object
        QValue obj = pop();

        // Look up method in native fns (class methods registered as "ClassName::method")
        std::string qualified = obj.str_val + "::" + mname;
        auto mit = native_fns_.find(qualified);
        if (mit != native_fns_.end()) {
            push(mit->second(args));
            return true;
        }

        // Look up method: strip #N instance suffix, then try ClassName_method
        auto find_method = [&](const std::string& raw_name, const std::string& method_name) -> u32 {
            // Strip instance ID suffix: "Dog#1" → "Dog"
            std::string cname = raw_name;
            auto hash = cname.rfind('#');
            if (hash != std::string::npos) cname = cname.substr(0, hash);
            // Also check __class__ registry for the real class name
            auto cit = globals_.find("__class__" + raw_name);
            if (cit != globals_.end()) cname = cit->second.str_val;

            // Try qualified: Dog_bark
            std::string qkey = cname + "_" + method_name;
            auto it = mod_->functions.find(qkey);
            if (it != mod_->functions.end()) return it->second;
            // Try bare name: bark
            auto it2 = mod_->functions.find(method_name);
            if (it2 != mod_->functions.end()) return it2->second;
            return (u32)-1;
        };

        u32 method_ip = find_method(obj.str_val, mname);
        if (method_ip != (u32)-1) {
            CallFrame frame;
            frame.return_ip      = ip_;
            frame.base_stack_ptr = (u32)stack_.size();
            frame.this_obj       = obj;
            frames_.push_back(frame);
            // Store 'this' in locals so this.field works
            globals_["__this__"] = obj;
            // Push args
            for (auto& a : args) push(a);
            ip_ = method_ip;
            return true;
        }

        // Not found
        fprintf(stderr, "[Quartz] method '%s' not found on object '%s'\n",
                mname.c_str(), obj.str_val.c_str());
        push(QValue::none_val());
        return true;
    }

    // ============================================================
    //  v1.2 — OOP runtime
    // ============================================================
    case OpCode::OP_CLASS_DEF: {
        u32 name_idx = instr.arg0;
        std::string cname = (name_idx < (u32)mod_->identifiers.size())
                             ? mod_->identifiers[name_idx]
                             : (instr.operand.str_val.empty() ? "Class" : instr.operand.str_val);
        ASTRunner::ClassDef cd; cd.name = cname;
        class_registry_[cname] = cd;
        QValue cv = QValue::none_val();
        cv.kind    = QValueKind::QVK_CLASS_DEF;
        cv.str_val = cname;
        globals_[cname] = cv;
        globals_["__current_class__"] = QValue::from_str(cname);

        // Eagerly execute CLASS_FIELD + its value push instructions
        // to register class-level field defaults BEFORE the class body jump is taken.
        // We scan ahead from ip_ (which now points to instruction AFTER CLASS_DEF).
        // We execute CLASS_FIELD + immediately following PUSH_* pairs.
        u32 scan_ip = ip_;
        while (scan_ip < (u32)mod_->code.size()) {
            const Instruction& fi = mod_->code[scan_ip];
            u32 fop = (u32)fi.op;

            if (fop == (u32)OpCode::OP_CLASS_FIELD) {
                // Get field name
                u32 fidx2 = fi.arg0;
                std::string fn2 = (fidx2 < (u32)mod_->identifiers.size())
                                   ? mod_->identifiers[fidx2] : "";
                // Peek next instruction for default value
                if (scan_ip + 1 < (u32)mod_->code.size()) {
                    const Instruction& vi = mod_->code[scan_ip + 1];
                    QValue defval;
                    u32 vop = (u32)vi.op;
                    bool got_val = false;
                    if (vop == (u32)OpCode::OP_PUSH_STR) {
                        defval = QValue::from_str(vi.operand.str_val); got_val = true;
                    } else if (vop == (u32)OpCode::OP_PUSH_INT) {
                        defval = QValue::from_int(vi.operand.int_val); got_val = true;
                    } else if (vop == (u32)OpCode::OP_PUSH_FLOAT) {
                        defval = QValue::from_float(vi.operand.float_val); got_val = true;
                    } else if (vop == (u32)OpCode::OP_PUSH_BOOL) {
                        defval = QValue::from_bool(vi.operand.bool_val); got_val = true;
                    } else if (vop == (u32)OpCode::OP_PUSH_NONE) {
                        defval = QValue::none_val(); got_val = true;
                    }
                    if (got_val && !fn2.empty()) {
                        obj_fields_[cname + "::" + fn2] = defval;
                    }
                    scan_ip += 2; // skip CLASS_FIELD + PUSH
                } else {
                    scan_ip++;
                }
            } else if (fop == (u32)OpCode::OP_CLASS_INHERIT ||
                       fop == (u32)OpCode::OP_CLASS_METHOD) {
                scan_ip++;
            } else {
                break; // stop at JUMP or other opcode
            }
        }
        return true;
    }
    case OpCode::OP_CLASS_METHOD: {
        // flag bit 4 = constructor, bit 2 = virtual, bit 1 = static
        // name in identifiers[arg0]
        return true;
    }
    case OpCode::OP_CLASS_FIELD: {
        // OP_CLASS_FIELD is emitted BEFORE the default value push.
        // Record the pending field name; the NEXT executed push will store it.
        u32 fidx = instr.arg0;
        std::string fname = (fidx < (u32)mod_->identifiers.size())
                             ? mod_->identifiers[fidx] : "";
        std::string cur_class = globals_.count("__current_class__")
                                 ? globals_["__current_class__"].str_val : "";
        // Push a sentinel to pending_fields_ so the next value push stores it
        pending_field_ = cur_class + "::" + fname;
        return true;
    }
    case OpCode::OP_CLASS_INHERIT: return true;
    case OpCode::OP_CLASS_NEW: {
        u32 name_idx = instr.arg0;
        u32 argc     = instr.arg1;
        std::string cname = (name_idx < (u32)mod_->identifiers.size())
                             ? mod_->identifiers[name_idx]
                             : (instr.operand.str_val.empty() ? "Object" : instr.operand.str_val);

        // Pop constructor args
        std::vector<QValue> ctor_args(argc);
        for (int i = (int)argc - 1; i >= 0; --i) ctor_args[i] = pop();

        // Build object
        QValue obj    = QValue::none_val();
        obj.kind      = QValueKind::QVK_OBJECT;
        obj.str_val   = cname;

        // Generate a unique instance ID so fields are per-instance
        static u64 obj_counter = 0;
        std::string inst_id = cname + "#" + std::to_string(++obj_counter);
        obj.str_val = inst_id;   // unique key e.g. "Hewan#1"

        // Store class name separately so typeof() works
        globals_["__class__" + inst_id] = QValue::from_str(cname);

        // Seed instance fields from class-level defaults (cname::field → inst_id::field)
        std::string class_prefix = cname + "::";
        {
            std::vector<std::pair<std::string,QValue>> defaults;
            for (auto& kv : obj_fields_) {
                if (kv.first.size() > class_prefix.size() &&
                    kv.first.substr(0, class_prefix.size()) == class_prefix) {
                    defaults.push_back(kv);
                }
            }
            for (auto& d : defaults) {
                std::string field_name = d.first.substr(class_prefix.size());
                std::string inst_key = inst_id + "::" + field_name;
                // Only seed if not already set (avoid overwriting from base class)
                if (obj_fields_.find(inst_key) == obj_fields_.end()) {
                    obj_fields_[inst_key] = d.second;
                }
            }
        }

        // Set 'this' so init() can use it
        globals_["__this__"] = obj;

        // Call init() if it exists
        std::string init_key = cname + "_init";
        auto init_it = mod_->functions.find(init_key);
        if (init_it == mod_->functions.end())
            init_it = mod_->functions.find("init");

        if (init_it != mod_->functions.end()) {
            // Store obj to be re-pushed after init() returns
            pending_new_obj_ = obj;

            CallFrame frame;
            frame.return_ip      = ip_;
            frame.base_stack_ptr = (u32)stack_.size();
            frame.this_obj       = obj;
            frame.is_ctor        = true;   // signal RET to push pending_new_obj_
            frames_.push_back(frame);
            for (auto& a : ctor_args) push(a);
            ip_ = init_it->second;
            // DON'T push obj yet — RET will push it via pending_new_obj_
        } else {
            // No init: push obj immediately
            push(obj);
        }
        return true;
    }
    case OpCode::OP_CLASS_DELETE: {
        // pop object, discard
        pop();
        return true;
    }
    case OpCode::OP_THIS_REF: {
        // Look up this_obj from current call frame (set by OP_METHOD_CALL)
        if (!frames_.empty() && frames_.back().this_obj.kind != QValueKind::QVK_NONE) {
            push(frames_.back().this_obj);
        } else {
            // Fallback: __this__ in globals (set during class_new)
            auto it = globals_.find("__this__");
            if (it != globals_.end() && it->second.kind != QValueKind::QVK_NONE)
                push(it->second);
            else
                push(QValue::none_val());
        }
        return true;
    }
    case OpCode::OP_SUPER_CALL: { push(QValue::none_val()); return true; }
    case OpCode::OP_CAST: {
        QValue val     = pop();
        u32 type_idx   = instr.arg0;
        std::string tp = (type_idx < (u32)mod_->constants.size())
                          ? mod_->constants[type_idx].str_val : "";
        if (tp == "int" || tp == "i64") {
            if (val.kind == QValueKind::QVK_FLOAT)        val = QValue::from_int((i64)val.float_val);
            else if (val.kind == QValueKind::QVK_STRING) {
                try { val = QValue::from_int(std::stoll(val.str_val)); }
                catch(...) { val = QValue::nan_val(); }
            } else if (val.kind == QValueKind::QVK_BOOL)  val = QValue::from_int(val.bool_val ? 1 : 0);
        } else if (tp == "float" || tp == "f64" || tp == "double") {
            if (val.kind == QValueKind::QVK_INT)          val = QValue::from_float((f64)val.int_val);
            else if (val.kind == QValueKind::QVK_STRING) {
                try { val = QValue::from_float(std::stod(val.str_val)); }
                catch(...) { val = QValue::nan_val(); }
            }
        } else if (tp == "str" || tp == "string") {
            val = QValue::from_str(val.to_string());
        } else if (tp == "bool") {
            if (val.kind == QValueKind::QVK_INT)   val = QValue::from_bool(val.int_val != 0);
            else if (val.kind == QValueKind::QVK_FLOAT) val = QValue::from_bool(val.float_val != 0.0);
        }
        push(val);
        return true;
    }
    case OpCode::OP_TYPEOF: {
        QValue val = pop();
        std::string tp;
        switch (val.kind) {
            case QValueKind::QVK_INT:      tp = "int";    break;
            case QValueKind::QVK_FLOAT:    tp = "float";  break;
            case QValueKind::QVK_BOOL:     tp = "bool";   break;
            case QValueKind::QVK_STRING:   tp = "string"; break;
            case QValueKind::QVK_ARRAY:    tp = "array";  break;
            case QValueKind::QVK_CLASS_DEF:tp = "class";  break;
            case QValueKind::QVK_NAN:      tp = "NaN";    break;
            case QValueKind::QVK_OBJECT: {
                // Strip instance ID: "Hewan#3" → "Hewan"
                std::string raw = val.str_val;
                auto hash_pos = raw.rfind('#');
                if (hash_pos != std::string::npos) raw = raw.substr(0, hash_pos);
                // Also check __class__ registry
                auto cit = globals_.find("__class__" + val.str_val);
                if (cit != globals_.end()) tp = cit->second.str_val;
                else tp = raw.empty() ? "object" : raw;
                break;
            }
            default: tp = "none"; break;
        }
        push(QValue::from_str(tp));
        return true;
    }
    case OpCode::OP_INSTANCEOF: {
        QValue val     = pop();
        u32 type_idx   = instr.arg0;
        std::string tp = (type_idx < (u32)mod_->constants.size())
                          ? mod_->constants[type_idx].str_val : "";
        bool is_inst   = false;
        if (val.kind == QValueKind::QVK_OBJECT) {
            // Strip instance ID suffix
            std::string raw = val.str_val;
            auto hash_pos = raw.rfind('#');
            if (hash_pos != std::string::npos) raw = raw.substr(0, hash_pos);
            is_inst = (raw == tp);
            // Also check __class__ registry
            auto cit = globals_.find("__class__" + val.str_val);
            if (cit != globals_.end()) is_inst = (cit->second.str_val == tp);
        }
        push(QValue::from_bool(is_inst));
        return true;
    }

    // ============================================================
    //  v1.2 — Inline C++
    // ============================================================
    case OpCode::OP_CPP_INLINE:
    case OpCode::OP_CPP_INLINE_BLK: {
        // v1.3.1: Compile and run inline C++ via GCC — NOT an interpreter.
        // Strategy:
        //   1. Wrap the user's snippet in a minimal C++ translation unit.
        //   2. Compile to a temporary shared library (.so) via g++.
        //   3. dlopen the .so, dlsym the entry function, call it.
        //   4. Unload and delete temp files.
        // This gives full C++ semantics, full speed, full stdlib access.

        u32 idx = instr.arg0;
        const std::string& code = (idx < (u32)mod_->constants.size())
                                   ? mod_->constants[idx].str_val
                                   : instr.operand.str_val;
        if (code.empty()) { push(QValue::none_val()); return true; }

        // ---- Build the C++ source ----
        // We collect all cpp_include headers registered via OP_IMPORT/OP_USING
        // into the preamble so user code can use them without re-including.
        std::string preamble =
            "#include <cstdio>\n"
            "#include <cstdlib>\n"
            "#include <cstring>\n"
            "#include <cmath>\n"
            "#include <cstdint>\n"
            "#include <string>\n"
            "#include <vector>\n"
            "#include <algorithm>\n"
            "#include <iostream>\n";

        // Add headers the user included via cpp_include
        for (auto& [k, v] : globals_) {
            if (k.substr(0,16) == "__cpp_header_inc") {
                preamble += "#include <" + v.str_val + ">\n";
            }
        }

        // Wrap snippet in extern "C" function so dlsym can find it
        std::string src =
            preamble +
            "extern \"C\" void __quartz_inline_entry__() {\n" +
            code + "\n"
            "}\n";

        // ---- Write to temp file ----
        char src_path[] = "/tmp/qz_inline_XXXXXX.cpp";
        char so_path[]  = "/tmp/qz_inline_XXXXXX.so";
        // Use PID + counter for unique names (mkstemp variant)
        static std::atomic<u32> inline_counter{0};
        u32 uid = ++inline_counter;
        std::string src_file = "/tmp/qz_inline_" + std::to_string(getpid()) + "_" + std::to_string(uid) + ".cpp";
        std::string so_file  = "/tmp/qz_inline_" + std::to_string(getpid()) + "_" + std::to_string(uid) + ".so";

        {
            std::ofstream f(src_file);
            if (!f.is_open()) {
                fprintf(stderr, "[inline_cpp] Cannot write temp source: %s\n", src_file.c_str());
                push(QValue::none_val()); return true;
            }
            f << src;
        }

        // ---- Compile with g++ ----
        std::string compile_cmd =
            "g++ -std=c++20 -O2 -shared -fPIC"
            " -o " + so_file +
            " " + src_file +
            " -lm 2>&1";

        FILE* cpipe = popen(compile_cmd.c_str(), "r");
        std::string compile_err;
        if (cpipe) {
            char buf[2048];
            while (fgets(buf, sizeof(buf), cpipe)) compile_err += buf;
            int rc = pclose(cpipe);
            if (rc != 0) {
                fprintf(stderr, "[inline_cpp] Compile error:\n%s\n", compile_err.c_str());
                // Strip temp source, show user code line numbers
                std::string filtered;
                std::istringstream es(compile_err);
                std::string eline;
                while (std::getline(es, eline)) {
                    // Adjust line numbers (preamble is ~12 lines)
                    filtered += eline + "\n";
                }
                fprintf(stderr, "%s", filtered.c_str());
                unlink(src_file.c_str());
                push(QValue::none_val()); return true;
            }
        } else {
            fprintf(stderr, "[inline_cpp] Cannot run g++\n");
            unlink(src_file.c_str());
            push(QValue::none_val()); return true;
        }

        // ---- dlopen and call ----
        void* handle = dlopen(so_file.c_str(), RTLD_NOW | RTLD_LOCAL);
        if (!handle) {
            fprintf(stderr, "[inline_cpp] dlopen failed: %s\n", dlerror());
            unlink(src_file.c_str()); unlink(so_file.c_str());
            push(QValue::none_val()); return true;
        }

        using InlineFn = void(*)();
        InlineFn fn = (InlineFn)dlsym(handle, "__quartz_inline_entry__");
        if (!fn) {
            fprintf(stderr, "[inline_cpp] dlsym failed: %s\n", dlerror());
            dlclose(handle);
            unlink(src_file.c_str()); unlink(so_file.c_str());
            push(QValue::none_val()); return true;
        }

        // Execute — full speed, real compiled code
        fn();
        fflush(stdout);

        // ---- Cleanup ----
        dlclose(handle);
        unlink(src_file.c_str());
        unlink(so_file.c_str());

        push(QValue::none_val());
        return true;
    }
    // ============================================================
    //  v1.2 — GFX Renderer Bridge
    // ============================================================
    case OpCode::OP_GFXRENDER_DETECT: {
        u32 argc = instr.arg0;
        for (u32 i = 0; i < argc; ++i) pop();
        // Auto-detect: Vulkan > OpenGL > Software
        const char* renderers[] = {
            "integrated_graphic/vulkan_renderer.so",
            "integrated_graphic/vulkan_renderer.a",
            "integrated_graphic/opengl_renderer.so",
            "integrated_graphic/opengl_renderer.a",
            nullptr
        };
        std::string found = "none";
        for (int i = 0; renderers[i]; ++i) {
            struct stat st;
            if (::stat(renderers[i], &st) == 0) { found = renderers[i]; break; }
        }
        fprintf(stdout, "[Quartz v1.2 GFX] gfx_detect → %s\n", found.c_str());
        push(QValue::from_str(found));
        return true;
    }
    case OpCode::OP_GFXRENDER_LOAD: {
        u32 argc = instr.arg0;
        std::string rname;
        // args are on stack: last arg is first pushed
        std::vector<QValue> args(argc);
        for (int i = (int)argc-1; i >= 0; --i) args[i] = pop();
        rname = args.empty() ? "auto" : args[0].to_string();
        if (rname == "auto" || rname == "detect") {
            const char* paths[] = {
                "integrated_graphic/vulkan_renderer.so",
                "integrated_graphic/opengl_renderer.so",
                "integrated_graphic/vulkan_renderer.a",
                "integrated_graphic/opengl_renderer.a", nullptr
            };
            for (int i = 0; paths[i]; ++i) {
                struct stat st;
                if (::stat(paths[i], &st) == 0) { rname = paths[i]; break; }
            }
        } else {
            // Build path
            std::string p1 = "integrated_graphic/" + rname + "_renderer.so";
            std::string p2 = "integrated_graphic/" + rname + "_renderer.a";
            struct stat st1, st2;
            bool f1 = (::stat(p1.c_str(), &st1) == 0);
            bool f2 = (::stat(p2.c_str(), &st2) == 0);
            if (!f1 && !f2) {
                fprintf(stdout, "[Quartz v1.2 GFX] gfx_load: '%s' not found in integrated_graphic/\n"
                                "  Place %s_renderer.so or .a there to use it.\n"
                                "  Supported: opengl, vulkan\n", rname.c_str(), rname.c_str());
                push(QValue::from_bool(false));
                return true;
            }
            rname = f1 ? p1 : p2;
        }
        gfx_renderer_name_ = rname;
        fprintf(stdout, "[Quartz v1.2 GFX] gfx_load: '%s' OK\n", rname.c_str());
        push(QValue::from_bool(true));
        return true;
    }
    case OpCode::OP_GFXRENDER_CALL: {
        u32 argc = instr.arg0;
        std::vector<QValue> args(argc);
        for (int i = (int)argc-1; i >= 0; --i) args[i] = pop();
        std::string fn = args.empty() ? "" : args[0].to_string();
        fprintf(stdout, "[Quartz v1.2 GFX] gfx_call → %s(", fn.c_str());
        for (u32 i = 1; i < (u32)args.size(); ++i) {
            fprintf(stdout, "%s%s", args[i].to_string().c_str(), (i+1<(u32)args.size()) ? "," : "");
        }
        fprintf(stdout, ")\n");
        push(QValue::none_val());
        return true;
    }
    case OpCode::OP_GFXRENDER_PASS: {
        u32 argc = instr.arg0;
        std::vector<QValue> args(argc);
        for (int i = (int)argc-1; i >= 0; --i) args[i] = pop();
        std::string key = args.empty() ? "" : args[0].to_string();
        fprintf(stdout, "[Quartz v1.2 GFX] gfx_pass → %s\n", key.c_str());
        push(QValue::none_val());
        return true;
    }
    case OpCode::OP_GFXRENDER_SYNC: {
        u32 argc = instr.arg0;
        for (u32 i = 0; i < argc; ++i) pop();
        fprintf(stdout, "[Quartz v1.2 GFX] gfx_sync\n");
        push(QValue::none_val());
        return true;
    }

    // ============================================================
    //  v1.2 — Low-level HW (34 new ops)
    // ============================================================
    case OpCode::OP_HW_REG_READ: {
        u32 argc = instr.arg0;
        u64 addr = 0;
        if (argc > 0) addr = (u64)pop().int_val;
        (void)addr; // safe passthrough
        push(QValue::from_int(0));
        return true;
    }
    case OpCode::OP_HW_REG_WRITE: {
        u32 argc = instr.arg0;
        if (argc >= 2) { pop(); pop(); }
        else if (argc == 1) pop();
        push(QValue::from_bool(true));
        return true;
    }
    case OpCode::OP_HW_PORT_IN: {
        u32 argc = instr.arg0;
        u16 port = 0;
        if (argc > 0) port = (u16)pop().int_val;
        (void)port;
#if defined(QUARTZ_ARCH_X86_64)
        u8 val = 0;
        // __asm__ volatile("inb %1, %0" : "=a"(val) : "dN"(port));
        push(QValue::from_int(val));
#else
        push(QValue::from_int(0));
#endif
        return true;
    }
    case OpCode::OP_HW_PORT_OUT: {
        u32 argc = instr.arg0;
        if (argc >= 2) { pop(); pop(); }
        push(QValue::from_bool(true));
        return true;
    }
    case OpCode::OP_HW_MMIO_MAP: {
        u32 argc = instr.arg0;
        if (argc > 0) pop();
        push(QValue::from_int(0));
        return true;
    }
    case OpCode::OP_HW_MMIO_UNMAP: {
        u32 argc = instr.arg0;
        if (argc > 0) pop();
        push(QValue::none_val());
        return true;
    }
    case OpCode::OP_HW_CACHE_INV: {
        u32 argc = instr.arg0;
        if (argc > 0) { void* p = reinterpret_cast<void*>(pop().int_val); (void)p; }
#if defined(QUARTZ_ARCH_ARM64)
        // __asm__ volatile("dmb sy" ::: "memory");
#elif defined(QUARTZ_ARCH_X86_64)
        __asm__ volatile("mfence" ::: "memory");
#endif
        push(QValue::none_val());
        return true;
    }
    case OpCode::OP_HW_CACHE_CLEAN: {
        u32 argc = instr.arg0;
        if (argc > 0) pop();
        __asm__ volatile("" ::: "memory");
        push(QValue::none_val());
        return true;
    }
    case OpCode::OP_HW_TLB_INV: {
        u32 argc = instr.arg0;
        if (argc > 0) pop();
        push(QValue::none_val());
        return true;
    }
    case OpCode::OP_HW_FENCE_SY: {
#if defined(QUARTZ_ARCH_ARM64)
        __asm__ volatile("dmb sy" ::: "memory");
#else
        __asm__ volatile("mfence" ::: "memory");
#endif
        push(QValue::none_val());
        return true;
    }
    case OpCode::OP_HW_FENCE_ST: {
#if defined(QUARTZ_ARCH_ARM64)
        __asm__ volatile("dmb st" ::: "memory");
#else
        __asm__ volatile("sfence" ::: "memory");
#endif
        push(QValue::none_val());
        return true;
    }
    case OpCode::OP_HW_FENCE_LD: {
#if defined(QUARTZ_ARCH_ARM64)
        __asm__ volatile("dmb ld" ::: "memory");
#else
        __asm__ volatile("lfence" ::: "memory");
#endif
        push(QValue::none_val());
        return true;
    }
    case OpCode::OP_HW_BARRIER_ISB: {
#if defined(QUARTZ_ARCH_ARM64)
        __asm__ volatile("isb" ::: "memory");
#else
        __asm__ volatile("" ::: "memory");
#endif
        push(QValue::none_val());
        return true;
    }
    case OpCode::OP_HW_BARRIER_DSB: {
#if defined(QUARTZ_ARCH_ARM64)
        __asm__ volatile("dsb sy" ::: "memory");
#else
        __asm__ volatile("mfence" ::: "memory");
#endif
        push(QValue::none_val());
        return true;
    }
    case OpCode::OP_HW_BARRIER_DMB: {
#if defined(QUARTZ_ARCH_ARM64)
        __asm__ volatile("dmb ish" ::: "memory");
#else
        __asm__ volatile("mfence" ::: "memory");
#endif
        push(QValue::none_val());
        return true;
    }
    case OpCode::OP_HW_PREFETCH_L1: {
        u32 argc = instr.arg0;
        if (argc > 0) { void* p = reinterpret_cast<void*>(pop().int_val); if(p) __builtin_prefetch(p,0,3); }
        push(QValue::none_val());
        return true;
    }
    case OpCode::OP_HW_PREFETCH_L2: {
        u32 argc = instr.arg0;
        if (argc > 0) { void* p = reinterpret_cast<void*>(pop().int_val); if(p) __builtin_prefetch(p,0,2); }
        push(QValue::none_val());
        return true;
    }
    case OpCode::OP_HW_PREFETCH_L3: {
        u32 argc = instr.arg0;
        if (argc > 0) { void* p = reinterpret_cast<void*>(pop().int_val); if(p) __builtin_prefetch(p,0,1); }
        push(QValue::none_val());
        return true;
    }
    case OpCode::OP_HW_ATOMIC_OR:
    case OpCode::OP_HW_ATOMIC_AND:
    case OpCode::OP_HW_ATOMIC_XOR:
    case OpCode::OP_HW_ATOMIC_NAND:
    case OpCode::OP_HW_ATOMIC_MIN:
    case OpCode::OP_HW_ATOMIC_MAX: {
        u32 argc = instr.arg0;
        if (argc >= 2) { pop(); pop(); }
        else if (argc == 1) pop();
        push(QValue::none_val());
        return true;
    }
    case OpCode::OP_HW_SPINLOCK_INIT:
    case OpCode::OP_HW_SPINLOCK_LOCK:
    case OpCode::OP_HW_SPINLOCK_UNLOCK: {
        u32 argc = instr.arg0;
        if (argc > 0) pop();
        push(QValue::none_val());
        return true;
    }
    case OpCode::OP_HW_SPINLOCK_TRY: {
        u32 argc = instr.arg0;
        if (argc > 0) pop();
        push(QValue::from_bool(true)); // userspace: always succeeds
        return true;
    }
    case OpCode::OP_HW_CAS_LOOP: {
        u32 argc = instr.arg0;
        if (argc >= 3) { pop(); pop(); pop(); }
        push(QValue::from_bool(true));
        return true;
    }
    case OpCode::OP_HW_LL_SC: {
        u32 argc = instr.arg0;
        if (argc >= 2) { pop(); pop(); }
        push(QValue::from_bool(true));
        return true;
    }
    case OpCode::OP_HW_LOAD_ACQUIRE: {
        u32 argc = instr.arg0;
        if (argc > 0) pop();
#if defined(QUARTZ_ARCH_ARM64)
        __asm__ volatile("dmb ld" ::: "memory");
#else
        __asm__ volatile("lfence" ::: "memory");
#endif
        push(QValue::from_int(0));
        return true;
    }
    case OpCode::OP_HW_STORE_RELEASE: {
        u32 argc = instr.arg0;
        if (argc >= 2) { pop(); pop(); }
#if defined(QUARTZ_ARCH_ARM64)
        __asm__ volatile("dmb st" ::: "memory");
#else
        __asm__ volatile("sfence" ::: "memory");
#endif
        push(QValue::none_val());
        return true;
    }
    case OpCode::OP_HW_WFE: {
#if defined(QUARTZ_ARCH_ARM64)
        __asm__ volatile("wfe" ::: "memory");
#else
        __asm__ volatile("pause" ::: "memory");
#endif
        push(QValue::none_val());
        return true;
    }
    case OpCode::OP_HW_SEV: {
#if defined(QUARTZ_ARCH_ARM64)
        __asm__ volatile("sev" ::: "memory");
#else
        __asm__ volatile("" ::: "memory");
#endif
        push(QValue::none_val());
        return true;
    }

    default:
        // Unknown opcode — skip gracefully
        return true;
    }
}

// ============================================================
//  RUN MODULE
// ============================================================
QResult<QValue> ASTRunner::run(const BytecodeModule& mod) {
    using Clock = std::chrono::high_resolution_clock;
    auto t0 = Clock::now();
    
    mod_         = &mod;
    ip_          = mod.entry_point;
    error_flag_  = false;

    // ---- v1.2: Pre-scan entire bytecode for class field defaults ----
    {
        std::string scl; // current scanning class
        for (u32 si = 0; si < (u32)mod.code.size(); ++si) {
            const Instruction& si_i = mod.code[si];
            u32 sop = (u32)si_i.op;
            if (sop == (u32)OpCode::OP_CLASS_DEF) {
                u32 nidx = si_i.arg0;
                scl = (nidx < (u32)mod.identifiers.size()) ? mod.identifiers[nidx] : "";
                // Register class
                ClassDef cd; cd.name = scl;
                class_registry_[scl] = cd;
                QValue cv = QValue::none_val();
                cv.kind = QValueKind::QVK_CLASS_DEF; cv.str_val = scl;
                globals_[scl] = cv;
                globals_["__current_class__"] = QValue::from_str(scl);
            } else if (sop == (u32)OpCode::OP_CLASS_FIELD && !scl.empty()) {
                u32 fidx = si_i.arg0;
                std::string fn = (fidx < (u32)mod.identifiers.size()) ? mod.identifiers[fidx] : "";
                if (si + 1 < (u32)mod.code.size()) {
                    const Instruction& vi = mod.code[si + 1];
                    QValue dv; bool got = false;
                    u32 vop = (u32)vi.op;
                    if      (vop == (u32)OpCode::OP_PUSH_STR)   { dv = QValue::from_str(vi.operand.str_val);    got=true; }
                    else if (vop == (u32)OpCode::OP_PUSH_INT)   { dv = QValue::from_int(vi.operand.int_val);    got=true; }
                    else if (vop == (u32)OpCode::OP_PUSH_FLOAT) { dv = QValue::from_float(vi.operand.float_val);got=true; }
                    else if (vop == (u32)OpCode::OP_PUSH_BOOL)  { dv = QValue::from_bool(vi.operand.bool_val);  got=true; }
                    else if (vop == (u32)OpCode::OP_PUSH_NONE)  { dv = QValue::none_val();                      got=true; }
                    if (got && !fn.empty()) {
                        obj_fields_[scl + "::" + fn] = dv;
                    }
                }
            }
        }
    }
    // ---- end pre-scan ----

    while (ip_ < (u32)mod.code.size()) {
        const Instruction& instr = mod.code[ip_];
        u32 next_ip = ip_ + 1;
        ip_ = next_ip;  // pre-advance; jump instructions override this
        
        bool cont = execute_one(instr);
        if (!cont || error_flag_) break;
    }
    
    auto t1 = Clock::now();
    last_run_ms_ = std::chrono::duration<f64, std::milli>(t1 - t0).count();
    
    if (error_flag_)
        return QResult<QValue>(last_error_);
    
    QValue ret = (sp_ > 0) ? pop() : QValue::none_val();
    return QResult<QValue>(ret);
}

QResult<QValue> ASTRunner::run_function(const BytecodeModule& mod,
                                         const std::string& func_name,
                                         std::vector<QValue> args) {
    mod_ = &mod;
    auto it = mod.functions.find(func_name);
    if (it == mod.functions.end())
        return QResult<QValue>(QError(QErrorKind::QE_UNDEFINED, "Function not found: " + func_name));
    
    // Push args
    for (auto& a : args) push(a);
    
    // Setup call frame
    CallFrame frame;
    frame.return_ip = (u32)mod.code.size();  // sentinel: past-end = halt
    frame.func_name = func_name;
    frame.base_stack_ptr = sp_ - (u32)args.size();
    frames_.push_back(frame);
    
    ip_ = it->second;
    
    while (ip_ < (u32)mod.code.size()) {
        const Instruction& instr = mod.code[ip_++];
        bool cont = execute_one(instr);
        if (!cont || error_flag_) break;
        if (frames_.empty()) break;  // returned
    }
    
    if (error_flag_)
        return QResult<QValue>(last_error_);
    QValue ret = (sp_ > 0) ? pop() : QValue::none_val();
    return QResult<QValue>(ret);
}

// ============================================================
//  NATIVE FUNCTION REGISTRATION
// ============================================================
void ASTRunner::register_native(const std::string& name, NativeFn fn) {
    native_fns_[name] = std::move(fn);
}

// ============================================================
//  STDLIB NATIVE FUNCTIONS
// ============================================================
void ASTRunner::register_stdlib() {
    // --- print ---
    register_native("print", [](std::vector<QValue> args) -> QValue {
        for (usize i = 0; i < args.size(); ++i) {
            if (i) printf(" ");
            printf("%s", args[i].to_string().c_str());
        }
        printf("\n");
        return QValue::none_val();
    });

    // --- printf (C-style, format string + args) ---
    // Registered so cpp_call(printf, fmt, args...) and inline_cpp blocks work.
    register_native("printf", [](std::vector<QValue> args) -> QValue {
        if (args.empty()) return QValue::none_val();
        // Build output by replacing %d %f %s %g etc with arg values
        std::string fmt = args[0].str_val;
        size_t ai = 1;
        std::string out;
        for (size_t i = 0; i < fmt.size(); ++i) {
            if (fmt[i] == '%' && i+1 < fmt.size() && ai < args.size()) {
                // Find full specifier
                size_t spec_start = i;
                ++i;
                while (i < fmt.size() && (fmt[i]=='-'||fmt[i]=='+'||fmt[i]=='.'||
                       fmt[i]=='0'||(fmt[i]>='1'&&fmt[i]<='9')||fmt[i]=='l'||fmt[i]=='z'||fmt[i]=='h')) ++i;
                char spec = (i < fmt.size()) ? fmt[i] : 's';
                auto& av = args[ai++];
                char buf[128] = {};
                if (spec == 'd' || spec == 'i') {
                    i64 iv = (av.kind==QValueKind::QVK_INT)?av.int_val:(i64)av.float_val;
                    std::string sfmt = "%" + fmt.substr(spec_start+1, i-spec_start);
                    snprintf(buf, sizeof(buf), sfmt.c_str(), iv);
                } else if (spec == 'f' || spec == 'g' || spec == 'e') {
                    double fv = (av.kind==QValueKind::QVK_FLOAT)?av.float_val:(double)av.int_val;
                    std::string sfmt = "%" + fmt.substr(spec_start+1, i-spec_start);
                    snprintf(buf, sizeof(buf), sfmt.c_str(), fv);
                } else if (spec == 'u') {
                    u64 uv = (u64)((av.kind==QValueKind::QVK_INT)?av.int_val:(i64)av.float_val);
                    snprintf(buf, sizeof(buf), "%llu", (unsigned long long)uv);
                } else if (spec == 'x' || spec == 'X') {
                    u64 uv = (u64)((av.kind==QValueKind::QVK_INT)?av.int_val:(i64)av.float_val);
                    std::string sfmt = "%" + fmt.substr(spec_start+1, i-spec_start);
                    snprintf(buf, sizeof(buf), sfmt.c_str(), (unsigned long)uv);
                } else if (spec == 's') {
                    snprintf(buf, sizeof(buf), "%s", av.to_string().c_str());
                } else if (spec == 'z') {
                    // %zu — size_t
                    u64 uv = (u64)((av.kind==QValueKind::QVK_INT)?av.int_val:(i64)av.float_val);
                    snprintf(buf, sizeof(buf), "%zu", (size_t)uv);
                } else {
                    snprintf(buf, sizeof(buf), "%s", av.to_string().c_str());
                }
                out += buf;
            } else if (fmt[i] == '\\' && i+1 < fmt.size()) {
                ++i;
                if (fmt[i]=='n') out += '\n';
                else if (fmt[i]=='t') out += '\t';
                else if (fmt[i]=='\\') out += '\\';
                else if (fmt[i]=='"') out += '"';
                else { out += '\\'; out += fmt[i]; }
            } else {
                out += fmt[i];
            }
        }
        fputs(out.c_str(), stdout);
        return QValue::from_int((i64)out.size());
    });
    
    // --- len ---
    register_native("len", [](std::vector<QValue> args) -> QValue {
        if (args.empty()) return QValue::from_int(0);
        auto& v = args[0];
        if (v.kind == QValueKind::QVK_ARRAY)  return QValue::from_int((i64)v.array_val.size());
        if (v.kind == QValueKind::QVK_STRING) return QValue::from_int((i64)v.str_val.size());
        return QValue::from_int(0);
    });
    
    // --- type ---
    register_native("type", [](std::vector<QValue> args) -> QValue {
        if (args.empty()) return QValue::from_str("none");
        switch (args[0].kind) {
            case QValueKind::QVK_INT:     return QValue::from_str("int");
            case QValueKind::QVK_FLOAT:   return QValue::from_str("float");
            case QValueKind::QVK_BOOL:    return QValue::from_str("bool");
            case QValueKind::QVK_STRING:  return QValue::from_str("string");
            case QValueKind::QVK_ARRAY:   return QValue::from_str("array");
            case QValueKind::QVK_POINTER: return QValue::from_str("pointer");
            case QValueKind::QVK_NAN:     return QValue::from_str("NaN");
            default:                      return QValue::from_str("none");
        }
    });
    
    // --- to_int ---
    register_native("to_int", [](std::vector<QValue> args) -> QValue {
        if (args.empty()) return QValue::from_int(0);
        auto& v = args[0];
        if (v.kind == QValueKind::QVK_INT)   return v;
        if (v.kind == QValueKind::QVK_FLOAT) return QValue::from_int((i64)v.float_val);
        if (v.kind == QValueKind::QVK_BOOL)  return QValue::from_int(v.bool_val ? 1 : 0);
        if (v.kind == QValueKind::QVK_STRING) {
            try { return QValue::from_int(std::stoll(v.str_val)); }
            catch (...) { return QValue::nan_val(); }
        }
        return QValue::nan_val();
    });
    
    // --- to_float ---
    register_native("to_float", [](std::vector<QValue> args) -> QValue {
        if (args.empty()) return QValue::nan_val();
        auto& v = args[0];
        if (v.kind == QValueKind::QVK_FLOAT) return v;
        if (v.kind == QValueKind::QVK_INT)   return QValue::from_float((f64)v.int_val);
        if (v.kind == QValueKind::QVK_STRING) {
            try { return QValue::from_float(std::stod(v.str_val)); }
            catch (...) { return QValue::nan_val(); }
        }
        return QValue::nan_val();
    });
    
    // --- to_str ---
    register_native("to_str", [](std::vector<QValue> args) -> QValue {
        if (args.empty()) return QValue::from_str("");
        return QValue::from_str(args[0].to_string());
    });
    
    // --- range ---
    register_native("range", [](std::vector<QValue> args) -> QValue {
        i64 start = 0, end = 0, step = 1;
        if (args.size() == 1) { end = args[0].int_val; }
        else if (args.size() == 2) { start = args[0].int_val; end = args[1].int_val; }
        else if (args.size() >= 3) { start = args[0].int_val; end = args[1].int_val; step = args[2].int_val; }
        if (step == 0) return QValue::nan_val();
        QValue arr; arr.kind = QValueKind::QVK_ARRAY;
        for (i64 i = start; (step > 0 ? i < end : i > end); i += step)
            arr.array_val.push_back(QValue::from_int(i));
        return arr;
    });
    
    // --- abs ---
    register_native("abs", [this](std::vector<QValue> args) -> QValue {
        if (args.empty()) return QValue::nan_val();
        return logic_.eval_abs(args[0]);
    });
    
    // --- sqrt ---
    register_native("sqrt", [this](std::vector<QValue> args) -> QValue {
        if (args.empty()) return QValue::nan_val();
        return logic_.eval_sqrt(args[0]);
    });
    
    // --- min ---
    register_native("min", [this](std::vector<QValue> args) -> QValue {
        if (args.size() < 2) return args.empty() ? QValue::nan_val() : args[0];
        return logic_.eval_min(args[0], args[1]);
    });
    
    // --- max ---
    register_native("max", [this](std::vector<QValue> args) -> QValue {
        if (args.size() < 2) return args.empty() ? QValue::nan_val() : args[0];
        return logic_.eval_max(args[0], args[1]);
    });
    
    // --- sleep ---
    register_native("sleep", [](std::vector<QValue> args) -> QValue {
        if (args.empty()) return QValue::none_val();
        f64 ms = (args[0].kind == QValueKind::QVK_INT) ? (f64)args[0].int_val : args[0].float_val;
        HardwareDirector::instance().sleep_ms((u64)ms);
        return QValue::none_val();
    });
    
    // --- time_ns ---
    register_native("time_ns", [](std::vector<QValue>) -> QValue {
        return QValue::from_int((i64)HardwareDirector::instance().cpu_rdtsc());
    });
    
    // --- cpu_cores ---
    register_native("cpu_cores", [](std::vector<QValue>) -> QValue {
        return QValue::from_int((i64)std::thread::hardware_concurrency());
    });
    
    // --- mem_stat ---
    register_native("mem_stat", [](std::vector<QValue>) -> QValue {
        auto& mm = MemoryManager::instance();
        mm.print_stats();
        return QValue::none_val();
    });
    
    // --- panic ---
    register_native("panic", [](std::vector<QValue> args) -> QValue {
        std::string msg = args.empty() ? "panic" : args[0].to_string();
        fprintf(stderr, "[Quartz PANIC] %s\n", msg.c_str());
        exit(1);
    });
    
    // --- assert ---
    register_native("assert", [](std::vector<QValue> args) -> QValue {
        if (args.empty() || !args[0].is_truthy()) {
            std::string msg = args.size() > 1 ? args[1].to_string() : "assertion failed";
            fprintf(stderr, "[Quartz ASSERT] %s\n", msg.c_str());
            exit(1);
        }
        return QValue::none_val();
    });
    
    // --- format ---
    register_native("format", [](std::vector<QValue> args) -> QValue {
        if (args.empty()) return QValue::from_str("");
        std::string fmt = args[0].to_string();
        std::string out;
        usize ai = 1;
        for (usize i = 0; i < fmt.size(); ++i) {
            if (fmt[i] == '{' && i+1 < fmt.size() && fmt[i+1] == '}') {
                out += (ai < args.size()) ? args[ai++].to_string() : "";
                i++;
            } else out += fmt[i];
        }
        return QValue::from_str(out);
    });
    
    // --- input ---
    register_native("input", [](std::vector<QValue> args) -> QValue {
        if (!args.empty()) printf("%s", args[0].to_string().c_str());
        std::string line;
        std::getline(std::cin, line);
        return QValue::from_str(line);
    });
    
    // --- split ---
    register_native("split", [](std::vector<QValue> args) -> QValue {
        if (args.empty()) return QValue::none_val();
        std::string s = args[0].to_string();
        std::string delim = args.size() > 1 ? args[1].to_string() : ",";
        QValue arr; arr.kind = QValueKind::QVK_ARRAY;
        usize start = 0, end;
        while ((end = s.find(delim, start)) != std::string::npos) {
            arr.array_val.push_back(QValue::from_str(s.substr(start, end - start)));
            start = end + delim.size();
        }
        arr.array_val.push_back(QValue::from_str(s.substr(start)));
        return arr;
    });
    
    // --- join ---
    register_native("join", [](std::vector<QValue> args) -> QValue {
        if (args.empty() || args[0].kind != QValueKind::QVK_ARRAY) return QValue::from_str("");
        std::string sep = args.size() > 1 ? args[1].to_string() : "";
        std::string out;
        for (usize i = 0; i < args[0].array_val.size(); ++i) {
            if (i) out += sep;
            out += args[0].array_val[i].to_string();
        }
        return QValue::from_str(out);
    });
    
    // --- sort_arr ---
    register_native("sort_arr", [this](std::vector<QValue> args) -> QValue {
        if (args.empty() || args[0].kind != QValueKind::QVK_ARRAY) return QValue::none_val();
        QValue arr = args[0];
        std::sort(arr.array_val.begin(), arr.array_val.end(), [this](const QValue& a, const QValue& b) {
            return logic_.eval_lt(a, b).bool_val;
        });
        return arr;
    });
    
    // --- filter_arr ---
    register_native("filter_arr", [](std::vector<QValue> args) -> QValue {
        if (args.size() < 2 || args[0].kind != QValueKind::QVK_ARRAY) return QValue::none_val();
        QValue result; result.kind = QValueKind::QVK_ARRAY;
        // Simple: filter by truthiness (non-zero)
        for (auto& v : args[0].array_val) if (v.is_truthy()) result.array_val.push_back(v);
        return result;
    });
    
    // --- string natives ---
    register_native("strlen", [](std::vector<QValue> args) -> QValue {
        if (args.empty()) return QValue::from_int(0);
        return QValue::from_int((i64)args[0].to_string().size());
    });
    register_native("strupper", [](std::vector<QValue> args) -> QValue {
        if (args.empty()) return QValue::from_str("");
        std::string s = args[0].to_string();
        for (char& c : s) c = (char)toupper(c);
        return QValue::from_str(s);
    });
    register_native("strlower", [](std::vector<QValue> args) -> QValue {
        if (args.empty()) return QValue::from_str("");
        std::string s = args[0].to_string();
        for (char& c : s) c = (char)tolower(c);
        return QValue::from_str(s);
    });
    register_native("strtrim", [](std::vector<QValue> args) -> QValue {
        if (args.empty()) return QValue::from_str("");
        std::string s = args[0].to_string();
        auto b = s.find_first_not_of(" \t\r\n");
        auto e = s.find_last_not_of(" \t\r\n");
        return QValue::from_str(b == std::string::npos ? "" : s.substr(b, e-b+1));
    });
    register_native("strconcat", [](std::vector<QValue> args) -> QValue {
        std::string r;
        for (auto& a : args) r += a.to_string();
        return QValue::from_str(r);
    });
    register_native("strslice", [](std::vector<QValue> args) -> QValue {
        if (args.size() < 3) return QValue::from_str("");
        std::string s = args[0].to_string();
        usize b = (usize)args[1].int_val;
        usize l = (usize)args[2].int_val;
        return QValue::from_str(b < s.size() ? s.substr(b, l) : "");
    });
    register_native("strfind", [](std::vector<QValue> args) -> QValue {
        if (args.size() < 2) return QValue::from_int(-1);
        auto pos = args[0].to_string().find(args[1].to_string());
        return QValue::from_int(pos == std::string::npos ? -1 : (i64)pos);
    });
    register_native("strreplace", [](std::vector<QValue> args) -> QValue {
        if (args.size() < 3) return args.empty() ? QValue::from_str("") : QValue::from_str(args[0].to_string());
        std::string s = args[0].to_string();
        std::string from = args[1].to_string();
        std::string to   = args[2].to_string();
        usize pos = 0;
        while ((pos = s.find(from, pos)) != std::string::npos) {
            s.replace(pos, from.size(), to);
            pos += to.size();
        }
        return QValue::from_str(s);
    });
    register_native("strformat", [](std::vector<QValue> args) -> QValue {
        if (args.empty()) return QValue::from_str("");
        std::string fmt = args[0].to_string();
        std::string out;
        usize ai = 1;
        for (usize i = 0; i < fmt.size(); ++i) {
            if (fmt[i] == '{' && i+1 < fmt.size() && fmt[i+1] == '}') {
                out += (ai < args.size()) ? args[ai++].to_string() : "";
                ++i;
            } else out += fmt[i];
        }
        return QValue::from_str(out);
    });
    register_native("strhash", [](std::vector<QValue> args) -> QValue {
        if (args.empty()) return QValue::from_int(0);
        std::string s = args[0].to_string();
        u64 h = 0xCBF29CE484222325ULL;
        for (char c : s) { h ^= (u8)c; h *= 0x100000001B3ULL; }
        return QValue::from_int((i64)h);
    });
    register_native("strsplit", [](std::vector<QValue> args) -> QValue {
        if (args.empty()) return QValue::none_val();
        std::string s = args[0].to_string();
        std::string d = args.size() > 1 ? args[1].to_string() : ",";
        QValue arr; arr.kind = QValueKind::QVK_ARRAY;
        usize start = 0, end;
        while ((end = s.find(d, start)) != std::string::npos) {
            arr.array_val.push_back(QValue::from_str(s.substr(start, end-start)));
            start = end + d.size();
        }
        arr.array_val.push_back(QValue::from_str(s.substr(start)));
        return arr;
    });
    register_native("strjoin", [](std::vector<QValue> args) -> QValue {
        if (args.empty() || args[0].kind != QValueKind::QVK_ARRAY) return QValue::from_str("");
        std::string sep = args.size() > 1 ? args[1].to_string() : "";
        std::string out;
        for (usize i = 0; i < args[0].array_val.size(); ++i) {
            if (i) out += sep;
            out += args[0].array_val[i].to_string();
        }
        return QValue::from_str(out);
    });
    register_native("strstarts", [](std::vector<QValue> args) -> QValue {
        if (args.size() < 2) return QValue::from_bool(false);
        auto s = args[0].to_string(); auto p = args[1].to_string();
        return QValue::from_bool(s.size() >= p.size() && s.substr(0, p.size()) == p);
    });
    register_native("strends", [](std::vector<QValue> args) -> QValue {
        if (args.size() < 2) return QValue::from_bool(false);
        auto s = args[0].to_string(); auto p = args[1].to_string();
        return QValue::from_bool(s.size() >= p.size() && s.substr(s.size()-p.size()) == p);
    });
    register_native("strcontains", [](std::vector<QValue> args) -> QValue {
        if (args.size() < 2) return QValue::from_bool(false);
        return QValue::from_bool(args[0].to_string().find(args[1].to_string()) != std::string::npos);
    });
    register_native("strrev", [](std::vector<QValue> args) -> QValue {
        if (args.empty()) return QValue::from_str("");
        std::string s = args[0].to_string();
        std::reverse(s.begin(), s.end());
        return QValue::from_str(s);
    });
    register_native("strpadl", [](std::vector<QValue> args) -> QValue {
        if (args.size() < 2) return args.empty() ? QValue::from_str("") : QValue::from_str(args[0].to_string());
        std::string s = args[0].to_string();
        usize w = (usize)args[1].int_val;
        char pad = args.size() > 2 ? args[2].to_string()[0] : ' ';
        while (s.size() < w) s = pad + s;
        return QValue::from_str(s);
    });
    register_native("strpadr", [](std::vector<QValue> args) -> QValue {
        if (args.size() < 2) return args.empty() ? QValue::from_str("") : QValue::from_str(args[0].to_string());
        std::string s = args[0].to_string();
        usize w = (usize)args[1].int_val;
        char pad = args.size() > 2 ? args[2].to_string()[0] : ' ';
        while (s.size() < w) s += pad;
        return QValue::from_str(s);
    });
    register_native("strtohex", [](std::vector<QValue> args) -> QValue {
        if (args.empty()) return QValue::from_str("");
        char buf[32];
        snprintf(buf, sizeof(buf), "%llx", (unsigned long long)args[0].int_val);
        return QValue::from_str(buf);
    });
    register_native("strfromhex", [](std::vector<QValue> args) -> QValue {
        if (args.empty()) return QValue::from_int(0);
        try { return QValue::from_int((i64)std::stoull(args[0].to_string(), nullptr, 16)); }
        catch(...) { return QValue::nan_val(); }
    });

    // --- file_read ---
    register_native("file_read", [](std::vector<QValue> args) -> QValue {
        if (args.empty()) return QValue::none_val();
        std::ifstream f(args[0].to_string());
        if (!f.is_open()) return QValue::none_val();
        std::string content((std::istreambuf_iterator<char>(f)), {});
        return QValue::from_str(content);
    });
    
    // --- file_write ---
    register_native("file_write", [](std::vector<QValue> args) -> QValue {
        if (args.size() < 2) return QValue::from_bool(false);
        std::ofstream f(args[0].to_string());
        if (!f.is_open()) return QValue::from_bool(false);
        f << args[1].to_string();
        return QValue::from_bool(true);
    });
    
    // --- math ops as callables ---
    auto lp_ref = &logic_;
    register_native("sin",   [lp_ref](std::vector<QValue> a) { return a.empty() ? QValue::nan_val() : lp_ref->eval_sin(a[0]); });
    register_native("cos",   [lp_ref](std::vector<QValue> a) { return a.empty() ? QValue::nan_val() : lp_ref->eval_cos(a[0]); });
    register_native("tan",   [lp_ref](std::vector<QValue> a) { return a.empty() ? QValue::nan_val() : lp_ref->eval_tan(a[0]); });
    register_native("log",   [lp_ref](std::vector<QValue> a) { return a.empty() ? QValue::nan_val() : lp_ref->eval_log(a[0]); });
    register_native("exp",   [lp_ref](std::vector<QValue> a) { return a.empty() ? QValue::nan_val() : lp_ref->eval_exp(a[0]); });
    register_native("pow",   [lp_ref](std::vector<QValue> a) { return a.size()<2 ? QValue::nan_val() : lp_ref->eval_pow(a[0],a[1]); });
    register_native("floor", [lp_ref](std::vector<QValue> a) { return a.empty() ? QValue::nan_val() : lp_ref->eval_floor(a[0]); });
    register_native("ceil",  [lp_ref](std::vector<QValue> a) { return a.empty() ? QValue::nan_val() : lp_ref->eval_ceil(a[0]); });
    register_native("round", [lp_ref](std::vector<QValue> a) { return a.empty() ? QValue::nan_val() : lp_ref->eval_round(a[0]); });
    // v1.2: additional math functions (also aliased as cpp_include cmath names)
    register_native("log2",  [](std::vector<QValue> a) {
        if (a.empty()) return QValue::nan_val();
        double v = (a[0].kind==QValueKind::QVK_INT) ? (double)a[0].int_val : a[0].float_val;
        return QValue::from_float(std::log2(v));
    });
    register_native("log10", [](std::vector<QValue> a) {
        if (a.empty()) return QValue::nan_val();
        double v = (a[0].kind==QValueKind::QVK_INT) ? (double)a[0].int_val : a[0].float_val;
        return QValue::from_float(std::log10(v));
    });
    register_native("hypot", [](std::vector<QValue> a) {
        if (a.size() < 2) return QValue::nan_val();
        double x = (a[0].kind==QValueKind::QVK_INT) ? (double)a[0].int_val : a[0].float_val;
        double y = (a[1].kind==QValueKind::QVK_INT) ? (double)a[1].int_val : a[1].float_val;
        return QValue::from_float(std::hypot(x, y));
    });
    register_native("atan2", [](std::vector<QValue> a) {
        if (a.size() < 2) return QValue::nan_val();
        double y = (a[0].kind==QValueKind::QVK_INT) ? (double)a[0].int_val : a[0].float_val;
        double x = (a[1].kind==QValueKind::QVK_INT) ? (double)a[1].int_val : a[1].float_val;
        return QValue::from_float(std::atan2(y, x));
    });
    register_native("fmod", [](std::vector<QValue> a) {
        if (a.size() < 2) return QValue::nan_val();
        double x = (a[0].kind==QValueKind::QVK_INT) ? (double)a[0].int_val : a[0].float_val;
        double y = (a[1].kind==QValueKind::QVK_INT) ? (double)a[1].int_val : a[1].float_val;
        return QValue::from_float(std::fmod(x, y));
    });
    register_native("fabs", [](std::vector<QValue> a) {
        if (a.empty()) return QValue::nan_val();
        double v = (a[0].kind==QValueKind::QVK_INT) ? (double)a[0].int_val : a[0].float_val;
        return QValue::from_float(std::fabs(v));
    });
    register_native("atan", [](std::vector<QValue> a) {
        if (a.empty()) return QValue::nan_val();
        double v = (a[0].kind==QValueKind::QVK_INT) ? (double)a[0].int_val : a[0].float_val;
        return QValue::from_float(std::atan(v));
    });
    register_native("asin", [](std::vector<QValue> a) {
        if (a.empty()) return QValue::nan_val();
        double v = (a[0].kind==QValueKind::QVK_INT) ? (double)a[0].int_val : a[0].float_val;
        return QValue::from_float(std::asin(v));
    });
    register_native("acos", [](std::vector<QValue> a) {
        if (a.empty()) return QValue::nan_val();
        double v = (a[0].kind==QValueKind::QVK_INT) ? (double)a[0].int_val : a[0].float_val;
        return QValue::from_float(std::acos(v));
    });
    // Also register with cpp_ prefix for cpp_include cmath alias path
    register_native("cpp_sin",   native_fns_["sin"]);
    register_native("cpp_cos",   native_fns_["cos"]);
    register_native("cpp_tan",   native_fns_["tan"]);
    register_native("cpp_sqrt",  native_fns_["sqrt"]);
    register_native("cpp_pow",   native_fns_["pow"]);
    register_native("cpp_abs",   native_fns_["abs"]);
    register_native("cpp_exp",   native_fns_["exp"]);
    register_native("cpp_log",   native_fns_["log"]);
    register_native("cpp_log2",  native_fns_["log2"]);
    register_native("cpp_log10", native_fns_["log10"]);
    register_native("cpp_floor", native_fns_["floor"]);
    register_native("cpp_ceil",  native_fns_["ceil"]);
    register_native("cpp_round", native_fns_["round"]);
    register_native("cpp_fabs",  native_fns_["fabs"]);
    register_native("cpp_hypot", native_fns_["hypot"]);
    register_native("cpp_atan2", native_fns_["atan2"]);
    register_native("cpp_fmod",  native_fns_["fmod"]);
    register_native("sum",   [lp_ref](std::vector<QValue> a) {
        if (a.empty()) return QValue::from_int(0);
        if (a[0].kind == QValueKind::QVK_ARRAY) return lp_ref->eval_sum(a[0].array_val);
        return lp_ref->eval_sum(a);
    });
    register_native("avg",   [lp_ref](std::vector<QValue> a) {
        if (a.empty()) return QValue::nan_val();
        if (a[0].kind == QValueKind::QVK_ARRAY) return lp_ref->eval_avg(a[0].array_val);
        return lp_ref->eval_avg(a);
    });
    register_native("factorial", [lp_ref](std::vector<QValue> a) { return a.empty() ? QValue::nan_val() : lp_ref->eval_factorial(a[0]); });
    register_native("gcd",       [lp_ref](std::vector<QValue> a) { return a.size()<2 ? QValue::nan_val() : lp_ref->eval_gcd(a[0],a[1]); });
    register_native("lcm",       [lp_ref](std::vector<QValue> a) { return a.size()<2 ? QValue::nan_val() : lp_ref->eval_lcm(a[0],a[1]); });
    register_native("prime",     [lp_ref](std::vector<QValue> a) { return a.empty() ? QValue::from_bool(false) : lp_ref->eval_prime(a[0]); });
    register_native("clamp",     [lp_ref](std::vector<QValue> a) { return a.size()<3 ? QValue::nan_val() : lp_ref->eval_clamp(a[0],a[1],a[2]); });
    register_native("lerp",      [lp_ref](std::vector<QValue> a) { return a.size()<3 ? QValue::nan_val() : lp_ref->eval_lerp(a[0],a[1],a[2]); });
    register_native("stddev",    [lp_ref](std::vector<QValue> a) {
        if (a.empty()) return QValue::nan_val();
        if (a[0].kind == QValueKind::QVK_ARRAY) return lp_ref->eval_stddev(a[0].array_val);
        return lp_ref->eval_stddev(a);
    });

    // =====================================================================
    //  v1.2 FIX: cpp_include Header Function Registry
    //  Bug: cpp_include cmath/vector/etc. did not register their functions —
    //       functions were unknown at runtime even after cpp_include.
    //  Fix: Pre-register all common C++ header functions. When cpp_include
    //       is called, the __cpp_include_resolve__ function aliases them
    //       to their bare names (sin, cos, etc.) so cpp_call works.
    //  Additionally: aliases are registered both with cpp_ prefix and bare.
    // =====================================================================

    // --- Qualified C++ header functions (cmath) ---
    register_native("cpp::cmath::sin",   [lp_ref](std::vector<QValue> a) { return a.empty()?QValue::nan_val():lp_ref->eval_sin(a[0]); });
    register_native("cpp::cmath::cos",   [lp_ref](std::vector<QValue> a) { return a.empty()?QValue::nan_val():lp_ref->eval_cos(a[0]); });
    register_native("cpp::cmath::tan",   [lp_ref](std::vector<QValue> a) { return a.empty()?QValue::nan_val():lp_ref->eval_tan(a[0]); });
    register_native("cpp::cmath::sqrt",  [lp_ref](std::vector<QValue> a) { return a.empty()?QValue::nan_val():lp_ref->eval_sqrt(a[0]); });
    register_native("cpp::cmath::pow",   [lp_ref](std::vector<QValue> a) { return a.size()<2?QValue::nan_val():lp_ref->eval_pow(a[0],a[1]); });
    register_native("cpp::cmath::abs",   [lp_ref](std::vector<QValue> a) { return a.empty()?QValue::nan_val():lp_ref->eval_abs(a[0]); });
    register_native("cpp::cmath::exp",   [lp_ref](std::vector<QValue> a) { return a.empty()?QValue::nan_val():lp_ref->eval_exp(a[0]); });
    register_native("cpp::cmath::log",   [lp_ref](std::vector<QValue> a) { return a.empty()?QValue::nan_val():lp_ref->eval_log(a[0]); });
    register_native("cpp::cmath::log2",  [lp_ref](std::vector<QValue> a) { return a.empty()?QValue::nan_val():lp_ref->eval_log2(a[0]); });
    register_native("cpp::cmath::log10", [lp_ref](std::vector<QValue> a) { return a.empty()?QValue::nan_val():lp_ref->eval_log10(a[0]); });
    register_native("cpp::cmath::floor", [lp_ref](std::vector<QValue> a) { return a.empty()?QValue::nan_val():lp_ref->eval_floor(a[0]); });
    register_native("cpp::cmath::ceil",  [lp_ref](std::vector<QValue> a) { return a.empty()?QValue::nan_val():lp_ref->eval_ceil(a[0]); });
    register_native("cpp::cmath::round", [lp_ref](std::vector<QValue> a) { return a.empty()?QValue::nan_val():lp_ref->eval_round(a[0]); });
    register_native("cpp::cmath::hypot", [lp_ref](std::vector<QValue> a) { return a.size()<2?QValue::nan_val():lp_ref->eval_hypot(a[0],a[1]); });
    register_native("cpp::cmath::atan2", [lp_ref](std::vector<QValue> a) { return a.size()<2?QValue::nan_val():lp_ref->eval_atan2(a[0],a[1]); });
    register_native("cpp::cmath::fmod",  [lp_ref](std::vector<QValue> a) { return a.size()<2?QValue::nan_val():lp_ref->eval_mod(a[0],a[1]); });

    // --- cpp_include resolver (called by runtime when cpp_include is used) ---
    // Maps the included header to its set of native functions and aliases them
    register_native("__cpp_include_resolve__", [this](std::vector<QValue> args) -> QValue {
        if (args.empty() || args[0].kind != QValueKind::QVK_STRING) return QValue::none_val();
        const std::string& hdr = args[0].str_val;
        static const std::unordered_map<std::string, std::vector<std::string>> HDR_FNS = {
            {"cmath",     {"sin","cos","tan","sqrt","pow","abs","exp","log","log2","log10",
                            "floor","ceil","round","hypot","atan2","fmod"}},
            {"cstdlib",   {"abs"}},
            {"algorithm", {}},
            {"numeric",   {}},
            {"vector",    {}},
            {"string",    {}},
            {"iostream",  {}},
            {"fstream",   {}},
            {"chrono",    {}},
            {"atomic",    {}},
            {"thread",    {}},
            {"mutex",     {}},
        };
        auto it = HDR_FNS.find(hdr);
        int alias_count = 0;
        if (it != HDR_FNS.end()) {
            std::string ns_prefix = "cpp::" + hdr + "::";
            for (const auto& fn : it->second) {
                std::string qualified = ns_prefix + fn;
                auto qit = native_fns_.find(qualified);
                if (qit != native_fns_.end()) {
                    // Alias to bare name AND cpp_<name> prefix
                    if (native_fns_.find(fn) == native_fns_.end()) {
                        native_fns_[fn] = qit->second;
                        ++alias_count;
                    }
                    native_fns_["cpp_" + fn] = qit->second;
                }
            }
        }
        return QValue::from_bool(true);
    });

    // v1.2: Also register OP_IMPORT handler for cpp_include
    // When NK_CPP_INCLUDE is compiled, it emits OP_IMPORT with the header name
    // The OP_IMPORT handler (in execute_one) calls __cpp_include_resolve__
    // This was the missing link — now the resolver gets called automatically.

}


// ============================================================
//  STEP (single instruction for debugger)
// ============================================================
QResult<bool> ASTRunner::step(const BytecodeModule& mod) {
    if (ip_ >= (u32)mod.code.size())
        return QResult<bool>(false);
    mod_ = &mod;
    const Instruction& instr = mod.code[ip_++];
    bool ok = execute_one(instr);
    if (!ok || error_flag_)
        return QResult<bool>(last_error_);
    return QResult<bool>(true);
}

} // namespace quartz
