#include "../include/compiler/quartz_types.hpp"
#include "../include/compiler/lexer.hpp"
#include "../include/compiler/parser.hpp"
#include "../include/compiler/codegen.hpp"
#include "../include/runtime/ast_runner.hpp"
#include "../include/memory/memory_manager.hpp"
#include "../include/logic/logic_processor.hpp"

#include <cstdio>
#include <chrono>
#include <fstream>
#include <string>
#include <vector>
#include <cstring>

using namespace quartz;

// ============================================================
//  Test result tracking
// ============================================================
struct TestResult {
    std::string name;
    bool        passed;
    f64         compile_ms;
    f64         run_ms;
    u64         instructions;
    std::string error_msg;
};

static std::string read_file(const char* path) {
    std::ifstream f(path);
    if (!f.is_open()) return "";
    return std::string((std::istreambuf_iterator<char>(f)), {});
}

// ============================================================
//  Run one test
// ============================================================
static TestResult run_test(const char* name, const char* filepath) {
    using Clock = std::chrono::high_resolution_clock;
    TestResult res;
    res.name = name;
    res.passed = false;

    std::string src = read_file(filepath);
    if (src.empty()) {
        res.error_msg = "File not found";
        return res;
    }

    // Compile
    auto tc0 = Clock::now();
    Lexer   lexer(src, filepath);
    auto    tokens = lexer.tokenize();
    if (lexer.has_errors()) {
        res.error_msg = lexer.errors().front().format();
        return res;
    }

    Parser parser(std::move(tokens));
    auto   ast = parser.parse();
    if (parser.has_errors()) {
        res.error_msg = parser.errors().front().format();
        return res;
    }

    CodeGen cg;
    auto    mod_res = cg.generate(ast.get(), name);
    auto tc1 = Clock::now();
    res.compile_ms = std::chrono::duration<f64, std::milli>(tc1 - tc0).count();

    if (!mod_res) {
        res.error_msg = mod_res.error.format();
        return res;
    }

    // Run
    ASTRunner runner;
    auto tr0 = Clock::now();
    auto run_result = runner.run(*mod_res);
    auto tr1 = Clock::now();
    res.run_ms      = std::chrono::duration<f64, std::milli>(tr1 - tr0).count();
    res.instructions = runner.instructions_executed();

    if (!run_result) {
        res.error_msg = run_result.error.format();
        return res;
    }

    res.passed = true;
    return res;
}

// ============================================================
//  Unit tests for logic processor
// ============================================================
static int run_unit_tests() {
    int pass = 0, fail = 0;
    auto& lp = LogicProcessor::instance();
    
    auto check = [&](const char* test, bool cond) {
        if (cond) { printf("  [PASS] %s\n", test); ++pass; }
        else       { printf("  [FAIL] %s\n", test); ++fail; }
    };
    
    printf("\n=== Unit Tests: LogicProcessor ===\n");
    
    // Integer arithmetic
    auto r1 = lp.eval_add(QValue::from_int(10), QValue::from_int(20));
    check("add int 10+20=30", r1.kind==QValueKind::QVK_INT && r1.int_val==30);
    
    auto r2 = lp.eval_mul(QValue::from_int(7), QValue::from_int(8));
    check("mul int 7*8=56", r2.kind==QValueKind::QVK_INT && r2.int_val==56);
    
    auto r3 = lp.eval_div(QValue::from_int(100), QValue::from_int(4));
    check("div int 100/4=25", r3.kind==QValueKind::QVK_INT && r3.int_val==25);
    
    auto r4 = lp.eval_mod(QValue::from_int(17), QValue::from_int(5));
    check("mod int 17%5=2", r4.kind==QValueKind::QVK_INT && r4.int_val==2);
    
    // Float arithmetic
    auto r5 = lp.eval_add(QValue::from_float(1.5), QValue::from_float(2.5));
    check("add float 1.5+2.5=4.0", std::fabs(r5.float_val-4.0)<1e-10);
    
    // Division → float promotion
    auto r6 = lp.eval_div(QValue::from_int(1), QValue::from_int(3));
    check("div int promotes 1/3≈0.333", r6.kind==QValueKind::QVK_FLOAT);
    
    // Divide by zero → NaN
    auto r7 = lp.eval_div(QValue::from_int(5), QValue::from_int(0));
    check("div by zero = NaN", r7.kind==QValueKind::QVK_NAN);
    
    // Pow
    auto r8 = lp.eval_pow(QValue::from_float(2.0), QValue::from_float(10.0));
    check("pow 2^10=1024", std::fabs(r8.float_val-1024.0)<1e-6);
    
    // Math functions
    auto r9  = lp.eval_sqrt(QValue::from_float(144.0));
    check("sqrt(144)=12", std::fabs(r9.float_val-12.0)<1e-10);
    
    auto r10 = lp.eval_abs(QValue::from_int(-42));
    check("abs(-42)=42", r10.int_val==42);
    
    auto r11 = lp.eval_floor(QValue::from_float(3.9));
    check("floor(3.9)=3", r11.int_val==3);
    
    auto r12 = lp.eval_ceil(QValue::from_float(3.1));
    check("ceil(3.1)=4", r12.int_val==4);
    
    auto r13 = lp.eval_round(QValue::from_float(2.5));
    check("round(2.5)=3", r13.int_val==3);
    
    // Trig
    auto r14 = lp.eval_sin(QValue::from_float(0.0));
    check("sin(0)=0", std::fabs(r14.float_val)<1e-10);
    
    auto r15 = lp.eval_cos(QValue::from_float(0.0));
    check("cos(0)=1", std::fabs(r15.float_val-1.0)<1e-10);
    
    // Log
    auto r16 = lp.eval_log(QValue::from_float(2.718281828459045));
    check("log(e)≈1", std::fabs(r16.float_val-1.0)<1e-10);
    
    // Comparison
    auto r17 = lp.eval_eq(QValue::from_int(5), QValue::from_int(5));
    check("5==5 true", r17.bool_val==true);
    
    auto r18 = lp.eval_lt(QValue::from_int(3), QValue::from_int(5));
    check("3<5 true", r18.bool_val==true);
    
    auto r19 = lp.eval_gt(QValue::from_int(10), QValue::from_int(5));
    check("10>5 true", r19.bool_val==true);
    
    // Logical
    auto r20 = lp.eval_and(QValue::from_bool(true), QValue::from_bool(false));
    check("true && false = false", r20.bool_val==false);
    
    auto r21 = lp.eval_or(QValue::from_bool(false), QValue::from_bool(true));
    check("false || true = true", r21.bool_val==true);
    
    auto r22 = lp.eval_not(QValue::from_bool(true));
    check("!true = false", r22.bool_val==false);
    
    // GCD / LCM
    auto r23 = lp.eval_gcd(QValue::from_int(48), QValue::from_int(18));
    check("gcd(48,18)=6", r23.int_val==6);
    
    auto r24 = lp.eval_lcm(QValue::from_int(4), QValue::from_int(6));
    check("lcm(4,6)=12", r24.int_val==12);
    
    // Factorial
    auto r25 = lp.eval_factorial(QValue::from_int(10));
    check("factorial(10)=3628800", r25.int_val==3628800);
    
    // Prime
    auto r26 = lp.eval_prime(QValue::from_int(97));
    check("prime(97)=true", r26.bool_val==true);
    auto r27 = lp.eval_prime(QValue::from_int(100));
    check("prime(100)=false", r27.bool_val==false);
    
    // Bitwise
    auto r28 = lp.eval_bit_and(QValue::from_int(0b1010), QValue::from_int(0b1100));
    check("0b1010 & 0b1100 = 0b1000=8", r28.int_val==8);
    
    auto r29 = lp.eval_bit_or(QValue::from_int(0b1010), QValue::from_int(0b1100));
    check("0b1010 | 0b1100 = 0b1110=14", r29.int_val==14);
    
    auto r30 = lp.eval_lshift(QValue::from_int(1), QValue::from_int(8));
    check("1 << 8 = 256", r30.int_val==256);
    
    // Statistical
    std::vector<QValue> stat_data = {
        QValue::from_float(2.0), QValue::from_float(4.0),
        QValue::from_float(4.0), QValue::from_float(4.0),
        QValue::from_float(5.0), QValue::from_float(5.0),
        QValue::from_float(7.0), QValue::from_float(9.0)
    };
    auto r31 = lp.eval_avg(stat_data);
    check("avg([2,4,4,4,5,5,7,9])=5.0", std::fabs(r31.float_val-5.0)<1e-10);
    
    auto r32 = lp.eval_stddev(stat_data);
    // Sample stddev (n-1) of [2,4,4,4,5,5,7,9] = 2.138...; population = 2.0
    check("stddev≈2.138 (sample)", std::fabs(r32.float_val-2.138)<0.01);
    
    // Clamp / Lerp
    auto r33 = lp.eval_clamp(QValue::from_float(15.0), QValue::from_float(0.0), QValue::from_float(10.0));
    check("clamp(15,0,10)=10", std::fabs(r33.float_val-10.0)<1e-10);
    
    auto r34 = lp.eval_lerp(QValue::from_float(0.0), QValue::from_float(100.0), QValue::from_float(0.5));
    check("lerp(0,100,0.5)=50", std::fabs(r34.float_val-50.0)<1e-10);
    
    // Expression evaluator
    auto r35 = lp.eval_expression("2+3*4");
    check("eval '2+3*4'=14", r35.kind==QValueKind::QVK_INT && r35.int_val==14);
    
    auto r36 = lp.eval_expression("(10+5)*2");
    check("eval '(10+5)*2'=30", r36.kind==QValueKind::QVK_INT && r36.int_val==30);
    
    auto r37 = lp.eval_expression("1.0/3.0");
    check("eval '1.0/3.0'≈0.333", r37.float_val > 0.333 && r37.float_val < 0.334);
    
    // String operations (via QValue)
    auto s1 = QValue::from_str("hello");
    auto s2 = QValue::from_str(" world");
    auto r38 = lp.eval_add(s1, s2);
    check("str concat 'hello'+'world'", r38.str_val=="hello world");
    
    printf("\n  Unit: %d passed, %d failed\n", pass, fail);
    return pass;
}

// ============================================================
//  Memory leak test
// ============================================================
static void test_memory_no_leak() {
    printf("\n=== Memory Leak Test ===\n");
    auto& mm = MemoryManager::instance();
    
    // Allocate/free cycles
    for (int i = 0; i < 1000; ++i) {
        void* p8   = mm.alloc(8);   mm.free_mem(p8,   8);
        void* p16  = mm.alloc(16);  mm.free_mem(p16,  16);
        void* p32  = mm.alloc(32);  mm.free_mem(p32,  32);
        void* p64  = mm.alloc(64);  mm.free_mem(p64,  64);
        void* p128 = mm.alloc(128); mm.free_mem(p128, 128);
        void* p256 = mm.alloc(256); mm.free_mem(p256, 256);
    }
    
    // Large alloc
    for (int i = 0; i < 100; ++i) {
        void* p = mm.alloc(1024);
        mm.free_mem(p, 1024);
    }
    
    bool ok = !mm.has_leak();
    printf("  Memory leak check: %s\n", ok ? "PASS (no leak)" : "FAIL (leak detected!)");
    if (!ok) mm.print_stats();
}

// ============================================================
//  SIMD bench
// ============================================================
static void test_simd_bench() {
    printf("\n=== SIMD Benchmark ===\n");
    auto& lp = LogicProcessor::instance();
    
    const usize N = 1000000;
    std::vector<f64> a(N), b(N), out(N);
    
    for (usize i = 0; i < N; ++i) {
        a[i] = (f64)i * 0.001;
        b[i] = (f64)(N - i) * 0.001;
    }
    
    using Clock = std::chrono::high_resolution_clock;
    
    // SIMD add
    auto t0 = Clock::now();
    lp.simd_add_f64(a.data(), b.data(), out.data(), N);
    auto t1 = Clock::now();
    f64 add_ms = std::chrono::duration<f64, std::milli>(t1-t0).count();
    
    // Verify
    bool ok = std::fabs(out[0] - (a[0]+b[0])) < 1e-10 &&
              std::fabs(out[N-1] - (a[N-1]+b[N-1])) < 1e-10;
    
    printf("  SIMD add %zu f64: %.3f ms | %s\n", N, add_ms, ok?"PASS":"FAIL");
    
    // SIMD mul
    auto t2 = Clock::now();
    lp.simd_mul_f64(a.data(), b.data(), out.data(), N);
    auto t3 = Clock::now();
    f64 mul_ms = std::chrono::duration<f64, std::milli>(t3-t2).count();
    printf("  SIMD mul %zu f64: %.3f ms\n", N, mul_ms);
    
    // SIMD dot
    f64 dot_result = 0.0;
    auto t4 = Clock::now();
    lp.simd_dot_f64(a.data(), b.data(), &dot_result, N);
    auto t5 = Clock::now();
    f64 dot_ms = std::chrono::duration<f64, std::milli>(t5-t4).count();
    printf("  SIMD dot %zu f64: %.3f ms | dot≈%.2f\n", N, dot_ms, dot_result);
    
    // SIMD ReLU
    auto t6 = Clock::now();
    lp.simd_relu_f64(a.data(), out.data(), N);
    auto t7 = Clock::now();
    f64 relu_ms = std::chrono::duration<f64, std::milli>(t7-t6).count();
    printf("  SIMD relu %zu f64: %.3f ms\n", N, relu_ms);
    
    f64 total = (N / add_ms) / 1e6;
    printf("  Throughput add: %.2f B ops/sec\n", total);
}

// ============================================================
//  Main test runner
// ============================================================
int main(int argc, char* argv[]) {
    printf("╔══════════════════════════════════════════════╗\n");
    printf("║      QUARTZ LANGUAGE TEST SUITE v1.0.0      ║\n");
    printf("║       Architecture: %-23s ║\n", QUARTZ_ARCH_NAME);
    printf("╚══════════════════════════════════════════════╝\n\n");
    
    // Unit tests first
    int unit_pass = run_unit_tests();
    
    // Memory leak test
    test_memory_no_leak();
    
    // SIMD bench
    test_simd_bench();
    
    // 19 integration programs (v1.3: added qh_header test)
    struct ProgramDef { const char* name; const char* path; };
    ProgramDef programs[] = {
        {"01_hello_world",     "tests/programs/01_hello_world.qua"},
        {"02_arithmetic",      "tests/programs/02_arithmetic.qua"},
        {"03_logic_control",   "tests/programs/03_logic_control.qua"},
        {"04_loops",           "tests/programs/04_loops.qua"},
        {"05_functions",       "tests/programs/05_functions.qua"},
        {"06_arrays",          "tests/programs/06_arrays.qua"},
        {"07_strings",         "tests/programs/07_strings.qua"},
        {"08_math_complex",    "tests/programs/08_math_complex.qua"},
        {"09_file_io",         "tests/programs/09_file_io.qua"},
        {"10_cpu_memory",      "tests/programs/10_cpu_memory.qua"},
        {"11_ai_ml",           "tests/programs/11_ai_ml.qua"},
        {"12_game",            "tests/programs/12_game.qua"},
        {"13_speed",           "tests/programs/13_speed.qua"},
        {"14_simulation",      "tests/programs/14_simulation.qua"},
        {"15_app",             "tests/programs/15_app.qua"},
        {"16_tools",           "tests/programs/16_tools.qua"},
        {"17_software",        "tests/programs/17_software.qua"},
        {"18_full_integration","tests/programs/18_full_integration.qua"},
        {"19_qh_header",       "tests/programs/19_qh_header.qua"},   // v1.3
        {"20_api_keywords",    "tests/programs/20_api_keywords.qua"}, // v1.3.1
        {"21_cpp_full",        "tests/programs/21_cpp_full.qua"},      // v1.3.1
    };
    
    printf("\n=== Integration Tests (21 Programs) ===\n");
    
    std::vector<TestResult> results;
    int passed = 0, failed = 0;
    f64 total_run_ms = 0.0;
    u64 total_instr = 0;
    
    for (auto& prog : programs) {
        printf("  Running: %-30s ... ", prog.name);
        fflush(stdout);
        auto res = run_test(prog.name, prog.path);
        results.push_back(res);
        
        if (res.passed) {
            printf("PASS  (compile: %.2fms, run: %.3fms, instr: %llu)\n",
                   res.compile_ms, res.run_ms,
                   (unsigned long long)res.instructions);
            ++passed;
        } else {
            printf("FAIL\n    Error: %s\n", res.error_msg.c_str());
            ++failed;
        }
        total_run_ms += res.run_ms;
        total_instr  += res.instructions;
    }
    
    // ---- Summary ----
    printf("\n");
    printf("╔═══════════════════════════════════════════════╗\n");
    printf("║              TEST SUITE SUMMARY               ║\n");
    printf("╠═══════════════════════════════════════════════╣\n");
    printf("║  Unit tests:        %-25d  ║\n", unit_pass);
    printf("║  Integration PASS:  %-25d  ║\n", passed);
    printf("║  Integration FAIL:  %-25d  ║\n", failed);
    printf("║  Total programs:    %-25d  ║\n", (int)(sizeof(programs)/sizeof(programs[0])));
    printf("╠═══════════════════════════════════════════════╣\n");
    printf("║  Total run time:    %-20.3f ms  ║\n", total_run_ms);
    printf("║  Total instructions:%-25llu  ║\n", (unsigned long long)total_instr);
    if (total_run_ms > 0)
        printf("║  Throughput:        %-15.2f M instr/s  ║\n",
               (total_instr / total_run_ms) / 1000.0);
    printf("╠═══════════════════════════════════════════════╣\n");
    
    // Memory
    auto& mm = MemoryManager::instance();
    printf("║  Memory leak:       %-25s  ║\n", mm.has_leak() ? "YES (FAIL)" : "No (OK)");
    printf("║  Peak memory:       %-20.2f MB  ║\n",
           (double)mm.peak_usage() / (1024.0*1024.0));
    
    // Logic processor stats
    auto& lp = LogicProcessor::instance();
    printf("║  Logic ops total:   %-25llu  ║\n", (unsigned long long)lp.total_ops());
    printf("║  Avg logic latency: %-20.4f µs  ║\n", lp.avg_eval_us());
    
    printf("╠═══════════════════════════════════════════════╣\n");
    bool all_ok = (failed == 0) && !mm.has_leak();
    printf("║  RESULT: %-38s  ║\n", all_ok ? "✓ ALL TESTS PASSED" : "✗ SOME TESTS FAILED");
    printf("╚═══════════════════════════════════════════════╝\n");
    
    return all_ok ? 0 : 1;
}
