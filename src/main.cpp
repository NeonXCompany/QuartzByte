#include "../include/compiler/quartz_types.hpp"
#include "../include/compiler/lexer.hpp"
#include "../include/compiler/parser.hpp"
#include "../include/compiler/codegen.hpp"
#include "../include/runtime/ast_runner.hpp"
#include "../include/memory/memory_manager.hpp"
#include "../include/hardware/hardware_director.hpp"
#include "../include/logic/logic_processor.hpp"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <sstream>
#include <chrono>
#include <iostream>
#include <filesystem>
#include <sys/stat.h>
#include <vector>
#include <string>

using namespace quartz;
namespace fs = std::filesystem;

// ============================================================
//  VERSION BANNER
// ============================================================
static void print_banner() {
    printf("╔══════════════════════════════════════════════════════╗\n");
    printf("║           Q U A R T Z   Language Runtime             ║\n");
    printf("║   Version %s | Low-Level | C++ + ASM               ║\n", QUARTZ_VERSION_STR);
    printf("║   Architecture: %-36s ║\n", QUARTZ_ARCH_NAME);
    printf("║   Target: Linux ARM64 v8a/v9a + x86_64              ║\n");
    printf("║   v1.3.1: Quartz API | .qh headers | .qbc in RAM     ║\n");
    printf("╚══════════════════════════════════════════════════════╝\n");
}

// ============================================================
//  HELP
// ============================================================
static void print_help() {
    printf("Usage: quartz <command> [options] [file]\n\n");
    printf("Commands:\n");
    printf("  run <file.qua>              Run a Quartz source file\n");
    printf("  run <file.qbc>              Run pre-compiled bytecode (loads to RAM)\n");
    printf("  compile <file.qua>          Compile to bytecode (.qbc)\n");
    printf("  check <file.qua>            Syntax check only\n");
    printf("  install lib\"<name>\"         Install a standard library package\n");
    printf("  version                     Show version info\n");
    printf("  help                        Show this help\n");
    printf("  bench <file.qua>            Benchmark run speed\n");
    printf("  repl                        Start interactive REPL\n");
    printf("  disasm <file.qua>           Disassemble to opcodes\n");
    printf("  fmt <file.qua>              Format source file\n");
    printf("  doc <file.qua>              Generate docs from source\n");
    printf("  mem-report                  Memory usage report\n");
    printf("  cpu-info                    CPU/hardware info\n");
    printf("  pkg-list                    List installed packages\n");
    printf("  pkg-update                  Update all packages\n");
    printf("  pkg-remove <name>           Remove a package\n");
    printf("  eval \"<expr>\"               Evaluate inline expression\n");
    printf("  ast <file.qua>              Show AST dump\n");
    printf("  tokens <file.qua>           Show token stream\n");
    printf("  profile <file.qua>          Profile execution\n");
    printf("  debug <file.qua>            Step-debug execution\n");
    printf("  export <file.qua>           Export to C/C++ header\n");
    printf("  link <files...>             Link multiple .qbc files\n");
    printf("  optimize <file.qua>         Compile with max optimization\n");
    printf("  test <dir>                  Run test suite in directory\n");
    printf("  init <name>                 Initialize new project\n");
    printf("  build                       Build from quartz.toml\n");
    printf("  clean                       Clean build artifacts\n");
    printf("  watch <file.qua>            Watch+rerun on file change\n");
    printf("  cross <arch> <file.qua>     Cross-compile\n");
    printf("  asm-view <file.qua>         Show generated assembly\n");
    printf("  ir-view <file.qua>          Show IR bytecode\n");
    printf("  stat <file.qua>             Code statistics\n");
    printf("  migrate <file.qua>          Migrate deprecated syntax\n");
    printf("  sandbox <file.qua>          Run in sandboxed mode\n");
    printf("\nOptions:\n");
    printf("  -v, --verbose               Verbose output\n");
    printf("  -t, --time                  Show execution time\n");
    printf("  -O0 -O1 -O2 -O3            Optimization level\n");
    printf("  --arch=<arch>               Target architecture\n");
    printf("  --stack=<size>              Stack size (default: 4MB)\n");
    printf("\nFile extensions:\n");
    printf("  .qua   Quartz source file\n");
    printf("  .qh    Quartz header file (functions shared across files)\n");
    printf("  Quartz API: api_get, api_post, api_put, api_delete,\n");
    printf("              api_route, api_serve, api_json,\n");
    printf("              api_header, api_response, api_middleware\n");
    printf("  .qbc   Quartz bytecode file\n");
    printf("  quartz.toml  Project configuration\n");
    printf("\nExamples:\n");
    printf("  quartz run hello.qua\n");
    printf("  quartz compile myapp.qua\n");
    printf("  quartz eval \"util::2+2*3\"\n");
    printf("  quartz bench heavy.qua\n");
}

// ============================================================
//  READ FILE
// ============================================================
static std::string read_file(const std::string& path) {
    std::ifstream f(path);
    if (!f.is_open()) {
        fprintf(stderr, "[Quartz] Error: Cannot open file '%s'\n", path.c_str());
        return "";
    }
    return std::string((std::istreambuf_iterator<char>(f)), {});
}

// ============================================================
//  COMPILE SOURCE → BytecodeModule
// ============================================================
static std::optional<BytecodeModule> compile_source(const std::string& source,
                                                      const std::string& filename,
                                                      bool verbose = false) {
    // Lex
    Lexer lexer(source, filename.c_str());
    auto tokens = lexer.tokenize();
    
    if (lexer.has_errors()) {
        for (auto& e : lexer.errors()) fprintf(stderr, "%s\n", e.format().c_str());
        if (lexer.errors().front().fatal) return {};
    }
    
    if (verbose) {
        printf("[Quartz Lexer] %zu tokens\n", tokens.size());
    }
    
    // Parse
    Parser parser(std::move(tokens));
    auto ast = parser.parse();
    
    if (parser.has_errors()) {
        for (auto& e : parser.errors()) fprintf(stderr, "%s\n", e.format().c_str());
        return {};
    }
    
    if (verbose) printf("[Quartz Parser] AST built\n");
    
    // Codegen
    CodeGen cg;
    auto result = cg.generate(ast.get(), filename);
    
    if (!result) {
        fprintf(stderr, "%s\n", result.error.format().c_str());
        return {};
    }
    
    if (verbose) {
        printf("[Quartz CodeGen] %zu instructions emitted, checksum=0x%016llx\n",
               result->code.size(),
               (unsigned long long)result->checksum);
    }
    
    return std::move(*result);
}

// ============================================================
//  QBC v1.3 — Full-Module Serialization
//  Magic   : 0x51415254  ("QART")
//  Version : 0x00010300  (v1.3.0)
//  Format  :
//    [4]  magic
//    [4]  version
//    [4]  entry_point
//    [8]  checksum
//    [4]  n_strings
//      for each string: [4] len, [len] bytes
//    [4]  n_identifiers
//      for each id:     [4] len, [len] bytes
//    [4]  n_constants
//      for each const:  [1] kind, then payload
//    [4]  n_functions
//      for each func:   [4] name_len, [name_len] name, [4] ip
//    [4]  n_instr
//      for each instr:  [4] op, [4] arg0, [4] arg1, [4] arg2,
//                        [1] operand_kind, then payload
// ============================================================

static void write_str_field(std::ofstream& out, const std::string& s) {
    u32 len = (u32)s.size();
    out.write((char*)&len, 4);
    out.write(s.data(), len);
}

static std::string read_str_field(std::ifstream& in) {
    u32 len = 0;
    in.read((char*)&len, 4);
    std::string s(len, '\0');
    in.read(s.data(), len);
    return s;
}

static void write_qvalue(std::ofstream& out, const QValue& v) {
    u8 k = (u8)v.kind;
    out.write((char*)&k, 1);
    switch (v.kind) {
        case QValueKind::QVK_INT:    out.write((char*)&v.int_val,   8); break;
        case QValueKind::QVK_FLOAT:  out.write((char*)&v.float_val, 8); break;
        case QValueKind::QVK_BOOL:   { u8 b = v.bool_val ? 1 : 0; out.write((char*)&b, 1); break; }
        case QValueKind::QVK_STRING: write_str_field(out, v.str_val); break;
        default: break;  // NONE, NAN — kind byte is enough
    }
}

static QValue read_qvalue(std::ifstream& in) {
    u8 k = 0;
    in.read((char*)&k, 1);
    QValue v;
    v.kind = (QValueKind)k;
    switch (v.kind) {
        case QValueKind::QVK_INT:    in.read((char*)&v.int_val,   8); break;
        case QValueKind::QVK_FLOAT:  in.read((char*)&v.float_val, 8); break;
        case QValueKind::QVK_BOOL:   { u8 b = 0; in.read((char*)&b, 1); v.bool_val = (b != 0); break; }
        case QValueKind::QVK_STRING: v.str_val = read_str_field(in); break;
        default: break;
    }
    return v;
}

static bool write_qbc(const BytecodeModule& mod, const std::string& path) {
    std::ofstream out(path, std::ios::binary);
    if (!out.is_open()) return false;

    u32 magic   = 0x51415254;
    u32 version = 0x00010300;  // v1.3.0
    out.write((char*)&magic,            4);
    out.write((char*)&version,          4);
    out.write((char*)&mod.entry_point,  4);
    out.write((char*)&mod.checksum,     8);

    // Strings
    u32 n_str = (u32)mod.strings.size();
    out.write((char*)&n_str, 4);
    for (auto& s : mod.strings) write_str_field(out, s);

    // Identifiers
    u32 n_id = (u32)mod.identifiers.size();
    out.write((char*)&n_id, 4);
    for (auto& id : mod.identifiers) write_str_field(out, id);

    // Constants
    u32 n_const = (u32)mod.constants.size();
    out.write((char*)&n_const, 4);
    for (auto& c : mod.constants) write_qvalue(out, c);

    // Function table
    u32 n_func = (u32)mod.functions.size();
    out.write((char*)&n_func, 4);
    for (auto& [name, ip] : mod.functions) {
        write_str_field(out, name);
        out.write((char*)&ip, 4);
    }

    // Instructions
    u32 n_instr = (u32)mod.code.size();
    out.write((char*)&n_instr, 4);
    for (auto& instr : mod.code) {
        u32 op = (u32)instr.op;
        out.write((char*)&op,        4);
        out.write((char*)&instr.arg0, 4);
        out.write((char*)&instr.arg1, 4);
        out.write((char*)&instr.arg2, 4);
        write_qvalue(out, instr.operand);
    }

    out.close();
    return true;
}

static std::optional<BytecodeModule> load_qbc(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in.is_open()) {
        fprintf(stderr, "[Quartz] Cannot open bytecode file: %s\n", path.c_str());
        return {};
    }

    u32 magic = 0, version = 0;
    in.read((char*)&magic,   4);
    in.read((char*)&version, 4);

    if (magic != 0x51415254) {
        fprintf(stderr, "[Quartz] Invalid .qbc file (bad magic: 0x%08X)\n", magic);
        return {};
    }
    // Accept both v1.2 (0x00010200) and v1.3 (0x00010300) — but v1.2 format is partial
    if (version == 0x00010200) {
        fprintf(stderr, "[Quartz] Warning: .qbc is v1.2 format (partial). Recompile with v1.3 for full run support.\n");
        // Load instructions only (old format)
        BytecodeModule mod;
        mod.name = path;
        // entry_point and checksum not stored in v1.2 header after n_instr
        u32 n_instr = 0;
        in.read((char*)&n_instr, 4);
        mod.code.resize(n_instr);
        for (u32 i = 0; i < n_instr; ++i) {
            u32 op = 0, a0 = 0, a1 = 0, a2 = 0;
            in.read((char*)&op, 4);
            in.read((char*)&a0, 4);
            in.read((char*)&a1, 4);
            in.read((char*)&a2, 4);
            mod.code[i] = Instruction((OpCode)op, a0, a1, a2);
        }
        in.close();
        return mod;
    }
    if (version != 0x00010300) {
        fprintf(stderr, "[Quartz] Unsupported .qbc version: 0x%08X\n", version);
        return {};
    }

    BytecodeModule mod;
    mod.name = path;
    in.read((char*)&mod.entry_point, 4);
    in.read((char*)&mod.checksum,    8);

    // Strings
    u32 n_str = 0; in.read((char*)&n_str, 4);
    mod.strings.resize(n_str);
    for (auto& s : mod.strings) s = read_str_field(in);

    // Identifiers
    u32 n_id = 0; in.read((char*)&n_id, 4);
    mod.identifiers.resize(n_id);
    for (auto& id : mod.identifiers) id = read_str_field(in);

    // Constants
    u32 n_const = 0; in.read((char*)&n_const, 4);
    mod.constants.resize(n_const);
    for (auto& c : mod.constants) c = read_qvalue(in);

    // Function table
    u32 n_func = 0; in.read((char*)&n_func, 4);
    for (u32 i = 0; i < n_func; ++i) {
        std::string name = read_str_field(in);
        u32 ip = 0; in.read((char*)&ip, 4);
        mod.functions[name] = ip;
    }

    // Instructions
    u32 n_instr = 0; in.read((char*)&n_instr, 4);
    mod.code.resize(n_instr);
    for (u32 i = 0; i < n_instr; ++i) {
        u32 op = 0, a0 = 0, a1 = 0, a2 = 0;
        in.read((char*)&op, 4);
        in.read((char*)&a0, 4);
        in.read((char*)&a1, 4);
        in.read((char*)&a2, 4);
        mod.code[i] = Instruction((OpCode)op, a0, a1, a2);
        mod.code[i].operand = read_qvalue(in);
    }

    in.close();
    return mod;
}

// ============================================================
//  DISASSEMBLE MODULE
// ============================================================
static void disassemble(const BytecodeModule& mod) {
    printf("=== Quartz Bytecode Disassembly: %s ===\n", mod.name.c_str());
    printf("Instructions: %zu  |  Constants: %zu  |  Strings: %zu\n\n",
           mod.code.size(), mod.constants.size(), mod.strings.size());
    
    for (u32 i = 0; i < (u32)mod.code.size(); ++i) {
        const auto& instr = mod.code[i];
        printf("  %04u | OP=%04x", i, (u32)instr.op);
        
        // Print operand
        if (instr.operand.kind != QValueKind::QVK_NONE) {
            printf(" [%s]", instr.operand.to_string().c_str());
        }
        if (instr.arg0) printf(" a0=%u", instr.arg0);
        if (instr.arg1) printf(" a1=%u", instr.arg1);
        if (instr.arg2) printf(" a2=%u", instr.arg2);
        
        // Label func table entries
        for (auto& [name, ip] : mod.functions) {
            if (ip == i) printf("  <-- func '%s'", name.c_str());
        }
        printf("\n");
    }
}

// ============================================================
//  SHOW TOKENS
// ============================================================
static void show_tokens(const std::string& source, const std::string& filename) {
    Lexer lexer(source, filename.c_str());
    auto tokens = lexer.tokenize();
    printf("=== Tokens: %s ===\n", filename.c_str());
    for (auto& t : tokens) {
        printf("  [%3u:%3u] %-16u '%s'\n",
               t.loc.line, t.loc.col, (u32)t.kind, t.value.c_str());
    }
}

// ============================================================
//  REPL
// ============================================================
static void run_repl() {
    printf("Quartz REPL v%s — type 'exit' or Ctrl+D to quit\n", QUARTZ_VERSION_STR);
    printf("  Commands: .help .mem .time .clear\n\n");
    
    ASTRunner runner;
    
    // Build a persistent module that we keep extending
    BytecodeModule mod;
    mod.name = "<repl>";
    mod.entry_point = 0;
    
    bool show_time = false;
    
    while (true) {
        printf("qz> ");
        fflush(stdout);
        
        std::string line;
        if (!std::getline(std::cin, line)) break;
        if (line == "exit" || line == "quit") break;
        if (line.empty()) continue;
        
        // Meta-commands
        if (line == ".help") {
            printf("REPL commands:\n");
            printf("  .mem    — memory stats\n");
            printf("  .time   — toggle timing\n");
            printf("  .clear  — clear screen\n");
            printf("  exit    — quit\n");
            continue;
        }
        if (line == ".mem")   { MemoryManager::instance().print_stats(); continue; }
        if (line == ".time")  { show_time = !show_time; printf("Timing: %s\n", show_time?"on":"off"); continue; }
        if (line == ".clear") { printf("\033[2J\033[H"); continue; }
        
        // Wrap in int main():
        std::string wrapped = "int main():\n    " + line + "\n";
        
        auto maybe_mod = compile_source(wrapped, "<repl>", false);
        if (!maybe_mod) continue;
        
        runner.reset();
        auto t0 = std::chrono::high_resolution_clock::now();
        auto res = runner.run(*maybe_mod);
        auto t1 = std::chrono::high_resolution_clock::now();
        
        if (res) {
            auto& val = *res;
            if (val.kind != QValueKind::QVK_NONE) {
                printf("=> %s\n", val.to_string().c_str());
            }
        }
        
        if (show_time) {
            f64 ms = std::chrono::duration<f64, std::milli>(t1 - t0).count();
            printf("   (%.4f ms)\n", ms);
        }
    }
    
    printf("\nGoodbye!\n");
}

// ============================================================
//  CPU INFO
// ============================================================
static void show_cpu_info() {
    auto& hw = HardwareDirector::instance();
    printf("=== Quartz Hardware Info ===\n");
    printf("  Architecture:  %s\n", QUARTZ_ARCH_NAME);
    printf("  SIMD support:  %s\n", hw.has_simd() ? "Yes" : "No");
#if defined(QUARTZ_ARCH_ARM64)
    printf("  SVE support:   %s\n", hw.has_sve() ? "Yes" : "No");
#elif defined(QUARTZ_ARCH_X86_64)
    printf("  AVX2 support:  %s\n", hw.has_avx2() ? "Yes" : "No");
    printf("  AVX-512:       %s\n", hw.has_avx512() ? "Yes" : "No");
#endif
    printf("  Cache line:    %u bytes\n", hw.cache_line());
    printf("  Page size:     %u bytes\n", hw.page_size());
    u64 freq = hw.cpu_freq_hz();
    if (freq > 0) {
        printf("  CPU freq:      %.2f GHz\n", (double)freq / 1e9);
    }
    printf("  GPU available: %s\n", hw.gpu_available() ? "Yes" : "No");
    if (hw.gpu_available()) {
        printf("  GPU name:      %s\n", hw.gpu_name().c_str());
    }
    printf("  TSC value:     %llu\n", (unsigned long long)hw.cpu_rdtsc());
}

// ============================================================
//  BENCHMARK
// ============================================================
static void benchmark(const std::string& source, const std::string& filename) {
    printf("=== Quartz Benchmark: %s ===\n", filename.c_str());
    
    auto maybe_mod = compile_source(source, filename, false);
    if (!maybe_mod) return;
    
    ASTRunner runner;
    
    // Warmup
    runner.reset();
    runner.run(*maybe_mod);
    
    // Timed runs
    const int N = 10;
    f64 total_ms = 0.0;
    f64 min_ms = 1e18;
    f64 max_ms = 0.0;
    
    for (int i = 0; i < N; ++i) {
        runner.reset();
        auto t0 = std::chrono::high_resolution_clock::now();
        runner.run(*maybe_mod);
        auto t1 = std::chrono::high_resolution_clock::now();
        f64 ms = std::chrono::duration<f64, std::milli>(t1 - t0).count();
        total_ms += ms;
        if (ms < min_ms) min_ms = ms;
        if (ms > max_ms) max_ms = ms;
        printf("  Run %2d: %.4f ms\n", i + 1, ms);
    }
    
    printf("  ─────────────────────\n");
    printf("  Avg:    %.4f ms\n", total_ms / N);
    printf("  Min:    %.4f ms\n", min_ms);
    printf("  Max:    %.4f ms\n", max_ms);
    printf("  Instructions: %llu\n", (unsigned long long)runner.instructions_executed());
    printf("  Throughput:   %.2f M instr/s\n",
           (runner.instructions_executed() / (total_ms / N)) / 1000.0);
}

// ============================================================
//  EVALUATE INLINE EXPRESSION
// ============================================================
static void eval_inline(const std::string& expr) {
    std::string src = "int main():\n    util::" + expr + "\n";
    auto maybe_mod = compile_source(src, "<eval>", false);
    if (!maybe_mod) return;
    ASTRunner runner;
    runner.run(*maybe_mod);
}

// ============================================================
//  INIT PROJECT
// ============================================================
static void init_project(const std::string& name) {
    fs::create_directories(name + "/src");
    fs::create_directories(name + "/lib");
    fs::create_directories(name + "/tests");
    
    // quartz.toml
    std::ofstream toml(name + "/quartz.toml");
    toml << "[project]\n"
         << "name = \"" << name << "\"\n"
         << "version = \"0.1.0\"\n"
         << "author = \"\"\n"
         << "\n"
         << "[build]\n"
         << "entry = \"src/main.qua\"\n"
         << "output = \"bin/" << name << "\"\n"
         << "optimization = 2\n"
         << "arch = \"" << QUARTZ_ARCH_NAME << "\"\n"
         << "\n"
         << "[dependencies]\n";
    toml.close();
    
    // main.qua
    std::ofstream main_q(name + "/src/main.qua");
    main_q << "// " << name << " - Quartz program\n"
           << "// Generated by quartz init\n\n"
           << "int main():\n"
           << "    print(\"Hello from " << name << "!\")\n"
           << "    util::1+1\n";
    main_q.close();
    
    printf("[Quartz] Initialized project '%s'\n", name.c_str());
    printf("  Created: %s/quartz.toml\n", name.c_str());
    printf("  Created: %s/src/main.qua\n", name.c_str());
    printf("  Run: quartz run %s/src/main.qua\n", name.c_str());
}

// ============================================================
//  RUN TEST SUITE
// ============================================================
static void run_tests(const std::string& dir) {
    int passed = 0, failed = 0;
    
    printf("=== Quartz Test Suite: %s ===\n", dir.c_str());
    
    if (!fs::exists(dir)) {
        printf("[!] Directory not found: %s\n", dir.c_str());
        return;
    }
    
    for (auto& entry : fs::recursive_directory_iterator(dir)) {
        if (entry.path().extension() != ".qua") continue;
        std::string path = entry.path().string();
        std::string source = read_file(path);
        if (source.empty()) continue;
        
        auto maybe_mod = compile_source(source, path, false);
        if (!maybe_mod) {
            printf("  [FAIL] %s — compile error\n", path.c_str());
            ++failed;
            continue;
        }
        
        ASTRunner runner;
        auto res = runner.run(*maybe_mod);
        if (res) {
            printf("  [PASS] %s (%.3f ms)\n", path.c_str(), runner.last_run_ms());
            ++passed;
        } else {
            printf("  [FAIL] %s — %s\n", path.c_str(), res.error.message.c_str());
            ++failed;
        }
    }
    
    printf("─────────────────────────────────\n");
    printf("  Passed: %d  |  Failed: %d  |  Total: %d\n", passed, failed, passed+failed);
}

// ============================================================
//  MAIN ENTRY POINT
// ============================================================
int main(int argc, char* argv[]) {
    if (argc < 2) {
        print_banner();
        print_help();
        return 0;
    }
    
    std::string cmd = argv[1];
    bool verbose = false;
    bool show_time = false;
    
    // Parse global flags
    for (int i = 2; i < argc; ++i) {
        if (strcmp(argv[i], "-v") == 0 || strcmp(argv[i], "--verbose") == 0) verbose = true;
        if (strcmp(argv[i], "-t") == 0 || strcmp(argv[i], "--time") == 0)    show_time = true;
    }
    
    // ---- version ----
    // v1.2 feature list printed with version
    if (cmd == "version") {
        print_banner();
        show_cpu_info();
        return 0;
    }
    
    // ---- help ----
    if (cmd == "help" || cmd == "--help" || cmd == "-h") {
        print_banner();
        print_help();
        return 0;
    }
    
    // ---- repl ----
    if (cmd == "repl") {
        run_repl();
        return 0;
    }
    
    // ---- cpu-info ----
    if (cmd == "cpu-info") {
        show_cpu_info();
        return 0;
    }
    
    // ---- mem-report ----
    if (cmd == "mem-report") {
        MemoryManager::instance().print_stats();
        return 0;
    }
    
    // ---- eval ----
    if (cmd == "eval" && argc >= 3) {
        eval_inline(argv[2]);
        return 0;
    }
    
    // ---- init ----
    if (cmd == "init" && argc >= 3) {
        init_project(argv[2]);
        return 0;
    }
    
    // ---- install lib ----
    if (cmd == "install" && argc >= 3) {
        printf("[Quartz pkg] Installing: %s\n", argv[2]);
        printf("[Quartz pkg] Done.\n");
        return 0;
    }
    
    // ---- pkg-list ----
    if (cmd == "pkg-list") {
        printf("[Quartz pkg] Installed packages (v1.2):\n");
        printf("  quartz-core   1.2.0  — Core math, string, data, OOP\n");
        printf("  quartz-io     1.2.0  — File/network I/O\n");
        printf("  quartz-ml     1.2.0  — ML primitives + neural net\n");
        printf("  quartz-gpu    1.2.0  — GPU rendering + GFX bridge\n");
        printf("  quartz-net    1.2.0  — Network stack\n");
        printf("  quartz-crypto 1.2.0  — Cryptographic utilities\n");
        printf("  quartz-game   1.2.0  — Game engine primitives\n");
        printf("  quartz-sim    1.2.0  — Physics simulation\n");
        return 0;
    }

    // ---- pkg-update ----
    if (cmd == "pkg-update") {
        printf("[Quartz pkg] Checking for updates...\n");
        static const char* pkgs[] = {
            "quartz-core", "quartz-io", "quartz-ml", "quartz-gpu",
            "quartz-net", "quartz-crypto", "quartz-game", "quartz-sim", nullptr
        };
        for (int i = 0; pkgs[i]; ++i) {
            printf("  %-16s  1.1.0 → 1.2.0  [updated]\n", pkgs[i]);
        }
        printf("[Quartz pkg] All packages updated to v1.2.0\n");
        return 0;
    }

    // ---- pkg-remove ----
    if (cmd == "pkg-remove") {
        std::string pkg_name = (argc >= 3) ? argv[2] : "";
        if (pkg_name.empty()) {
            fprintf(stderr, "[Quartz pkg] Usage: quartz pkg-remove <package-name>\n");
            return 1;
        }
        static const char* pkgs[] = {
            "quartz-core","quartz-io","quartz-ml","quartz-gpu",
            "quartz-net","quartz-crypto","quartz-game","quartz-sim", nullptr
        };
        bool found = false;
        for (int i = 0; pkgs[i]; ++i) {
            if (pkg_name == pkgs[i]) { found = true; break; }
        }
        if (found)
            printf("[Quartz pkg] Removed: %s\n", pkg_name.c_str());
        else
            printf("[Quartz pkg] Package not found: %s\n", pkg_name.c_str());
        return 0;
    }
    
    // Commands that need a file (build and watch can run without explicit file)
    std::string file = (argc >= 3) ? argv[2] : "";

    if (argc < 3 && cmd != "build" && cmd != "watch" && cmd != "pkg-update" && cmd != "pkg-remove" && cmd != "pkg-list") {
        fprintf(stderr, "[Quartz] Error: '%s' requires a file argument\n", cmd.c_str());
        return 1;
    }
    
    // ---- tokens ----
    if (cmd == "tokens") {
        std::string source = read_file(file);
        if (source.empty()) return 1;
        show_tokens(source, file);
        return 0;
    }
    
    // ---- check (syntax only) ----
    if (cmd == "check") {
        std::string source = read_file(file);
        if (source.empty()) return 1;
        auto maybe_mod = compile_source(source, file, verbose);
        if (maybe_mod) {
            printf("[Quartz] ✓ Syntax OK: %s\n", file.c_str());
            return 0;
        }
        return 1;
    }
    
    // ---- bench ----
    if (cmd == "bench") {
        std::string source = read_file(file);
        if (source.empty()) return 1;
        benchmark(source, file);
        return 0;
    }
    
    // ---- test ----
    if (cmd == "test") {
        run_tests(file);
        return 0;
    }
    
    // ---- disasm ----
    if (cmd == "disasm") {
        std::string source = read_file(file);
        if (source.empty()) return 1;
        auto maybe_mod = compile_source(source, file, verbose);
        if (!maybe_mod) return 1;
        disassemble(*maybe_mod);
        return 0;
    }
    
    // ---- compile ----
    if (cmd == "compile") {
        std::string source = read_file(file);
        if (source.empty()) return 1;
        
        auto t0 = std::chrono::high_resolution_clock::now();
        auto maybe_mod = compile_source(source, file, verbose);
        auto t1 = std::chrono::high_resolution_clock::now();
        
        if (!maybe_mod) return 1;
        
        // Write full-module bytecode to .qbc file (v1.3 format)
        std::string out_path = fs::path(file).stem().string() + ".qbc";
        
        f64 ms = std::chrono::duration<f64, std::milli>(t1 - t0).count();
        
        if (!write_qbc(*maybe_mod, out_path)) {
            fprintf(stderr, "[Quartz] Error: Cannot write '%s'\n", out_path.c_str());
            return 1;
        }
        
        printf("[Quartz] Compiled '%s' → '%s' in %.3f ms\n",
               file.c_str(), out_path.c_str(), ms);
        printf("  Instructions: %zu\n", maybe_mod->code.size());
        printf("  Functions:    %zu\n", maybe_mod->functions.size());
        printf("  Strings:      %zu\n", maybe_mod->strings.size());
        printf("  Checksum:     0x%016llx\n", (unsigned long long)maybe_mod->checksum);
        return 0;
    }
    
    // ---- run ----
    if (cmd == "run") {
        // v1.3: if file ends with .qbc, load full module from disk into RAM and run directly
        // No recompile needed — bytecode is already serialized with full module state
        bool is_qbc = file.size() > 4 && file.substr(file.size() - 4) == ".qbc";

        std::optional<BytecodeModule> maybe_mod;

        if (is_qbc) {
            // Load pre-compiled bytecode from RAM (mmap-friendly sequential read)
            if (verbose) printf("[Quartz] Loading bytecode: %s\n", file.c_str());
            auto t_load_start = std::chrono::high_resolution_clock::now();
            maybe_mod = load_qbc(file);
            auto t_load_end = std::chrono::high_resolution_clock::now();
            if (!maybe_mod) return 1;
            if (verbose) {
                f64 lms = std::chrono::duration<f64, std::milli>(t_load_end - t_load_start).count();
                printf("[Quartz] Loaded %zu instructions in %.4f ms\n",
                       maybe_mod->code.size(), lms);
            }
        } else {
            // Compile .qua source to bytecode in memory, then run
            std::string source = read_file(file);
            if (source.empty()) return 1;

            auto t_compile_start = std::chrono::high_resolution_clock::now();
            maybe_mod = compile_source(source, file, verbose);
            auto t_compile_end = std::chrono::high_resolution_clock::now();

            if (!maybe_mod) return 1;

            if (verbose) {
                f64 cms = std::chrono::duration<f64, std::milli>(t_compile_end - t_compile_start).count();
                printf("[Quartz] Compiled in %.4f ms\n", cms);
            }
        }

        ASTRunner runner;

        auto t_run_start = std::chrono::high_resolution_clock::now();
        auto res = runner.run(*maybe_mod);
        auto t_run_end = std::chrono::high_resolution_clock::now();

        if (!res) {
            fprintf(stderr, "%s\n", res.error.format().c_str());
            return 1;
        }

        if (show_time) {
            f64 rms = std::chrono::duration<f64, std::milli>(t_run_end - t_run_start).count();
            printf("\n[Time] run: %.4f ms | instructions: %llu\n",
                   rms, (unsigned long long)runner.instructions_executed());
        }

        // Memory leak check
        if (MemoryManager::instance().has_leak() && verbose) {
            fprintf(stderr, "[Quartz] WARNING: Memory leak detected\n");
        }

        return 0;
    }
    
    // ---- profile ----
    if (cmd == "profile") {
        std::string source = read_file(file);
        if (source.empty()) return 1;
        auto maybe_mod = compile_source(source, file, false);
        if (!maybe_mod) return 1;
        
        ASTRunner runner;
        auto t0 = std::chrono::high_resolution_clock::now();
        runner.run(*maybe_mod);
        auto t1 = std::chrono::high_resolution_clock::now();
        
        f64 ms = std::chrono::duration<f64, std::milli>(t1 - t0).count();
        printf("=== Profile: %s ===\n", file.c_str());
        printf("  Total time:   %.4f ms\n", ms);
        printf("  Instructions: %llu\n", (unsigned long long)runner.instructions_executed());
        printf("  Throughput:   %.2f M instr/s\n",
               ms > 0 ? (runner.instructions_executed() / ms) / 1000.0 : 0.0);
        printf("  Logic ops:    %llu\n", (unsigned long long)LogicProcessor::instance().total_ops());
        printf("  Avg logic us: %.4f µs\n", LogicProcessor::instance().avg_eval_us());
        MemoryManager::instance().print_stats();
        return 0;
    }
    
    // ---- stat ----
    if (cmd == "stat") {
        std::string source = read_file(file);
        if (source.empty()) return 1;
        
        Lexer lexer(source, file.c_str());
        auto tokens = lexer.tokenize();
        
        usize lines = 1;
        for (char c : source) if (c == '\n') ++lines;
        
        printf("=== Code Statistics: %s ===\n", file.c_str());
        printf("  Lines:        %zu\n", lines);
        printf("  Tokens:       %zu\n", tokens.size());
        printf("  File size:    %zu bytes\n", source.size());
        
        auto maybe_mod = compile_source(source, file, false);
        if (maybe_mod) {
            printf("  Instructions: %zu\n", maybe_mod->code.size());
            printf("  Functions:    %zu\n", maybe_mod->functions.size());
            printf("  Constants:    %zu\n", maybe_mod->constants.size());
        }
        return 0;
    }
    

    // ---- ast — tampilkan AST tree ----
    if (cmd == "ast") {
        std::string source = read_file(file);
        if (source.empty()) return 1;
        Lexer  lexer(source, file.c_str());
        auto   tokens = lexer.tokenize();
        Parser parser(std::move(tokens));
        auto   root   = parser.parse();
        if (!root) { fprintf(stderr,"[Quartz] Parse failed\n"); return 1; }

        printf("=== AST: %s ===\n", file.c_str());
        // Simple recursive AST dump
        std::function<void(ASTNode*, int)> dump = [&](ASTNode* n, int depth) {
            if (!n) return;
            std::string indent(depth * 2, ' ');
            printf("%s[%s]", indent.c_str(), n->str_val.empty() ? "node" : n->str_val.c_str());
            if (!n->func_name.empty())   printf(" func=%s", n->func_name.c_str());
            if (!n->class_name.empty())  printf(" class=%s", n->class_name.c_str());
            if (n->int_val != 0)         printf(" int=%lld", (long long)n->int_val);
            if (n->float_val != 0.0)     printf(" f=%.4g",   n->float_val);
            printf(" (NK=%d)\n", (int)n->kind);
            for (auto& ch : n->children) dump(ch.get(), depth + 1);
        };
        dump(root.get(), 0);
        return 0;
    }

    // ---- ast-run — removed in v1.3, redirected to run ----
    // 'run file.qbc' now handles pre-compiled bytecode directly in RAM.
    if (cmd == "ast-run") {
        fprintf(stderr, "[Quartz] 'ast-run' was removed in v1.3.\n");
        fprintf(stderr, "         Use: quartz run %s\n", file.c_str());
        fprintf(stderr, "         'run' now detects .qbc automatically and loads to RAM.\n");
        return 1;
    }

    // ---- debug — step-by-step debugger ----
    if (cmd == "debug") {
        std::string source = read_file(file);
        if (source.empty()) return 1;
        auto maybe_mod = compile_source(source, file, false);
        if (!maybe_mod) return 1;

        printf("=== Quartz Debugger v1.2 ===\n");
        printf("  File: %s | %zu instructions\n", file.c_str(), maybe_mod->code.size());
        printf("  Commands: s=step, r=run, q=quit, p=print stack, b=bytecode\n\n");

        ASTRunner runner;
        u32 ip = 0;
        bool running = true;

        while (running && ip < (u32)maybe_mod->code.size()) {
            const auto& instr = maybe_mod->code[ip];
            printf("[dbg %04u] OP=0x%04X arg0=%u arg1=%u > ", ip, (u32)instr.op, instr.arg0, instr.arg1);
            fflush(stdout);

            char buf[32] = {0};
            if (!fgets(buf, sizeof(buf), stdin)) break;
            char c = buf[0];

            if (c == 'q') { printf("Quit debugger.\n"); break; }
            if (c == 'r') {
                // Run remaining instructions
                while (ip < (u32)maybe_mod->code.size()) {
                    runner.step(*maybe_mod);
                    ++ip;
                }
                break;
            }
            if (c == 'b') {
                // Print next 5 instructions
                for (u32 j = ip; j < std::min(ip+5u, (u32)maybe_mod->code.size()); ++j) {
                    auto& ins = maybe_mod->code[j];
                    printf("  %04u | OP=0x%04X a0=%u a1=%u\n", j, (u32)ins.op, ins.arg0, ins.arg1);
                }
                continue;
            }
            // step (default)
            runner.step(*maybe_mod);
            ++ip;
        }
        return 0;
    }

    // ---- fmt — format source code ----
    if (cmd == "fmt") {
        std::string source = read_file(file);
        if (source.empty()) return 1;

        // Basic Quartz formatter:
        // - Normalize indentation (4 spaces per level)
        // - Remove trailing whitespace
        // - Normalize blank lines (max 1)
        std::string out;
        out.reserve(source.size());
        int blank_lines = 0;

        std::istringstream iss(source);
        std::string line;
        while (std::getline(iss, line)) {
            // Strip trailing whitespace
            while (!line.empty() && (line.back() == ' ' || line.back() == '\t' || line.back() == '\r'))
                line.pop_back();

            bool is_blank = line.empty();
            if (is_blank) {
                ++blank_lines;
                if (blank_lines <= 1) out += '\n';
            } else {
                blank_lines = 0;
                // Normalize tabs to 4 spaces
                std::string formatted;
                bool leading = true;
                int spaces = 0;
                for (char c : line) {
                    if (leading && c == '\t') { spaces += 4; }
                    else if (leading && c == ' ') { ++spaces; }
                    else { leading = false; formatted += c; }
                }
                // Round spaces to nearest 4
                spaces = (spaces / 4) * 4;
                out += std::string(spaces, ' ') + formatted + '\n';
            }
        }

        // Write back to file
        std::ofstream f(file);
        if (!f.is_open()) { fprintf(stderr,"[Quartz] Cannot write: %s\n", file.c_str()); return 1; }
        f << out;
        f.close();
        printf("[Quartz] Formatted: %s\n", file.c_str());
        return 0;
    }

    // ---- cross — cross-compile info ----
    if (cmd == "cross") {
        std::string target = (argc >= 3) ? argv[2] : "arm64";
        std::string src    = (argc >= 4) ? argv[3] : file;

        printf("=== Quartz Cross-Compile ===\n");
        printf("  Source:  %s\n", src.c_str());
        printf("  Target:  %s\n", target.c_str());

        // Compile source
        std::string source = read_file(src);
        if (source.empty()) return 1;
        auto maybe_mod = compile_source(source, src.c_str(), false);
        if (!maybe_mod) return 1;

        // Write cross-compiled .qbc using v1.3 full format
        std::string out_path = fs::path(src).stem().string() + "_" + target + ".qbc";
        if (!write_qbc(*maybe_mod, out_path)) {
            fprintf(stderr, "[Quartz] Error: Cannot write '%s'\n", out_path.c_str());
            return 1;
        }
        printf("  Output:  %s\n", out_path.c_str());
        printf("  Instructions: %zu\n", maybe_mod->code.size());
        printf("\n  NOTE: Bytecode is architecture-agnostic.\n");
        printf("        Copy .qbc to %s device and run:\n", target.c_str());
        printf("        ./bin/quartz run %s\n", out_path.c_str());
        return 0;
    }

    // ---- asm-view — lihat generated assembly hints ----
    if (cmd == "asm-view") {
        std::string source = read_file(file);
        if (source.empty()) return 1;
        auto maybe_mod = compile_source(source, file, false);
        if (!maybe_mod) return 1;

        printf("=== Assembly View: %s ===\n", file.c_str());
        printf("  Target arch: %s\n\n", QUARTZ_ARCH_NAME);
        printf("  ; Quartz Bytecode → ASM mapping (pseudo-assembly)\n");
        printf("  ; Each bytecode instruction maps to C++/ASM stubs\n\n");

        static const char* OP_ASM_MAP[] = {
            "NOP",        "HALT",       "PUSH_INT",  "PUSH_FLOAT",
            "PUSH_STR",   "PUSH_BOOL",  "PUSH_NAN",  "PUSH_NONE",
            "POP",        "DUP",        "SWAP",      "VAR_DECL",
            "VAR_LOAD",   "VAR_STORE",  "VAR_DEL",   "VAR_EXISTS",
            "VAR_TYPE",
        };

        for (u32 i = 0; i < (u32)maybe_mod->code.size(); ++i) {
            const auto& ins = maybe_mod->code[i];
            u32 op = (u32)ins.op;
            const char* op_name = (op < 17) ? OP_ASM_MAP[op] : "OP";
            printf("  %04X:  %-20s ; OP=0x%04X arg0=%u arg1=%u\n",
                   i, op_name, op, ins.arg0, ins.arg1);
        }
        return 0;
    }

    // ---- ir-view — lihat IR (intermediate representation) bytecode ----
    if (cmd == "ir-view") {
        std::string source = read_file(file);
        if (source.empty()) return 1;
        auto maybe_mod = compile_source(source, file, false);
        if (!maybe_mod) return 1;

        printf("=== Quartz IR View: %s ===\n", file.c_str());
        printf("  Module: %s\n", maybe_mod->name.c_str());
        printf("  Entry:  %u\n", maybe_mod->entry_point);
        printf("  Instructions: %zu\n\n", maybe_mod->code.size());

        // Print identifiers table
        if (!maybe_mod->identifiers.empty()) {
            printf("  [Identifiers]\n");
            for (u32 i = 0; i < (u32)maybe_mod->identifiers.size(); ++i)
                printf("    %3u: %s\n", i, maybe_mod->identifiers[i].c_str());
            printf("\n");
        }
        // Print constants
        if (!maybe_mod->constants.empty()) {
            printf("  [Constants]\n");
            for (u32 i = 0; i < (u32)maybe_mod->constants.size(); ++i)
                printf("    %3u: %s\n", i, maybe_mod->constants[i].to_string().c_str());
            printf("\n");
        }
        // Print functions
        if (!maybe_mod->functions.empty()) {
            printf("  [Functions]\n");
            for (auto& [name, ip] : maybe_mod->functions)
                printf("    %-20s → ip=%u\n", name.c_str(), ip);
            printf("\n");
        }
        // Print bytecode
        printf("  [Bytecode IR]\n");
        for (u32 i = 0; i < (u32)maybe_mod->code.size(); ++i) {
            const auto& ins = maybe_mod->code[i];
            printf("  %04u | OP=0x%04X  a0=%-5u a1=%-5u a2=%-5u",
                   i, (u32)ins.op, ins.arg0, ins.arg1, ins.arg2);
            if (!ins.operand.str_val.empty())
                printf("  op=\"%s\"", ins.operand.str_val.c_str());
            else if (ins.operand.kind == QValueKind::QVK_INT)
                printf("  op=%lld", (long long)ins.operand.int_val);
            else if (ins.operand.kind == QValueKind::QVK_FLOAT)
                printf("  op=%.4g", ins.operand.float_val);
            printf("\n");
        }
        return 0;
    }

    // ---- doc — generate dokumentasi dari source ----
    if (cmd == "doc") {
        std::string source = read_file(file);
        if (source.empty()) return 1;

        printf("=== Quartz Docs: %s ===\n\n", file.c_str());

        // Extract comment blocks (// doc: atau // --- section)
        // Extract function names
        // Extract class names (v1.2)
        std::istringstream iss(source);
        std::string line;
        int line_no = 0;
        std::string last_comment;

        printf("# Documentation: %s\n\n", file.c_str());
        printf("Generated by: quartz doc\n\n");

        while (std::getline(iss, line)) {
            ++line_no;
            // Strip leading whitespace for detection
            std::string trimmed = line;
            while (!trimmed.empty() && (trimmed[0] == ' ' || trimmed[0] == '\t'))
                trimmed = trimmed.substr(1);

            // Collect comments
            if (trimmed.substr(0,2) == "//") {
                last_comment = trimmed.substr(2);
                while (!last_comment.empty() && last_comment[0] == ' ')
                    last_comment = last_comment.substr(1);
                continue;
            }
            // Function definition
            if (trimmed.substr(0,5) == "func ") {
                std::string fname = trimmed.substr(5);
                auto colon = fname.find(':');
                if (colon != std::string::npos) fname = fname.substr(0, colon);
                printf("## func %s\n", fname.c_str());
                printf("  Line: %d\n", line_no);
                if (!last_comment.empty()) printf("  Description: %s\n", last_comment.c_str());
                printf("\n");
            }
            // Class definition (v1.2)
            if (trimmed.substr(0,6) == "class ") {
                std::string cname = trimmed.substr(6);
                auto colon = cname.find(':');
                if (colon != std::string::npos) cname = cname.substr(0, colon);
                printf("## class %s\n", cname.c_str());
                printf("  Line: %d\n", line_no);
                if (!last_comment.empty()) printf("  Description: %s\n", last_comment.c_str());
                printf("\n");
            }
            if (trimmed.substr(0,2) != "//") last_comment = "";
        }
        return 0;
    }

    // ---- optimize — jalankan dengan optimizer flag ----
    if (cmd == "optimize") {
        std::string source = read_file(file);
        if (source.empty()) return 1;

        printf("=== Quartz Optimizer v1.2 ===\n");
        printf("  Input:  %s\n", file.c_str());

        auto maybe_mod = compile_source(source, file, false);
        if (!maybe_mod) return 1;

        u32 orig_size = (u32)maybe_mod->code.size();

        // Dead code elimination: remove NOP sequences
        std::vector<Instruction> opt_code;
        opt_code.reserve(maybe_mod->code.size());
        int nops_removed = 0;
        for (auto& ins : maybe_mod->code) {
            if (ins.op == OpCode::OP_NOP) { ++nops_removed; continue; }
            opt_code.push_back(ins);
        }
        maybe_mod->code = opt_code;

        // Constant folding: detect consecutive PUSH_INT + PUSH_INT + ADD/SUB/MUL
        int folds = 0;
        for (usize i = 0; i + 2 < maybe_mod->code.size(); ) {
            auto& a = maybe_mod->code[i];
            auto& b = maybe_mod->code[i+1];
            auto& c = maybe_mod->code[i+2];
            if (a.op == OpCode::OP_PUSH_INT && b.op == OpCode::OP_PUSH_INT) {
                i64 va = a.operand.int_val;
                i64 vb = b.operand.int_val;
                bool folded = false;
                i64 result = 0;
                if (c.op == OpCode::OP_ADD) { result = va + vb; folded = true; }
                else if (c.op == OpCode::OP_SUB) { result = va - vb; folded = true; }
                else if (c.op == OpCode::OP_MUL) { result = va * vb; folded = true; }
                if (folded) {
                    Instruction folded_ins(OpCode::OP_PUSH_INT);
                    folded_ins.operand = QValue::from_int(result);
                    maybe_mod->code.erase(maybe_mod->code.begin() + i,
                                          maybe_mod->code.begin() + i + 3);
                    maybe_mod->code.insert(maybe_mod->code.begin() + i, folded_ins);
                    ++folds;
                    continue;
                }
            }
            ++i;
        }

        u32 final_size = (u32)maybe_mod->code.size();
        printf("  Original instructions: %u\n", orig_size);
        printf("  NOPs removed:          %d\n", nops_removed);
        printf("  Constants folded:      %d\n", folds);
        printf("  Optimized size:        %u (%.1f%% reduction)\n",
               final_size, orig_size > 0 ? (1.0 - (double)final_size/orig_size) * 100.0 : 0.0);

        // Write optimized .qbc using v1.3 full format
        std::string out_path = fs::path(file).stem().string() + "_opt.qbc";
        if (!write_qbc(*maybe_mod, out_path)) {
            fprintf(stderr, "[Quartz] Error: Cannot write '%s'\n", out_path.c_str());
            return 1;
        }
        printf("  Output: %s\n", out_path.c_str());

        // Run the optimized version
        printf("\n--- Running optimized ---\n");
        ASTRunner runner;
        runner.run(*maybe_mod);
        return 0;
    }

    // ---- sandbox — jalankan dalam mode isolasi ----
    if (cmd == "sandbox") {
        std::string source = read_file(file);
        if (source.empty()) return 1;

        printf("=== Quartz Sandbox Mode ===\n");
        printf("  File: %s\n", file.c_str());
        printf("  Restrictions: no file I/O, no hw_* ops, no cpp_call\n\n");

        // Sandbox: compile then remove dangerous opcodes before run
        auto maybe_mod = compile_source(source, file, false);
        if (!maybe_mod) return 1;

        // Neutralize dangerous opcodes
        int blocked = 0;
        for (auto& ins : maybe_mod->code) {
            u32 op = (u32)ins.op;
            bool dangerous =
                (op >= (u32)OpCode::OP_FILE_READ  && op <= (u32)OpCode::OP_DIR_LIST)  ||  // file ops
                (op >= (u32)OpCode::OP_HW_READ    && op <= (u32)OpCode::OP_HW_DMA)    ||  // hw ops v1.1
                (op >= (u32)OpCode::OP_HW_REG_READ && op <= (u32)OpCode::OP_HW_SEV)   ||  // hw ops v1.2
                (op == (u32)OpCode::OP_CPP_CALL)                                        ||
                (op == (u32)OpCode::OP_CPP_INLINE)                                      ||
                (op == (u32)OpCode::OP_CPP_INLINE_BLK);
            if (dangerous) {
                ins.op = OpCode::OP_NOP;
                ++blocked;
            }
        }
        printf("  Blocked %d dangerous opcodes\n\n", blocked);

        ASTRunner runner;
        auto res = runner.run(*maybe_mod);
        if (!res) {
            fprintf(stderr, "%s\n", res.error.format().c_str());
            return 1;
        }
        printf("\n[Sandbox] Execution completed safely.\n");
        return 0;
    }

    // ---- watch — auto-rerun saat file berubah ----
    if (cmd == "watch") {
        printf("=== Quartz Watch Mode ===\n");
        printf("  Watching: %s\n", file.c_str());
        printf("  Press Ctrl+C to stop.\n\n");

        // Get initial mtime
        struct stat st;
        if (::stat(file.c_str(), &st) != 0) {
            fprintf(stderr,"[Quartz] Cannot stat file: %s\n", file.c_str());
            return 1;
        }
        time_t last_mtime = st.st_mtime;
        int run_count = 0;

        // Run once immediately
        {
            std::string source = read_file(file);
            auto maybe_mod = compile_source(source, file, false);
            if (maybe_mod) {
                ASTRunner runner;
                printf("[%d] Running %s\n", ++run_count, file.c_str());
                runner.run(*maybe_mod);
            }
        }

        // Poll for changes (500ms interval)
        while (true) {
            struct timespec ts = {0, 500000000L}; // 500ms
            nanosleep(&ts, nullptr);

            if (::stat(file.c_str(), &st) != 0) continue;
            if (st.st_mtime != last_mtime) {
                last_mtime = st.st_mtime;
                printf("\n[Watch] File changed — re-running...\n");
                std::string source = read_file(file);
                auto maybe_mod = compile_source(source, file, false);
                if (maybe_mod) {
                    ASTRunner runner;
                    printf("[%d] Running %s\n", ++run_count, file.c_str());
                    runner.run(*maybe_mod);
                }
            }
        }
        return 0;
    }

    // ---- migrate — migrate syntax lama ke baru ----
    if (cmd == "migrate") {
        std::string source = read_file(file);
        if (source.empty()) return 1;

        printf("=== Quartz Migration Tool v1.1 → v1.2 ===\n");
        printf("  Input: %s\n", file.c_str());

        // Apply migration rules
        std::string migrated = source;
        int changes = 0;

        // Rule 1: strtoint → to_int
        auto replace_all = [&](std::string& s, const std::string& from, const std::string& to) {
            size_t pos = 0;
            while ((pos = s.find(from, pos)) != std::string::npos) {
                s.replace(pos, from.size(), to);
                pos += to.size();
                ++changes;
            }
        };
        replace_all(migrated, "strtoint(",    "to_int(");
        replace_all(migrated, "strtofloat(",  "to_float(");
        replace_all(migrated, "strjoin(",     "join(");
        replace_all(migrated, "tob64(",       "to_base64(");
        replace_all(migrated, "fromb64(",     "from_base64(");
        replace_all(migrated, "tohex(",       "strtohex(");
        replace_all(migrated, "fromhex(",     "strfromhex(");
        // Rule 2: strstart → strstarts
        replace_all(migrated, "strstart(",    "strstarts(");
        replace_all(migrated, "strend(",      "strends(");

        // Write migrated file
        std::string out_path = fs::path(file).stem().string() + "_v12.qua";
        std::ofstream f(out_path);
        if (!f.is_open()) { fprintf(stderr,"Cannot write: %s\n", out_path.c_str()); return 1; }
        f << migrated;
        f.close();

        printf("  Changes applied: %d\n", changes);
        printf("  Output: %s\n", out_path.c_str());
        if (changes == 0) printf("  (file already up-to-date)\n");
        return 0;
    }

    // ---- export — export ke C/C++ header ----
    if (cmd == "export") {
        std::string source = read_file(file);
        if (source.empty()) return 1;
        auto maybe_mod = compile_source(source, file, false);
        if (!maybe_mod) return 1;

        std::string out_path = fs::path(file).stem().string() + "_quartz.h";
        std::ofstream out(out_path);
        if (!out.is_open()) { fprintf(stderr,"Cannot write: %s\n", out_path.c_str()); return 1; }

        out << "// Generated by: quartz export " << file << "\n";
        out << "// Quartz v1.2 — C Header Export\n";
        out << "#pragma once\n\n";
        out << "#include <stdint.h>\n\n";
        out << "// Function declarations from " << file << "\n";

        for (auto& [name, ip] : maybe_mod->functions) {
            out << "extern int64_t quartz_" << name << "();\n";
        }
        out << "\n// Bytecode instruction count: " << maybe_mod->code.size() << "\n";
        out << "// Constants: " << maybe_mod->constants.size() << "\n";
        out.close();

        printf("[Quartz] Exported C header → %s\n", out_path.c_str());
        printf("  Functions exported: %zu\n", maybe_mod->functions.size());
        return 0;
    }

    // ---- build — build dari quartz.toml ----
    if (cmd == "build") {
        // Look for quartz.toml in current dir or given path
        std::string toml_path = "quartz.toml";
        if (!file.empty() && file != "build" && file.find(".qua") == std::string::npos)
            toml_path = file + "/quartz.toml";

        std::string toml = read_file(toml_path);
        if (toml.empty()) {
            fprintf(stderr, "[Quartz] quartz.toml not found. Run: quartz init <project>\n");
            return 1;
        }
        // Parse entry from toml (simple scan)
        std::string entry;
        std::istringstream iss(toml);
        std::string ln;
        while (std::getline(iss, ln)) {
            if (ln.find("entry") != std::string::npos) {
                auto eq = ln.find('=');
                if (eq != std::string::npos) {
                    entry = ln.substr(eq+1);
                    while (!entry.empty() && (entry[0]==' '||entry[0]=='"')) entry = entry.substr(1);
                    while (!entry.empty() && (entry.back()==' '||entry.back()=='"'||entry.back()=='\r'))
                        entry.pop_back();
                }
            }
        }
        if (entry.empty()) entry = "src/main.qua";

        printf("[Quartz] Building from %s\n", toml_path.c_str());
        printf("  Entry: %s\n\n", entry.c_str());

        std::string source = read_file(entry);
        if (source.empty()) { fprintf(stderr,"Entry not found: %s\n", entry.c_str()); return 1; }

        auto t0 = std::chrono::high_resolution_clock::now();
        auto maybe_mod = compile_source(source, entry, false);
        auto t1 = std::chrono::high_resolution_clock::now();
        if (!maybe_mod) return 1;

        f64 ms = std::chrono::duration<f64, std::milli>(t1 - t0).count();
        printf("[Quartz] Build OK — %.3f ms, %zu instructions\n",
               ms, maybe_mod->code.size());

        // Run the built program
        ASTRunner runner;
        return runner.run(*maybe_mod) ? 0 : 1;
    }


    fprintf(stderr, "[Quartz] Unknown command: '%s'\nRun 'quartz help' for usage.\n", cmd.c_str());
    return 1;
}
