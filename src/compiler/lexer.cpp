#include "../../include/compiler/lexer.hpp"
#include <cctype>
#include <cstring>
#include <sstream>

namespace quartz {

// ============================================================
//  KEYWORD TABLE
// ============================================================
const std::unordered_map<std::string, TokenKind>& Lexer::keyword_map() {
    static std::unordered_map<std::string, TokenKind> KW = {
        // Control
        {"if",          TokenKind::TK_IF},
        {"else",        TokenKind::TK_ELSE},
        {"then",        TokenKind::TK_THEN},
        {"from",        TokenKind::TK_FROM},
        {"when",        TokenKind::TK_WHEN},
        {"wait",        TokenKind::TK_WAIT},
        {"reverse",     TokenKind::TK_REVERSE},
        {"and",         TokenKind::TK_AND},
        {"or",          TokenKind::TK_OR},
        {"not",         TokenKind::TK_NOT},
        {"true",        TokenKind::TK_TRUE},
        {"false",       TokenKind::TK_FALSE},
        {"Nan",         TokenKind::TK_NAN},
        // Declarations
        {"var",         TokenKind::TK_VAR},
        {"func",        TokenKind::TK_FUNC},
        {"return",      TokenKind::TK_RETURN},
        {"import",      TokenKind::TK_IMPORT},
        {"using",       TokenKind::TK_USING},
        {"include",     TokenKind::TK_QH_INCLUDE},  // include "header.qh"
        // Quartz API keywords (v1.3.1)
        {"api_get",        TokenKind::TK_API_GET},
        {"api_post",       TokenKind::TK_API_POST},
        {"api_put",        TokenKind::TK_API_PUT},
        {"api_delete",     TokenKind::TK_API_DELETE},
        {"api_route",      TokenKind::TK_API_ROUTE},
        {"api_serve",      TokenKind::TK_API_SERVE},
        {"api_json",       TokenKind::TK_API_JSON},
        {"api_header",     TokenKind::TK_API_HEADER},
        {"api_response",   TokenKind::TK_API_RESPONSE},
        {"api_middleware", TokenKind::TK_API_MIDDLEWARE},
        // Built-ins
        {"print",       TokenKind::TK_PRINT},
        {"input",       TokenKind::TK_INPUT},
        {"split",       TokenKind::TK_SPLIT},
        {"point",       TokenKind::TK_POINT},
        {"save",        TokenKind::TK_SAVE},
        {"MOV",         TokenKind::TK_MOV},
        {"add",         TokenKind::TK_ADD},
        // Loop
        {"loop",        TokenKind::TK_LOOP},
        {"for",         TokenKind::TK_FOR},
        {"while",       TokenKind::TK_WHILE},
        {"do",          TokenKind::TK_DO},
        {"repeat",      TokenKind::TK_REPEAT},
        {"until",       TokenKind::TK_UNTIL},
        {"foreach",     TokenKind::TK_FOREACH},
        {"break",       TokenKind::TK_BREAK},
        {"continue",    TokenKind::TK_CONTINUE},
        {"skip",        TokenKind::TK_SKIP},
        {"cycle",       TokenKind::TK_CYCLE},
        {"iter",        TokenKind::TK_ITER},
        {"range",       TokenKind::TK_RANGE},
        {"step",        TokenKind::TK_STEP},
        {"times",       TokenKind::TK_TIMES},
        {"each",        TokenKind::TK_EACH},
        {"next",        TokenKind::TK_NEXT},
        {"prev",        TokenKind::TK_PREV},
        {"loop_if",     TokenKind::TK_LOOP_IF},
        {"loop_while",  TokenKind::TK_LOOP_WHILE},
        {"loop_for",    TokenKind::TK_LOOP_FOR},
        {"loop_until",  TokenKind::TK_LOOP_UNTIL},
        {"infinite",    TokenKind::TK_INFINITE},
        // Math keywords
        {"abs",         TokenKind::TK_MATH_ABS},
        {"sqrt",        TokenKind::TK_MATH_SQRT},
        {"pow",         TokenKind::TK_MATH_POW},
        {"mod",         TokenKind::TK_MATH_MOD},
        {"sin",         TokenKind::TK_MATH_SIN},
        {"cos",         TokenKind::TK_MATH_COS},
        {"tan",         TokenKind::TK_MATH_TAN},
        {"asin",        TokenKind::TK_MATH_ASIN},
        {"acos",        TokenKind::TK_MATH_ACOS},
        {"atan",        TokenKind::TK_MATH_ATAN},
        {"atan2",       TokenKind::TK_MATH_ATAN2},
        {"log",         TokenKind::TK_MATH_LOG},
        {"log2",        TokenKind::TK_MATH_LOG2},
        {"log10",       TokenKind::TK_MATH_LOG10},
        {"exp",         TokenKind::TK_MATH_EXP},
        {"ceil",        TokenKind::TK_MATH_CEIL},
        {"floor",       TokenKind::TK_MATH_FLOOR},
        {"round",       TokenKind::TK_MATH_ROUND},
        {"trunc",       TokenKind::TK_MATH_TRUNC},
        {"frac",        TokenKind::TK_MATH_FRAC},
        {"hypot",       TokenKind::TK_MATH_HYPOT},
        {"clamp",       TokenKind::TK_MATH_CLAMP},
        {"lerp",        TokenKind::TK_MATH_LERP},
        {"min",         TokenKind::TK_MATH_MIN},
        {"max",         TokenKind::TK_MATH_MAX},
        {"sum",         TokenKind::TK_MATH_SUM},
        {"avg",         TokenKind::TK_MATH_AVG},
        {"median",      TokenKind::TK_MATH_MEDIAN},
        {"stddev",      TokenKind::TK_MATH_STDDEV},
        {"variance",    TokenKind::TK_MATH_VARIANCE},
        {"dot",         TokenKind::TK_MATH_DOT},
        {"cross",       TokenKind::TK_MATH_CROSS},
        {"norm",        TokenKind::TK_MATH_NORM},
        {"matmul",      TokenKind::TK_MATH_MATRIX_MUL},
        {"matinv",      TokenKind::TK_MATH_MATRIX_INV},
        {"matdet",      TokenKind::TK_MATH_MATRIX_DET},
        {"mattrans",    TokenKind::TK_MATH_MATRIX_TRANS},
        {"fft",         TokenKind::TK_MATH_FFT},
        {"ifft",        TokenKind::TK_MATH_IFFT},
        {"conv",        TokenKind::TK_MATH_CONV},
        {"corr",        TokenKind::TK_MATH_CORR},
        {"deriv",       TokenKind::TK_MATH_DERIV},
        {"integral",    TokenKind::TK_MATH_INTEGRAL},
        {"solve",       TokenKind::TK_MATH_SOLVE},
        {"factorial",   TokenKind::TK_MATH_FACTORIAL},
        {"gcd",         TokenKind::TK_MATH_GCD},
        {"lcm",         TokenKind::TK_MATH_LCM},
        {"prime",       TokenKind::TK_MATH_PRIME},
        // String
        {"strlen",      TokenKind::TK_STR_LEN},
        {"strupper",    TokenKind::TK_STR_UPPER},
        {"strlower",    TokenKind::TK_STR_LOWER},
        {"strtrim",     TokenKind::TK_STR_TRIM},
        {"strconcat",   TokenKind::TK_STR_CONCAT},
        {"strslice",    TokenKind::TK_STR_SLICE},
        {"strfind",     TokenKind::TK_STR_FIND},
        {"strreplace",  TokenKind::TK_STR_REPLACE},
        {"strjoin",     TokenKind::TK_STR_JOIN},
        {"strstart",    TokenKind::TK_STR_STARTS},
        {"strend",      TokenKind::TK_STR_ENDS},
        {"strhash",     TokenKind::TK_STR_HASH},
        {"strformat",   TokenKind::TK_STR_FORMAT},
        {"strtoint",    TokenKind::TK_STR_PARSE_INT},
        {"strtofloat",  TokenKind::TK_STR_PARSE_FLOAT},
        {"tob64",       TokenKind::TK_STR_TO_BASE64},
        {"fromb64",     TokenKind::TK_STR_FROM_BASE64},
        {"tohex",       TokenKind::TK_STR_TO_HEX},
        {"fromhex",     TokenKind::TK_STR_FROM_HEX},
        // Data
        {"array",       TokenKind::TK_DATA_ARRAY},
        {"list",        TokenKind::TK_DATA_LIST},
        {"map",         TokenKind::TK_DATA_MAP},
        {"set",         TokenKind::TK_DATA_SET},
        {"queue",       TokenKind::TK_DATA_QUEUE},
        {"stack",       TokenKind::TK_DATA_STACK},
        {"tuple",       TokenKind::TK_DATA_TUPLE},
        {"struct",      TokenKind::TK_DATA_STRUCT},
        {"matrix",      TokenKind::TK_DATA_MATRIX},
        {"tensor",      TokenKind::TK_DATA_TENSOR},
        {"stream",      TokenKind::TK_DATA_STREAM},
        {"buffer",      TokenKind::TK_DATA_BUFFER},
        {"slice",       TokenKind::TK_DATA_SLICE},
        {"table",       TokenKind::TK_DATA_TABLE},
        {"sort",        TokenKind::TK_DATA_SORT},
        {"filter",      TokenKind::TK_DATA_FILTER},
        // File / Dir
        {"fopen",       TokenKind::TK_FILE_OPEN},
        {"fclose",      TokenKind::TK_FILE_CLOSE},
        {"fread",       TokenKind::TK_FILE_READ},
        {"fwrite",      TokenKind::TK_FILE_WRITE},
        {"fappend",     TokenKind::TK_FILE_APPEND},
        {"fexists",     TokenKind::TK_FILE_EXISTS},
        {"fdelete",     TokenKind::TK_FILE_DELETE},
        {"frename",     TokenKind::TK_FILE_RENAME},
        {"fcopy",       TokenKind::TK_FILE_COPY},
        {"fsize",       TokenKind::TK_FILE_SIZE},
        {"freadall",    TokenKind::TK_FILE_READ_ALL},
        {"fwriteall",   TokenKind::TK_FILE_WRITE_ALL},
        {"freadlines",  TokenKind::TK_FILE_READ_LINES},
        {"readjson",    TokenKind::TK_FILE_READ_JSON},
        {"writejson",   TokenKind::TK_FILE_WRITE_JSON},
        {"dircreate",   TokenKind::TK_DIR_CREATE},
        {"dirlist",     TokenKind::TK_DIR_LIST},
        {"direxists",   TokenKind::TK_DIR_EXISTS},
        {"dirwalk",     TokenKind::TK_DIR_WALK},
        {"dirglob",     TokenKind::TK_DIR_GLOB},
        {"pathjoin",    TokenKind::TK_PATH_JOIN},
        {"pathext",     TokenKind::TK_PATH_EXT},
        {"pathbasename",TokenKind::TK_PATH_BASENAME},
        // CPU ctrl
        {"cpu_fence",   TokenKind::TK_CPU_FENCE},
        {"cpu_pause",   TokenKind::TK_CPU_PAUSE},
        {"cpu_rdtsc",   TokenKind::TK_CPU_RDTSC},
        {"cpu_cores",   TokenKind::TK_CPU_CORES},
        {"cpu_freq",    TokenKind::TK_CPU_FREQ},
        {"cpu_syscall", TokenKind::TK_CPU_SYSCALL},
        {"cpu_lock",    TokenKind::TK_CPU_LOCK},
        {"cpu_unlock",  TokenKind::TK_CPU_UNLOCK},
        {"cpu_sleep",   TokenKind::TK_CPU_SLEEP_NS},
        {"cpu_nop",     TokenKind::TK_CPU_NOP},
        {"cpu_atomic_add",  TokenKind::TK_CPU_ATOMIC_ADD},
        {"cpu_atomic_cas",  TokenKind::TK_CPU_ATOMIC_CAS},
        // Memory
        {"memalloc",    TokenKind::TK_MEM_ALLOC},
        {"memfree",     TokenKind::TK_MEM_FREE},
        {"memcopy",     TokenKind::TK_MEM_COPY},
        {"memzero",     TokenKind::TK_MEM_ZERO},
        {"mempool",     TokenKind::TK_MEM_POOL_CREATE},
        {"memarena",    TokenKind::TK_MEM_ARENA_CREATE},
        {"memtotal",    TokenKind::TK_MEM_TOTAL},
        {"memused",     TokenKind::TK_MEM_USED},
        {"memstat",     TokenKind::TK_MEM_STAT},
        // Hardware
        {"hw_read",     TokenKind::TK_HW_READ},
        {"hw_write",    TokenKind::TK_HW_WRITE},
        {"hw_mmap",     TokenKind::TK_HW_MMAP},
        {"hw_munmap",   TokenKind::TK_HW_MUNMAP},
        {"hw_ioctl",    TokenKind::TK_HW_IOCTL},
        {"hw_irq",      TokenKind::TK_HW_IRQ_REGISTER},
        {"hw_timer",    TokenKind::TK_HW_TIMER_SET},
        {"hw_gpio_set", TokenKind::TK_HW_GPIO_SET},
        {"hw_gpio_get", TokenKind::TK_HW_GPIO_GET},
        {"hw_reset",    TokenKind::TK_HW_RESET},
        {"hw_shutdown", TokenKind::TK_HW_SHUTDOWN},
        // GPU
        {"gpu_init",    TokenKind::TK_GPU_INIT},
        {"gpu_draw",    TokenKind::TK_GPU_DRAW},
        {"gpu_dispatch",TokenKind::TK_GPU_DISPATCH},
        {"gpu_shader",  TokenKind::TK_GPU_SHADER},
        {"gpu_buffer",  TokenKind::TK_GPU_BUFFER_CREATE},
        {"gpu_texture", TokenKind::TK_GPU_TEXTURE_CREATE},
        {"gpu_clear",   TokenKind::TK_GPU_CLEAR},
        {"gpu_fence",   TokenKind::TK_GPU_FENCE},
        {"gpu_wait",    TokenKind::TK_GPU_WAIT},
        {"gpu_mesh",    TokenKind::TK_GPU_R_MESH},
        {"gpu_light",   TokenKind::TK_GPU_R_LIGHT},
        {"gpu_shadow",  TokenKind::TK_GPU_R_SHADOW},
        {"gpu_bloom",   TokenKind::TK_GPU_R_BLOOM},
        {"gpu_hdr",     TokenKind::TK_GPU_R_HDR},
        {"gpu_present", TokenKind::TK_GPU_R_PRESENT},
        // ASM block
        {"asm_block",   TokenKind::TK_ASM_BLOCK},
        {"asm_emit",    TokenKind::TK_ASM_EMIT},
        // C++ interop
        {"cpp_include", TokenKind::TK_CPP_INCLUDE},
        {"cpp_call",    TokenKind::TK_CPP_CALL},
        {"cpp_class",   TokenKind::TK_CPP_CLASS},
        {"cpp_thread",  TokenKind::TK_CPP_THREAD},
        {"cpp_async",   TokenKind::TK_CPP_ASYNC},
        {"cpp_atomic",  TokenKind::TK_CPP_ATOMIC},
        {"cpp_simd",    TokenKind::TK_CPP_SIMD},
        // util / GPUrender prefixes
        {"util",        TokenKind::TK_UTIL},
        {"GPUrender",   TokenKind::TK_GPU_RENDER},
        // AI / ML
        {"ml_forward",  TokenKind::TK_ML_OP},
        // Text manipulation
        {"txt_tokenize",TokenKind::TK_TXT_TOKENIZE},
        {"txt_ngram",   TokenKind::TK_TXT_NGRAM},
        {"txt_tfidf",   TokenKind::TK_TXT_TFIDF},
        {"txt_encode",  TokenKind::TK_TXT_ENCRYPT},
        {"txt_decode",  TokenKind::TK_TXT_DECRYPT},
        {"txt_diff",    TokenKind::TK_TXT_DIFF},
        {"txt_editdist",TokenKind::TK_TXT_EDIT_DIST},
        {"camelcase",   TokenKind::TK_TXT_CAMEL_CASE},
        {"snakecase",   TokenKind::TK_TXT_SNAKE_CASE},
        {"pascalcase",  TokenKind::TK_TXT_PASCAL_CASE},
        // ---- OOP keywords (v1.2) ----
        {"class",          TokenKind::TK_OOP_CLASS},
        {"object",         TokenKind::TK_OOP_OBJECT},
        {"method",         TokenKind::TK_OOP_METHOD},
        {"new",            TokenKind::TK_OOP_NEW},
        {"delete",         TokenKind::TK_OOP_DELETE},
        {"this",           TokenKind::TK_OOP_THIS},
        {"self",           TokenKind::TK_OOP_SELF},
        {"super",          TokenKind::TK_OOP_SUPER},
        {"extends",        TokenKind::TK_OOP_EXTENDS},
        {"implements",     TokenKind::TK_OOP_IMPLEMENTS},
        {"interface",      TokenKind::TK_OOP_INTERFACE},
        {"abstract",       TokenKind::TK_OOP_ABSTRACT},
        {"override",       TokenKind::TK_OOP_OVERRIDE},
        {"sealed",         TokenKind::TK_OOP_SEALED},
        {"final",          TokenKind::TK_OOP_FINAL},
        {"public",         TokenKind::TK_OOP_PUBLIC},
        {"private",        TokenKind::TK_OOP_PRIVATE},
        {"protected",      TokenKind::TK_OOP_PROTECTED},
        {"namespace",      TokenKind::TK_OOP_NAMESPACE},
        {"typeof",         TokenKind::TK_OOP_TYPEOF},
        {"instanceof",     TokenKind::TK_OOP_INSTANCEOF},
        {"cast",           TokenKind::TK_OOP_CAST},
        {"as",             TokenKind::TK_OOP_AS},
        {"is",             TokenKind::TK_OOP_IS},
        {"init",           TokenKind::TK_OOP_INIT},
        {"deinit",         TokenKind::TK_OOP_DEINIT},
        {"getter",         TokenKind::TK_OOP_GETTER},
        {"setter",         TokenKind::TK_OOP_SETTER},
        {"classvar",       TokenKind::TK_OOP_CLASS_VAR},
        {"staticmethod",   TokenKind::TK_OOP_STATIC_METHOD},

        // ---- Inline C++ (v1.2) ----
        {"inline_cpp",       TokenKind::TK_CPP_INLINE},
        {"inline_cpp_block", TokenKind::TK_CPP_INLINE_BLOCK},

        // ---- Graphic Renderer Bridge (v1.2) ----
        {"gfx_load",    TokenKind::TK_GFXRENDER_LOAD},
        {"gfx_detect",  TokenKind::TK_GFXRENDER_DETECT},
        {"gfx_call",    TokenKind::TK_GFXRENDER_CALL},
        {"gfx_pass",    TokenKind::TK_GFXRENDER_PASS},
        {"gfx_sync",    TokenKind::TK_GFXRENDER_SYNC},

        // ---- Low-level HW control (v1.2 — 34 new) ----
        {"hw_reg_read",       TokenKind::TK_HW_REG_READ},
        {"hw_reg_write",      TokenKind::TK_HW_REG_WRITE},
        {"hw_port_in",        TokenKind::TK_HW_PORT_IN},
        {"hw_port_out",       TokenKind::TK_HW_PORT_OUT},
        {"hw_mmio_map",       TokenKind::TK_HW_MMIO_MAP},
        {"hw_mmio_unmap",     TokenKind::TK_HW_MMIO_UNMAP},
        {"hw_cache_inv",      TokenKind::TK_HW_CACHE_INV},
        {"hw_cache_clean",    TokenKind::TK_HW_CACHE_CLEAN},
        {"hw_tlb_inv",        TokenKind::TK_HW_TLB_INV},
        {"hw_fence_sy",       TokenKind::TK_HW_FENCE_SY},
        {"hw_fence_st",       TokenKind::TK_HW_FENCE_ST},
        {"hw_fence_ld",       TokenKind::TK_HW_FENCE_LD},
        {"hw_barrier_isb",    TokenKind::TK_HW_BARRIER_ISB},
        {"hw_barrier_dsb",    TokenKind::TK_HW_BARRIER_DSB},
        {"hw_barrier_dmb",    TokenKind::TK_HW_BARRIER_DMB},
        {"hw_prefetch_l1",    TokenKind::TK_HW_PREFETCH_L1},
        {"hw_prefetch_l2",    TokenKind::TK_HW_PREFETCH_L2},
        {"hw_prefetch_l3",    TokenKind::TK_HW_PREFETCH_L3},
        {"hw_atomic_or",      TokenKind::TK_HW_ATOMIC_OR},
        {"hw_atomic_and",     TokenKind::TK_HW_ATOMIC_AND},
        {"hw_atomic_xor",     TokenKind::TK_HW_ATOMIC_XOR},
        {"hw_atomic_nand",    TokenKind::TK_HW_ATOMIC_NAND},
        {"hw_atomic_min",     TokenKind::TK_HW_ATOMIC_MIN},
        {"hw_atomic_max",     TokenKind::TK_HW_ATOMIC_MAX},
        {"hw_spinlock_init",  TokenKind::TK_HW_SPINLOCK_INIT},
        {"hw_spinlock_lock",  TokenKind::TK_HW_SPINLOCK_LOCK},
        {"hw_spinlock_unlock",TokenKind::TK_HW_SPINLOCK_UNLOCK},
        {"hw_spinlock_try",   TokenKind::TK_HW_SPINLOCK_TRY},
        {"hw_cas_loop",       TokenKind::TK_HW_CAS_LOOP},
        {"hw_ll_sc",          TokenKind::TK_HW_LL_SC},
        {"hw_load_acquire",   TokenKind::TK_HW_LOAD_ACQUIRE},
        {"hw_store_release",  TokenKind::TK_HW_STORE_RELEASE},
        {"hw_wfe",            TokenKind::TK_HW_WFE},
        {"hw_sev",            TokenKind::TK_HW_SEV},

    };
    return KW;
}

// ============================================================
//  CONSTRUCTOR
// ============================================================
Lexer::Lexer(std::string source, const char* filename)
    : source_(std::move(source)), filename_(filename) {
    indent_stack_.push_back(0);
}

// ============================================================
//  HELPERS
// ============================================================
char Lexer::current() const {
    if (at_end()) return '\0';
    return source_[pos_];
}

char Lexer::peek(usize offset) const {
    usize idx = pos_ + offset;
    if (idx >= source_.size()) return '\0';
    return source_[idx];
}

char Lexer::advance() {
    char c = source_[pos_++];
    if (c == '\n') { ++line_; col_ = 1; }
    else           { ++col_; }
    return c;
}

bool Lexer::match(char c) {
    if (at_end() || source_[pos_] != c) return false;
    advance();
    return true;
}

bool Lexer::at_end() const {
    return pos_ >= source_.size();
}

SourceLoc Lexer::make_loc(u32 line, u32 col, u32 off) const {
    return SourceLoc{line, col, off, filename_};
}

void Lexer::push_error(const std::string& msg, SourceLoc loc) {
    errors_.emplace_back(QErrorKind::QE_SYNTAX, msg, loc);
}

// ============================================================
//  SKIP WHITESPACE AND COMMENTS
// ============================================================
void Lexer::skip_whitespace_and_comments() {
    while (!at_end()) {
        char c = current();
        if (c == ' ' || c == '\t' || c == '\r') {
            advance();
        } else if (c == '/' && peek() == '/') {
            // Single-line comment
            while (!at_end() && current() != '\n') advance();
        } else if (c == '/' && peek() == '*') {
            // Multi-line comment
            advance(); advance();
            while (!at_end() && !(current() == '*' && peek() == '/')) advance();
            if (!at_end()) { advance(); advance(); }
        } else {
            break;
        }
    }
}

// ============================================================
//  INDENT HANDLING
// ============================================================
void Lexer::handle_indent(u32 new_indent, u32 line, u32 col) {
    u32 top = indent_stack_.back();
    if (new_indent > top) {
        indent_stack_.push_back(new_indent);
        pending_tokens_.push_back(Token(TokenKind::TK_INDENT, make_loc(line, col, pos_), ""));
    } else {
        while (indent_stack_.size() > 1 && indent_stack_.back() > new_indent) {
            indent_stack_.pop_back();
            pending_tokens_.push_back(Token(TokenKind::TK_DEDENT, make_loc(line, col, pos_), ""));
        }
    }
}

// ============================================================
//  NUMBER LEXER
// ============================================================
Token Lexer::lex_number() {
    u32 start_line = line_;
    u32 start_col  = col_ - 1;
    u32 start_off  = (u32)(pos_ - 1);
    std::string raw;
    raw += source_[pos_ - 1];   // already consumed first digit
    
    bool is_float = false;
    bool is_hex   = false;
    bool is_bin   = false;
    
    // Check hex 0x / binary 0b
    if (raw == "0" && !at_end()) {
        if (current() == 'x' || current() == 'X') {
            raw += advance();
            is_hex = true;
            while (!at_end() && std::isxdigit(current())) raw += advance();
        } else if (current() == 'b' || current() == 'B') {
            raw += advance();
            is_bin = true;
            while (!at_end() && (current() == '0' || current() == '1')) raw += advance();
        }
    }
    
    if (!is_hex && !is_bin) {
        while (!at_end() && std::isdigit(current())) raw += advance();
        if (!at_end() && current() == '.' && std::isdigit(peek())) {
            is_float = true;
            raw += advance();   // '.'
            while (!at_end() && std::isdigit(current())) raw += advance();
        }
        if (!at_end() && (current() == 'e' || current() == 'E')) {
            is_float = true;
            raw += advance();
            if (!at_end() && (current() == '+' || current() == '-')) raw += advance();
            while (!at_end() && std::isdigit(current())) raw += advance();
        }
        // Optional suffix f / L
        if (!at_end() && (current() == 'f' || current() == 'F')) { advance(); is_float = true; }
        else if (!at_end() && (current() == 'L' || current() == 'l')) advance();
    }
    
    auto loc = make_loc(start_line, start_col, start_off);
    Token t(is_float ? TokenKind::TK_FLOAT_LIT : TokenKind::TK_INT_LIT, loc, raw);
    
    if (is_float) {
        t.float_val = std::stod(raw);
    } else if (is_hex) {
        t.int_val = static_cast<i64>(std::stoull(raw, nullptr, 16));
    } else if (is_bin) {
        // strip '0b'
        std::string bin_part = raw.substr(2);
        t.int_val = static_cast<i64>(std::stoull(bin_part, nullptr, 2));
    } else {
        t.int_val = std::stoll(raw);
    }
    return t;
}

// ============================================================
//  STRING LEXER
// ============================================================
Token Lexer::lex_string() {
    u32 start_line = line_;
    u32 start_col  = col_ - 1;
    u32 start_off  = (u32)(pos_ - 1);
    char quote = source_[pos_ - 1];   // " or '
    
    std::string value;
    bool raw_str = false;
    
    // Triple-quote check
    bool triple = false;
    if (!at_end() && current() == quote && peek() == quote) {
        advance(); advance();
        triple = true;
    }
    
    while (!at_end()) {
        char c = current();
        if (!triple && c == '\n') {
            push_error("Unterminated string literal", make_loc(start_line, start_col, start_off));
            break;
        }
        if (triple) {
            if (c == quote && peek() == quote && peek(2) == quote) {
                advance(); advance(); advance();
                break;
            }
        } else {
            if (c == quote) { advance(); break; }
        }
        
        if (c == '\\' && !triple) {
            advance();
            char esc = advance();
            switch (esc) {
                case 'n':  value += '\n'; break;
                case 't':  value += '\t'; break;
                case 'r':  value += '\r'; break;
                case '\\': value += '\\'; break;
                case '"':  value += '"';  break;
                case '\'': value += '\''; break;
                case '0':  value += '\0'; break;
                case 'x': {
                    // \xNN
                    std::string hx;
                    if (!at_end()) hx += advance();
                    if (!at_end()) hx += advance();
                    value += (char)std::stoi(hx, nullptr, 16);
                    break;
                }
                default:
                    value += '\\';
                    value += esc;
                    break;
            }
        } else {
            value += advance();
        }
    }
    
    return Token(TokenKind::TK_STRING_LIT, make_loc(start_line, start_col, start_off), value);
}

// ============================================================
//  IDENTIFIER / KEYWORD LEXER
// ============================================================
Token Lexer::lex_identifier_or_keyword() {
    u32 start_line = line_;
    u32 start_col  = col_ - 1;
    u32 start_off  = (u32)(pos_ - 1);
    std::string ident;
    ident += source_[pos_ - 1];
    
    while (!at_end() && (std::isalnum(current()) || current() == '_')) {
        ident += advance();
    }
    
    auto loc = make_loc(start_line, start_col, start_off);
    
    // Special: "int" followed by " main():"
    if (ident == "int") {
        // Look ahead for " main():"
        usize save_pos = pos_;
        while (!at_end() && source_[pos_] == ' ') pos_++;
        if (pos_ < source_.size() && source_.substr(pos_, 7) == "main():") {
            pos_ += 7;
            col_ += 7 + (u32)(pos_ - save_pos);
            return Token(TokenKind::TK_INT_MAIN, loc, "int main():");
        }
        // Restore and treat as identifier
        pos_ = save_pos;
    }
    
    // Check end!
    if (ident == "end" && !at_end() && current() == '!') {
        advance();
        return Token(TokenKind::TK_END_BANG, loc, "end!");
    }
    
    // keyword lookup
    const auto& kw = keyword_map();
    auto it = kw.find(ident);
    if (it != kw.end()) {
        return Token(it->second, loc, ident);
    }
    
    return Token(TokenKind::TK_IDENT, loc, ident);
}

// ============================================================
//  SYMBOL LEXER
//  Handles all Quartz symbols: @#$_&-+()/*"':;!?~'"  :: ::
// ============================================================
Token Lexer::lex_symbol() {
    u32 start_line = line_;
    u32 start_col  = col_ - 1;
    u32 start_off  = (u32)(pos_ - 1);
    char c = source_[pos_ - 1];
    auto loc = make_loc(start_line, start_col, start_off);
    
    switch (c) {
        case '+':
            if (match('=')) return Token(TokenKind::TK_PLUS_ASSIGN, loc, "+=");
            return Token(TokenKind::TK_PLUS, loc, "+");
        case '-':
            if (match('>')) return Token(TokenKind::TK_ARROW, loc, "->");
            if (match('=')) return Token(TokenKind::TK_MINUS_ASSIGN, loc, "-=");
            return Token(TokenKind::TK_MINUS, loc, "-");
        case '*':
            if (match('=')) return Token(TokenKind::TK_STAR_ASSIGN, loc, "*=");
            return Token(TokenKind::TK_STAR, loc, "*");
        case '/':
            if (match('=')) return Token(TokenKind::TK_SLASH_ASSIGN, loc, "/=");
            return Token(TokenKind::TK_SLASH, loc, "/");
        case '%': return Token(TokenKind::TK_PERCENT, loc, "%");
        case '^': return Token(TokenKind::TK_CARET, loc, "^");
        case '&': return Token(TokenKind::TK_AMP, loc, "&");
        case '|': return Token(TokenKind::TK_PIPE, loc, "|");
        case '~': return Token(TokenKind::TK_TILDE, loc, "~");
        case '!':
            if (match('=')) return Token(TokenKind::TK_NEQ, loc, "!=");
            return Token(TokenKind::TK_BANG, loc, "!");
        case '?': return Token(TokenKind::TK_QUESTION, loc, "?");
        case '=':
            if (match('=')) return Token(TokenKind::TK_EQ, loc, "==");
            return Token(TokenKind::TK_ASSIGN, loc, "=");
        case '<':
            if (match('<')) return Token(TokenKind::TK_LSHIFT, loc, "<<");
            if (match('=')) return Token(TokenKind::TK_LEQ, loc, "<=");
            return Token(TokenKind::TK_LT, loc, "<");
        case '>':
            if (match('>')) return Token(TokenKind::TK_RSHIFT, loc, ">>");
            if (match('=')) return Token(TokenKind::TK_GEQ, loc, ">=");
            return Token(TokenKind::TK_GT, loc, ">");
        case ':':
            if (match(':')) return Token(TokenKind::TK_DOUBLE_COLON, loc, "::");
            return Token(TokenKind::TK_COLON, loc, ":");
        case ';': return Token(TokenKind::TK_SEMICOLON, loc, ";");
        case ',': return Token(TokenKind::TK_COMMA, loc, ",");
        case '.':
            if (match('.') && match('.')) return Token(TokenKind::TK_ELLIPSIS, loc, "...");
            return Token(TokenKind::TK_DOT, loc, ".");
        case '@': return Token(TokenKind::TK_AT, loc, "@");
        case '#': return Token(TokenKind::TK_HASH, loc, "#");
        case '$': return Token(TokenKind::TK_DOLLAR, loc, "$");
        case '_': return Token(TokenKind::TK_UNDERSCORE, loc, "_");
        case '`': return Token(TokenKind::TK_BACKTICK, loc, "`");
        case '(': return Token(TokenKind::TK_LPAREN, loc, "(");
        case ')': return Token(TokenKind::TK_RPAREN, loc, ")");
        case '{': return Token(TokenKind::TK_LBRACE, loc, "{");
        case '}': return Token(TokenKind::TK_RBRACE, loc, "}");
        case '[': return Token(TokenKind::TK_LBRACKET, loc, "[");
        case ']': return Token(TokenKind::TK_RBRACKET, loc, "]");
        case '\n':
            return Token(TokenKind::TK_NEWLINE, loc, "\n");
        default:
            push_error(std::string("Unknown character: ") + c, loc);
            return Token(TokenKind::TK_ERROR, loc, std::string(1, c));
    }
}

// ============================================================
//  NEXT TOKEN
// ============================================================
Token Lexer::next_token() {
    // Drain pending tokens (indent/dedent)
    if (!pending_tokens_.empty()) {
        Token t = pending_tokens_.front();
        pending_tokens_.erase(pending_tokens_.begin());
        return t;
    }
    
    // Handle line-start indentation
    if (at_line_start_) {
        at_line_start_ = false;
        u32 indent = 0;
        u32 save_pos = (u32)pos_;
        u32 save_col = col_;
        while (!at_end() && (current() == ' ' || current() == '\t')) {
            if (current() == '\t') indent += 4;
            else indent++;
            advance();
        }
        // Skip blank lines
        if (!at_end() && current() == '\n') {
            advance();
            at_line_start_ = true;
            return next_token();
        }
        // Skip comment lines
        if (!at_end() && current() == '/' && peek() == '/') {
            while (!at_end() && current() != '\n') advance();
            at_line_start_ = true;
            return next_token();
        }
        if (!at_end()) {
            handle_indent(indent, line_, (u32)(pos_ - save_pos) + 1);
        }
        if (!pending_tokens_.empty()) {
            Token t = pending_tokens_.front();
            pending_tokens_.erase(pending_tokens_.begin());
            return t;
        }
    }
    
    skip_whitespace_and_comments();
    
    if (at_end()) {
        // Emit remaining DEDENTs then EOF
        if (indent_stack_.size() > 1) {
            indent_stack_.pop_back();
            return Token(TokenKind::TK_DEDENT,
                         make_loc(line_, col_, (u32)pos_), "");
        }
        return Token(TokenKind::TK_EOF, make_loc(line_, col_, (u32)pos_), "");
    }
    
    char c = advance();
    
    if (c == '\n') {
        at_line_start_ = true;
        return Token(TokenKind::TK_NEWLINE, make_loc(line_ - 1, col_, (u32)(pos_ - 1)), "\n");
    }
    
    if (std::isdigit(c)) return lex_number();
    if (c == '"' || c == '\'' || c == '\xE2') return lex_string();  // also handle fancy quotes
    if (std::isalpha(c) || c == '_') return lex_identifier_or_keyword();
    
    return lex_symbol();
}

Token Lexer::peek_token() {
    usize save_pos   = pos_;
    u32   save_line  = line_;
    u32   save_col   = col_;
    bool  save_als   = at_line_start_;
    auto  save_pend  = pending_tokens_;
    auto  save_istack = indent_stack_;
    
    Token t = next_token();
    
    pos_             = save_pos;
    line_            = save_line;
    col_             = save_col;
    at_line_start_   = save_als;
    pending_tokens_  = save_pend;
    indent_stack_    = save_istack;
    
    return t;
}

// ============================================================
//  TOKENIZE
// ============================================================
std::vector<Token> Lexer::tokenize() {
    std::vector<Token> tokens;
    tokens.reserve(1024);

    while (true) {
        Token t = next_token();
        if (t.kind == TokenKind::TK_COMMENT) continue;

        // ---- v1.3.1: Raw source capture for inline_cpp_block ----
        // After the keyword token, skip ':' and newline, then capture
        // ALL raw source text until the 'end!' terminator.
        // This preserves the exact C++ code the user wrote — no tokenization
        // artifacts — so GCC receives syntactically correct code.
        if (t.kind == TokenKind::TK_CPP_INLINE_BLOCK) {
            tokens.push_back(t);  // push keyword token

            // Skip ':' and whitespace/newline up to start of block body
            while (pos_ < source_.size() &&
                   (source_[pos_] == ':' || source_[pos_] == ' ' ||
                    source_[pos_] == '\t' || source_[pos_] == '\r' ||
                    source_[pos_] == '\n')) {
                if (source_[pos_] == '\n') { line_++; col_ = 1; }
                pos_++;
            }

            // Capture raw text until "end!" on its own line (or at start of line after ws)
            std::string raw;
            while (pos_ < source_.size()) {
                // Check if current position starts with "end!" (possibly preceded by spaces/tabs)
                size_t check = pos_;
                while (check < source_.size() && (source_[check] == ' ' || source_[check] == '\t')) check++;
                if (source_.substr(check, 4) == "end!") {
                    pos_ = check + 4;  // skip "end!"
                    // Skip rest of line
                    while (pos_ < source_.size() && source_[pos_] != '\n') pos_++;
                    break;
                }
                char c = source_[pos_++];
                if (c == '\n') { line_++; col_ = 1; }
                raw += c;
            }

            // Strip trailing newlines
            while (!raw.empty() && (raw.back()=='\n'||raw.back()=='\r')) raw.pop_back();

            // Emit a TK_STRING_LIT token carrying the raw C++ body
            Token raw_tok;
            raw_tok.kind  = TokenKind::TK_STRING_LIT;
            raw_tok.value = raw;
            raw_tok.loc   = t.loc;
            tokens.push_back(raw_tok);
            continue;
        }

        // ---- v1.3.1: Raw capture for single-line inline_cpp ----
        // inline_cpp: "code;"  → the string literal already contains correct code.
        // But if someone writes: inline_cpp: printf(...);  (no quotes) it breaks.
        // Handle both: quoted string (already works) and unquoted (capture to EOL).
        if (t.kind == TokenKind::TK_CPP_INLINE) {
            tokens.push_back(t);  // push keyword token
            // Skip ':' and spaces
            while (pos_ < source_.size() && (source_[pos_]==':'||source_[pos_]==' '||source_[pos_]=='\t')) pos_++;
            // If next char is '"', normal string lex will handle it on next next_token() call
            // If not quoted, capture raw to end of line
            if (pos_ < source_.size() && source_[pos_] != '"' && source_[pos_] != '\n') {
                std::string raw;
                while (pos_ < source_.size() && source_[pos_] != '\n') raw += source_[pos_++];
                Token raw_tok;
                raw_tok.kind  = TokenKind::TK_STRING_LIT;
                raw_tok.value = raw;
                raw_tok.loc   = t.loc;
                tokens.push_back(raw_tok);
                continue;
            }
            continue;
        }

        tokens.push_back(t);
        if (t.kind == TokenKind::TK_EOF) break;
    }
    return tokens;
}

} // namespace quartz
