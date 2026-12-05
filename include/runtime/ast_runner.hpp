#pragma once
#ifndef QUARTZ_AST_RUNNER_HPP
#define QUARTZ_AST_RUNNER_HPP

#include "../compiler/quartz_types.hpp"
#include "../memory/memory_manager.hpp"
#include "../logic/logic_processor.hpp"
#include <unordered_map>
#include <stack>
#include <functional>
#include <chrono>
#include <atomic>
#include <thread>

namespace quartz {

// ============================================================
//  CALL FRAME
// ============================================================
struct CallFrame {
    u32                                   return_ip;
    std::unordered_map<std::string, u32>  locals;   // name → const index
    std::vector<QValue>                   local_values;
    std::string                           func_name;
    u32                                   base_stack_ptr;
    QValue                                this_obj;  // v1.2 OOP
    bool                                  is_ctor = false;  // v1.2 constructor flag
};

// ============================================================
//  DATA PROCESSOR
//  Processes up to 3 million data items per second
// ============================================================
class DataProcessor {
public:
    explicit DataProcessor(usize capacity = 1024 * 1024)
        : capacity_(capacity) {}
    
    // Bulk operations
    void   push_batch(const std::vector<QValue>& items);
    QValue reduce_sum();
    QValue reduce_avg();
    QValue reduce_max();
    QValue reduce_min();
    std::vector<QValue> filter(std::function<bool(const QValue&)> pred);
    std::vector<QValue> map_fn(std::function<QValue(const QValue&)> fn);
    void   sort_data(bool ascending = true);
    usize  size() const { return data_.size(); }
    void   clear()      { data_.clear(); }
    const  std::vector<QValue>& data() const { return data_; }
    
    // Throughput stat (items/second)
    f64 throughput() const;

private:
    std::vector<QValue> data_;
    usize               capacity_;
    u64                 items_processed_ = 0;
    std::chrono::high_resolution_clock::time_point start_time_;
};

// ============================================================
//  NATIVE FUNCTION TABLE
// ============================================================
using NativeFn = std::function<QValue(std::vector<QValue>)>;

// ============================================================
//  AST RUNNER
//  - Executes BytecodeModule at speed
//  - Simple ops: target ~0.8ms
//  - Complex ops: target ~1ms
// ============================================================
class ASTRunner {
public:
    explicit ASTRunner();
    ~ASTRunner();
    
    // Load and run a module
    QResult<QValue>  run(const BytecodeModule& mod);
    QResult<QValue>  run_function(const BytecodeModule& mod,
                                  const std::string& func_name,
                                  std::vector<QValue> args);
    
    // Single-step (for debugging)
    QResult<bool>    step(const BytecodeModule& mod);
    
    // Register native functions (C++ interop)
    void register_native(const std::string& name, NativeFn fn);
    
    // Data processor access
    DataProcessor& data_processor() { return data_proc_; }
    
    // Statistics
    u64  instructions_executed() const { return instr_count_.load(std::memory_order_relaxed); }
    f64  last_run_ms()           const { return last_run_ms_; }
    
    // Reset state
    void reset();

private:
    // Execution state
    std::vector<QValue>     stack_;        // value stack
    u32                     sp_   = 0;     // stack pointer
    u32                     ip_   = 0;     // instruction pointer
    std::vector<CallFrame>  frames_;       // call stack
    
    // Global scope
    std::unordered_map<std::string, QValue>   globals_;
    std::unordered_map<std::string, NativeFn> native_fns_;
    
    // Sub-systems
    LogicProcessor&  logic_;
    MemoryManager&   mem_;
    DataProcessor    data_proc_;
    
    // Hardware Director access (function pointer, resolved at startup)
    void* hw_director_ = nullptr;
    
    // Stats
    std::atomic<u64> instr_count_ {0};
    f64              last_run_ms_ = 0.0;
    
    // Current module pointer (during run)
    const BytecodeModule* mod_ = nullptr;
    
    // Stack helpers
    QZ_INLINE void  push(QValue v);
    QZ_INLINE QValue pop();
    QZ_INLINE QValue& top();
    QZ_INLINE QValue& peek(usize off = 1);
    
    // Error
    bool      error_flag_ = false;
    QError    last_error_;
    void      set_error(QErrorKind k, const std::string& msg);

    // v1.2 — Graphic Renderer Bridge
    std::string gfx_renderer_name_;

    // v1.2 — Object instance field storage (obj_id::field → value)
    std::unordered_map<std::string, QValue> obj_fields_;

    // v1.2 — Pending class field name (set by CLASS_FIELD, consumed by next PUSH_*)
    std::string pending_field_;

    // v1.2 — Pending new object (set by CLASS_NEW when calling init, pushed by RET)
    QValue pending_new_obj_;


    // v1.2 — Class registry
    struct ClassDef {
        std::string              name;
        std::string              base;
        std::vector<std::string> methods;
        std::vector<std::string> fields;
    };
    std::unordered_map<std::string, ClassDef> class_registry_;

    // v1.2 — Inline C++ snippet registry
    using CppSnippetFn = std::function<QValue(ASTRunner&)>;
    std::unordered_map<std::string, CppSnippetFn> cpp_snippets_;

    // v1.3 — Loaded .qh header modules (path → compiled module)
    std::unordered_map<std::string, BytecodeModule> qh_modules_;
    
    // Execute one instruction — returns false to halt
    QZ_HOT bool execute_one(const Instruction& instr);
    
    // Dispatch table
    using ExecFn = bool (ASTRunner::*)(const Instruction&);
    static ExecFn dispatch_table_[static_cast<u32>(OpCode::OP_MAX) + 1];
    
    // Individual handlers
    bool exec_push_int(const Instruction& i);
    bool exec_push_float(const Instruction& i);
    bool exec_push_str(const Instruction& i);
    bool exec_push_bool(const Instruction& i);
    bool exec_push_nan(const Instruction& i);
    bool exec_push_none(const Instruction& i);
    bool exec_pop(const Instruction& i);
    bool exec_dup(const Instruction& i);
    bool exec_swap(const Instruction& i);
    bool exec_var_decl(const Instruction& i);
    bool exec_var_load(const Instruction& i);
    bool exec_var_store(const Instruction& i);
    bool exec_add(const Instruction& i);
    bool exec_sub(const Instruction& i);
    bool exec_mul(const Instruction& i);
    bool exec_div(const Instruction& i);
    bool exec_mod(const Instruction& i);
    bool exec_pow(const Instruction& i);
    bool exec_neg(const Instruction& i);
    bool exec_abs(const Instruction& i);
    bool exec_sqrt(const Instruction& i);
    bool exec_floor(const Instruction& i);
    bool exec_ceil(const Instruction& i);
    bool exec_round(const Instruction& i);
    bool exec_eq(const Instruction& i);
    bool exec_neq(const Instruction& i);
    bool exec_lt(const Instruction& i);
    bool exec_gt(const Instruction& i);
    bool exec_leq(const Instruction& i);
    bool exec_geq(const Instruction& i);
    bool exec_and(const Instruction& i);
    bool exec_or(const Instruction& i);
    bool exec_not(const Instruction& i);
    bool exec_bit_and(const Instruction& i);
    bool exec_bit_or(const Instruction& i);
    bool exec_bit_xor(const Instruction& i);
    bool exec_bit_not(const Instruction& i);
    bool exec_lshift(const Instruction& i);
    bool exec_rshift(const Instruction& i);
    bool exec_jump(const Instruction& i);
    bool exec_jump_if(const Instruction& i);
    bool exec_jump_if_not(const Instruction& i);
    bool exec_call(const Instruction& i);
    bool exec_return(const Instruction& i);
    bool exec_loop_begin(const Instruction& i);
    bool exec_loop_end(const Instruction& i);
    bool exec_break(const Instruction& i);
    bool exec_continue(const Instruction& i);
    bool exec_print(const Instruction& i);
    bool exec_input(const Instruction& i);
    bool exec_func_def(const Instruction& i);
    bool exec_func_call(const Instruction& i);
    bool exec_native(const Instruction& i);
    bool exec_split(const Instruction& i);
    bool exec_point(const Instruction& i);
    bool exec_save(const Instruction& i);
    bool exec_mov(const Instruction& i);
    bool exec_util(const Instruction& i);
    bool exec_gpu_render(const Instruction& i);
    bool exec_hw_read(const Instruction& i);
    bool exec_hw_write(const Instruction& i);
    bool exec_hw_ioctl(const Instruction& i);
    bool exec_cpu_fence(const Instruction& i);
    bool exec_cpu_rdtsc(const Instruction& i);
    bool exec_cpu_syscall(const Instruction& i);
    bool exec_mem_alloc(const Instruction& i);
    bool exec_mem_free(const Instruction& i);
    bool exec_array_create(const Instruction& i);
    bool exec_array_push(const Instruction& i);
    bool exec_array_pop(const Instruction& i);
    bool exec_array_get(const Instruction& i);
    bool exec_array_set(const Instruction& i);
    bool exec_array_len(const Instruction& i);
    bool exec_map_create(const Instruction& i);
    bool exec_map_get(const Instruction& i);
    bool exec_map_set(const Instruction& i);
    bool exec_file_read(const Instruction& i);
    bool exec_file_write(const Instruction& i);
    bool exec_file_open(const Instruction& i);
    bool exec_file_close(const Instruction& i);
    bool exec_str_len(const Instruction& i);
    bool exec_str_upper(const Instruction& i);
    bool exec_str_lower(const Instruction& i);
    bool exec_str_concat(const Instruction& i);
    bool exec_str_slice(const Instruction& i);
    bool exec_str_format(const Instruction& i);
    bool exec_asm_block(const Instruction& i);
    bool exec_import(const Instruction& i);
    bool exec_using(const Instruction& i);
    bool exec_qh_include(const Instruction& i);  // v1.3: include "header.qh"
    bool exec_cpp_call(const Instruction& i);
    bool exec_ml_forward(const Instruction& i);
    bool exec_halt(const Instruction& i);
    bool exec_nop(const Instruction& i);
    
    // Resolve variable by name in scope chain
    QValue* resolve_var(const std::string& name);
    void    set_var(const std::string& name, QValue v);
    
    // GPU director bridge
    void  gpu_render_call(const std::string& shader, const std::vector<QValue>& args);
    
    // Hardware Director bridge  
    u64   hw_read_reg(u64 addr);
    void  hw_write_reg(u64 addr, u64 val);
    
    // Native stdlib registration
    void register_stdlib();
    
    // Break/continue IP stack (for loops)
    struct LoopBound {
        u32 start_ip;
        u32 end_ip;      // patched at runtime
    };
    std::stack<LoopBound> loop_bounds_;
};

} // namespace quartz

#endif // QUARTZ_AST_RUNNER_HPP
