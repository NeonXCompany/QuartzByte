#pragma once
#ifndef QUARTZ_TYPES_HPP
#define QUARTZ_TYPES_HPP

#include <cstdint>
#include <cstddef>
#include <string>
#include <vector>
#include <memory>
#include <variant>
#include <optional>
#include <unordered_map>
#include <functional>
#include <array>
#include <chrono>
#include <atomic>

// ============================================================
//  QUARTZ LOW-LEVEL LANGUAGE RUNTIME TYPES
//  Target: ARM64 (v8a/v9a) + x86_64 | Linux
//  License: MIT
// ============================================================

namespace quartz {

// ---- Primitive integer types ----
using i8   = int8_t;
using i16  = int16_t;
using i32  = int32_t;
using i64  = int64_t;
using i128 = __int128;

using u8   = uint8_t;
using u16  = uint16_t;
using u32  = uint32_t;
using u64  = uint64_t;

using f32  = float;
using f64  = double;
using f128 = long double;

using byte  = uint8_t;
using uptr  = uintptr_t;
using sptr  = intptr_t;
using usize = std::size_t;   // moved here — before constexpr usage

// ---- Compile-time constants ----
static constexpr u32 QUARTZ_VERSION_MAJOR = 1;
static constexpr u32 QUARTZ_VERSION_MINOR = 3;
static constexpr u32 QUARTZ_VERSION_PATCH = 1;
static constexpr const char* QUARTZ_VERSION_STR = "1.3.1";

static constexpr usize MAX_IDENTIFIER_LEN  = 512;
static constexpr usize MAX_STRING_LEN      = 1 << 20;  // 1 MB
static constexpr usize MAX_FUNCTION_PARAMS = 128;
static constexpr usize MAX_NEST_DEPTH      = 1024;
static constexpr usize POOL_BLOCK_SIZE     = 4096;
static constexpr usize LOGIC_PRECISION     = 15;       // decimal digits

// ---- Architecture detection ----
#if defined(__aarch64__) || defined(__ARM_ARCH_8A__)
    #define QUARTZ_ARCH_ARM64 1
    #define QUARTZ_ARCH_NAME "arm64"
#elif defined(__x86_64__) || defined(_M_X64)
    #define QUARTZ_ARCH_X86_64 1
    #define QUARTZ_ARCH_NAME "x86_64"
#else
    #error "Quartz: Unsupported architecture. Requires ARM64 or x86_64."
#endif

// ---- SIMD helpers ----
#if defined(QUARTZ_ARCH_ARM64)
    #include <arm_neon.h>
    #define QUARTZ_SIMD_WIDTH 128   // bits
#elif defined(QUARTZ_ARCH_X86_64)
    #include <immintrin.h>
    #define QUARTZ_SIMD_WIDTH 256   // AVX2
#endif

// ---- Branch prediction hints ----
#define QZ_LIKELY(x)   __builtin_expect(!!(x), 1)
#define QZ_UNLIKELY(x) __builtin_expect(!!(x), 0)

// ---- Force-inline / no-inline ----
#define QZ_INLINE    __attribute__((always_inline)) inline
#define QZ_NOINLINE  __attribute__((noinline))
#define QZ_COLD      __attribute__((cold))
#define QZ_HOT       __attribute__((hot))
#define QZ_NORETURN  [[noreturn]]

// ---- Alignment ----
#define QZ_ALIGN(n)  __attribute__((aligned(n)))
#define QZ_CACHE_LINE_SIZE 64

// ---- Unused suppression ----
#define QZ_UNUSED(x) (void)(x)

// (usize defined above near primitive types)

// ============================================================
//  TOKEN TYPES
// ============================================================
enum class TokenKind : u32 {
    // Literals
    TK_INT_LIT = 0,
    TK_FLOAT_LIT,
    TK_STRING_LIT,
    TK_BOOL_LIT,
    TK_NAN,

    // Identifiers
    TK_IDENT,

    // Keywords — control
    TK_IF,
    TK_ELSE,
    TK_THEN,
    TK_FROM,
    TK_WHEN,
    TK_WAIT,
    TK_REVERSE,
    TK_AND,
    TK_OR,
    TK_NOT,

    // Keywords — values
    TK_TRUE,
    TK_FALSE,

    // Keywords — declarations
    TK_VAR,
    TK_FUNC,
    TK_END,         // end!
    TK_RETURN,
    TK_IMPORT,
    TK_USING,

    // Keywords — entry point
    TK_INT_MAIN,    // int main():

    // Keywords — built-ins
    TK_PRINT,
    TK_INPUT,
    TK_SPLIT,
    TK_POINT,
    TK_MOV,
    TK_ADD,
    TK_SAVE,
    TK_UTIL,        // util::
    TK_GPU_RENDER,  // GPUrender::

    // ---- Loop keywords (23) ----
    TK_LOOP,
    TK_FOR,
    TK_WHILE,
    TK_DO,
    TK_REPEAT,
    TK_UNTIL,
    TK_FOREACH,
    TK_BREAK,
    TK_CONTINUE,
    TK_SKIP,
    TK_CYCLE,
    TK_ITER,
    TK_RANGE,
    TK_STEP,
    TK_TIMES,
    TK_EACH,
    TK_NEXT,
    TK_PREV,
    TK_LOOP_IF,
    TK_LOOP_WHILE,
    TK_LOOP_FOR,
    TK_LOOP_UNTIL,
    TK_INFINITE,

    // ---- Math/Logic keywords (56) ----
    TK_MATH_ABS,
    TK_MATH_SQRT,
    TK_MATH_POW,
    TK_MATH_MOD,
    TK_MATH_DIV,
    TK_MATH_MUL,
    TK_MATH_SIN,
    TK_MATH_COS,
    TK_MATH_TAN,
    TK_MATH_ASIN,
    TK_MATH_ACOS,
    TK_MATH_ATAN,
    TK_MATH_ATAN2,
    TK_MATH_LOG,
    TK_MATH_LOG2,
    TK_MATH_LOG10,
    TK_MATH_EXP,
    TK_MATH_CEIL,
    TK_MATH_FLOOR,
    TK_MATH_ROUND,
    TK_MATH_TRUNC,
    TK_MATH_FRAC,
    TK_MATH_HYPOT,
    TK_MATH_CLAMP,
    TK_MATH_LERP,
    TK_MATH_MIN,
    TK_MATH_MAX,
    TK_MATH_SUM,
    TK_MATH_AVG,
    TK_MATH_MEDIAN,
    TK_MATH_STDDEV,
    TK_MATH_VARIANCE,
    TK_MATH_DOT,
    TK_MATH_CROSS,
    TK_MATH_NORM,
    TK_MATH_MATRIX_MUL,
    TK_MATH_MATRIX_INV,
    TK_MATH_MATRIX_DET,
    TK_MATH_MATRIX_TRANS,
    TK_MATH_COMPLEX_ADD,
    TK_MATH_COMPLEX_MUL,
    TK_MATH_COMPLEX_ABS,
    TK_MATH_COMPLEX_CONJ,
    TK_MATH_FFT,
    TK_MATH_IFFT,
    TK_MATH_CONV,
    TK_MATH_CORR,
    TK_MATH_DERIV,
    TK_MATH_INTEGRAL,
    TK_MATH_SOLVE,
    TK_MATH_FACTORIAL,
    TK_MATH_GCD,
    TK_MATH_LCM,
    TK_MATH_PRIME,
    TK_MATH_BITWISE_AND,
    TK_MATH_BITWISE_OR,

    // ---- String/text keywords (45) ----
    TK_STR_LEN,
    TK_STR_UPPER,
    TK_STR_LOWER,
    TK_STR_TRIM,
    TK_STR_LTRIM,
    TK_STR_RTRIM,
    TK_STR_CONCAT,
    TK_STR_SLICE,
    TK_STR_FIND,
    TK_STR_REPLACE,
    TK_STR_SPLIT,
    TK_STR_JOIN,
    TK_STR_STARTS,
    TK_STR_ENDS,
    TK_STR_CONTAINS,
    TK_STR_REPEAT,
    TK_STR_REVERSE,
    TK_STR_PAD_L,
    TK_STR_PAD_R,
    TK_STR_FORMAT,
    TK_STR_PARSE_INT,
    TK_STR_PARSE_FLOAT,
    TK_STR_TO_BYTES,
    TK_STR_FROM_BYTES,
    TK_STR_ENCODE,
    TK_STR_DECODE,
    TK_STR_HASH,
    TK_STR_COMPARE,
    TK_STR_REGEX_MATCH,
    TK_STR_REGEX_FIND,
    TK_STR_REGEX_REPLACE,
    TK_STR_REGEX_SPLIT,
    TK_STR_CHAR_AT,
    TK_STR_CHAR_CODE,
    TK_STR_FROM_CHAR,
    TK_STR_COUNT,
    TK_STR_INSERT,
    TK_STR_DELETE,
    TK_STR_WRAP,
    TK_STR_UNWRAP,
    TK_STR_TO_HEX,
    TK_STR_FROM_HEX,
    TK_STR_TO_BASE64,
    TK_STR_FROM_BASE64,
    TK_STR_SANITIZE,

    // ---- Text manipulation keywords (66) ----
    TK_TXT_TOKENIZE,
    TK_TXT_PARAGRAPH,
    TK_TXT_WORD_COUNT,
    TK_TXT_LINE_COUNT,
    TK_TXT_INDENT,
    TK_TXT_DEDENT,
    TK_TXT_WRAP_LINE,
    TK_TXT_UNWRAP_LINE,
    TK_TXT_TEMPLATE,
    TK_TXT_ESCAPE,
    TK_TXT_UNESCAPE,
    TK_TXT_NORMALIZE,
    TK_TXT_UNICODE_NORM,
    TK_TXT_CODEPOINT,
    TK_TXT_GRAPHEME,
    TK_TXT_CAMEL_CASE,
    TK_TXT_SNAKE_CASE,
    TK_TXT_PASCAL_CASE,
    TK_TXT_KEBAB_CASE,
    TK_TXT_TITLE_CASE,
    TK_TXT_SENTENCE_CASE,
    TK_TXT_SCRAMBLE,
    TK_TXT_ANAGRAM,
    TK_TXT_ROT13,
    TK_TXT_CAESAR,
    TK_TXT_MORSE,
    TK_TXT_BRAILLE,
    TK_TXT_ASCII_ART,
    TK_TXT_DIFF,
    TK_TXT_PATCH,
    TK_TXT_EDIT_DIST,
    TK_TXT_LCS,
    TK_TXT_SOUNDEX,
    TK_TXT_METAPHONE,
    TK_TXT_STEM,
    TK_TXT_LEMMA,
    TK_TXT_NGRAM,
    TK_TXT_BOW,
    TK_TXT_TFIDF,
    TK_TXT_SENTIMENT,
    TK_TXT_LANG_DETECT,
    TK_TXT_TRANSLATE,
    TK_TXT_SUMMARIZE,
    TK_TXT_EXTRACT_NUMS,
    TK_TXT_EXTRACT_DATES,
    TK_TXT_EXTRACT_EMAILS,
    TK_TXT_EXTRACT_URLS,
    TK_TXT_MARKDOWN,
    TK_TXT_HTML_STRIP,
    TK_TXT_JSON_PRETTY,
    TK_TXT_JSON_MINIFY,
    TK_TXT_CSV_PARSE,
    TK_TXT_CSV_BUILD,
    TK_TXT_XML_PARSE,
    TK_TXT_XML_BUILD,
    TK_TXT_TOML_PARSE,
    TK_TXT_YAML_PARSE,
    TK_TXT_COMPRESS,
    TK_TXT_DECOMPRESS,
    TK_TXT_CHECKSUM,
    TK_TXT_ENCRYPT,
    TK_TXT_DECRYPT,
    TK_TXT_ZIP,
    TK_TXT_UNZIP,
    TK_TXT_TAR,
    TK_TXT_UNTAR,

    // ---- CPU control keywords (34) ----
    TK_CPU_FENCE,
    TK_CPU_PAUSE,
    TK_CPU_YIELD,
    TK_CPU_PREFETCH,
    TK_CPU_FLUSH,
    TK_CPU_BARRIER,
    TK_CPU_LOAD,
    TK_CPU_STORE,
    TK_CPU_ATOMIC_ADD,
    TK_CPU_ATOMIC_SUB,
    TK_CPU_ATOMIC_CAS,
    TK_CPU_ATOMIC_SWAP,
    TK_CPU_ATOMIC_LOAD,
    TK_CPU_ATOMIC_STORE,
    TK_CPU_LOCK,
    TK_CPU_UNLOCK,
    TK_CPU_SPIN,
    TK_CPU_SLEEP_NS,
    TK_CPU_RDTSC,
    TK_CPU_CPUID,
    TK_CPU_FREQ,
    TK_CPU_CORES,
    TK_CPU_CACHE_SIZE,
    TK_CPU_BRANCH_HINT,
    TK_CPU_PIPELINE_FLUSH,
    TK_CPU_SPECULATIVE,
    TK_CPU_ZERO_PAGE,
    TK_CPU_TLB_FLUSH,
    TK_CPU_CONTEXT_SAVE,
    TK_CPU_CONTEXT_RESTORE,
    TK_CPU_IRQ_DISABLE,
    TK_CPU_IRQ_ENABLE,
    TK_CPU_SYSCALL,
    TK_CPU_NOP,

    // ---- Hardware / device keywords (59) ----
    TK_HW_READ,
    TK_HW_WRITE,
    TK_HW_MMAP,
    TK_HW_MUNMAP,
    TK_HW_IOCTL,
    TK_HW_DMA_ALLOC,
    TK_HW_DMA_FREE,
    TK_HW_DMA_TRANSFER,
    TK_HW_IRQ_REGISTER,
    TK_HW_IRQ_UNREGISTER,
    TK_HW_TIMER_SET,
    TK_HW_TIMER_GET,
    TK_HW_GPIO_SET,
    TK_HW_GPIO_GET,
    TK_HW_GPIO_DIR,
    TK_HW_I2C_READ,
    TK_HW_I2C_WRITE,
    TK_HW_SPI_TRANSFER,
    TK_HW_UART_READ,
    TK_HW_UART_WRITE,
    TK_HW_USB_OPEN,
    TK_HW_USB_CLOSE,
    TK_HW_USB_READ,
    TK_HW_USB_WRITE,
    TK_HW_NET_OPEN,
    TK_HW_NET_CLOSE,
    TK_HW_NET_SEND,
    TK_HW_NET_RECV,
    TK_HW_SOUND_PLAY,
    TK_HW_SOUND_STOP,
    TK_HW_DISPLAY_OPEN,
    TK_HW_DISPLAY_CLOSE,
    TK_HW_DISPLAY_FLIP,
    TK_HW_INPUT_READ,
    TK_HW_CAMERA_OPEN,
    TK_HW_CAMERA_FRAME,
    TK_HW_ACCEL_READ,
    TK_HW_GYRO_READ,
    TK_HW_MAGNET_READ,
    TK_HW_BARO_READ,
    TK_HW_THERMO_READ,
    TK_HW_POWER_READ,
    TK_HW_POWER_SET,
    TK_HW_WATCHDOG_SET,
    TK_HW_WATCHDOG_KICK,
    TK_HW_RESET,
    TK_HW_SHUTDOWN,
    TK_HW_BOOT,
    TK_HW_FLASH_READ,
    TK_HW_FLASH_WRITE,
    TK_HW_FLASH_ERASE,
    TK_HW_NVRAM_READ,
    TK_HW_NVRAM_WRITE,
    TK_HW_CAN_SEND,
    TK_HW_CAN_RECV,
    TK_HW_ETHERNET_SEND,
    TK_HW_ETHERNET_RECV,
    TK_HW_PCIe_READ,
    TK_HW_PCIe_WRITE,

    // ---- Data keywords (33) ----
    TK_DATA_ARRAY,
    TK_DATA_LIST,
    TK_DATA_MAP,
    TK_DATA_SET,
    TK_DATA_QUEUE,
    TK_DATA_STACK,
    TK_DATA_HEAP,
    TK_DATA_DEQUE,
    TK_DATA_TUPLE,
    TK_DATA_STRUCT,
    TK_DATA_ENUM,
    TK_DATA_UNION,
    TK_DATA_BITSET,
    TK_DATA_RING,
    TK_DATA_GRAPH,
    TK_DATA_TREE,
    TK_DATA_TRIE,
    TK_DATA_MATRIX,
    TK_DATA_TENSOR,
    TK_DATA_SPARSE,
    TK_DATA_STREAM,
    TK_DATA_CHANNEL,
    TK_DATA_PIPE,
    TK_DATA_BUFFER,
    TK_DATA_SLICE,
    TK_DATA_VIEW,
    TK_DATA_BLOB,
    TK_DATA_FRAME,
    TK_DATA_TABLE,
    TK_DATA_INDEX,
    TK_DATA_SORT,
    TK_DATA_FILTER,
    TK_DATA_MAP_FN,

    // ---- File/folder keywords (77) ----
    TK_FILE_OPEN,
    TK_FILE_CLOSE,
    TK_FILE_READ,
    TK_FILE_WRITE,
    TK_FILE_APPEND,
    TK_FILE_SEEK,
    TK_FILE_TELL,
    TK_FILE_SIZE,
    TK_FILE_EXISTS,
    TK_FILE_DELETE,
    TK_FILE_RENAME,
    TK_FILE_COPY,
    TK_FILE_MOVE,
    TK_FILE_STAT,
    TK_FILE_CHMOD,
    TK_FILE_CHOWN,
    TK_FILE_LOCK,
    TK_FILE_UNLOCK,
    TK_FILE_FLUSH,
    TK_FILE_SYNC,
    TK_FILE_TRUNC,
    TK_FILE_READ_ALL,
    TK_FILE_WRITE_ALL,
    TK_FILE_READ_LINE,
    TK_FILE_READ_LINES,
    TK_FILE_WRITE_LINE,
    TK_FILE_READ_BYTES,
    TK_FILE_WRITE_BYTES,
    TK_FILE_READ_JSON,
    TK_FILE_WRITE_JSON,
    TK_FILE_READ_CSV,
    TK_FILE_WRITE_CSV,
    TK_FILE_READ_BINARY,
    TK_FILE_WRITE_BINARY,
    TK_FILE_CHECKSUM,
    TK_FILE_HASH,
    TK_FILE_COMPRESS,
    TK_FILE_DECOMPRESS,
    TK_FILE_ENCRYPT,
    TK_FILE_DECRYPT,
    TK_DIR_CREATE,
    TK_DIR_DELETE,
    TK_DIR_LIST,
    TK_DIR_EXISTS,
    TK_DIR_RENAME,
    TK_DIR_COPY,
    TK_DIR_MOVE,
    TK_DIR_STAT,
    TK_DIR_CHMOD,
    TK_DIR_CHOWN,
    TK_DIR_WALK,
    TK_DIR_GLOB,
    TK_DIR_WATCH,
    TK_DIR_UNWATCH,
    TK_DIR_TEMP,
    TK_DIR_HOME,
    TK_DIR_CWD,
    TK_DIR_CD,
    TK_PATH_JOIN,
    TK_PATH_SPLIT,
    TK_PATH_BASENAME,
    TK_PATH_DIRNAME,
    TK_PATH_EXT,
    TK_PATH_STEM,
    TK_PATH_ABSOLUTE,
    TK_PATH_RELATIVE,
    TK_PATH_NORMALIZE,
    TK_PATH_IS_ABS,
    TK_PATH_IS_REL,
    TK_PATH_EXISTS,
    TK_PATH_IS_DIR,
    TK_PATH_IS_FILE,
    TK_PATH_IS_LINK,
    TK_PATH_LINK,
    TK_PATH_UNLINK,
    TK_PATH_SYMLINK,

    // ---- ASM keywords (12) ----
    TK_ASM_BLOCK,
    TK_ASM_REG,
    TK_ASM_MEM,
    TK_ASM_LABEL,
    TK_ASM_JUMP,
    TK_ASM_CALL,
    TK_ASM_RET,
    TK_ASM_PUSH,
    TK_ASM_POP,
    TK_ASM_NOP,
    TK_ASM_HALT,
    TK_ASM_EMIT,

    // ---- GPU control keywords (54) ----
    TK_GPU_INIT,
    TK_GPU_DESTROY,
    TK_GPU_DEVICE,
    TK_GPU_CONTEXT,
    TK_GPU_QUEUE,
    TK_GPU_FENCE,
    TK_GPU_SEMAPHORE,
    TK_GPU_COMMAND_BUFFER,
    TK_GPU_SUBMIT,
    TK_GPU_WAIT,
    TK_GPU_SHADER,
    TK_GPU_PIPELINE,
    TK_GPU_RENDERPASS,
    TK_GPU_FRAMEBUFFER,
    TK_GPU_VIEWPORT,
    TK_GPU_SCISSOR,
    TK_GPU_DRAW,
    TK_GPU_DRAW_INDEXED,
    TK_GPU_DISPATCH,
    TK_GPU_BLIT,
    TK_GPU_CLEAR,
    TK_GPU_BARRIER_IMG,
    TK_GPU_BARRIER_BUF,
    TK_GPU_BARRIER_MEM,
    TK_GPU_BUFFER_CREATE,
    TK_GPU_BUFFER_DESTROY,
    TK_GPU_BUFFER_UPLOAD,
    TK_GPU_BUFFER_DOWNLOAD,
    TK_GPU_TEXTURE_CREATE,
    TK_GPU_TEXTURE_DESTROY,
    TK_GPU_TEXTURE_UPLOAD,
    TK_GPU_TEXTURE_DOWNLOAD,
    TK_GPU_SAMPLER,
    TK_GPU_DESCRIPTOR_SET,
    TK_GPU_PUSH_CONST,
    TK_GPU_UNIFORM,
    TK_GPU_SSBO,
    TK_GPU_VERTEX_BUF,
    TK_GPU_INDEX_BUF,
    TK_GPU_INSTANCE_BUF,
    TK_GPU_TRANSFORM,
    TK_GPU_MATRIX_PUSH,
    TK_GPU_MATRIX_POP,
    TK_GPU_DEPTH_TEST,
    TK_GPU_STENCIL_TEST,
    TK_GPU_BLEND,
    TK_GPU_CULL,
    TK_GPU_WINDING,
    TK_GPU_RASTERIZE,
    TK_GPU_MULTISAMPLE,
    TK_GPU_OCCLUSION_QUERY,
    TK_GPU_TIMESTAMP_QUERY,
    TK_GPU_PERF_COUNTER,
    TK_GPU_DEBUG_LABEL,

    // ---- GPU render keywords (67) ----
    TK_GPU_R_MESH,
    TK_GPU_R_SPRITE,
    TK_GPU_R_SKYBOX,
    TK_GPU_R_SHADOW,
    TK_GPU_R_LIGHT,
    TK_GPU_R_AMBIENT,
    TK_GPU_R_DIFFUSE,
    TK_GPU_R_SPECULAR,
    TK_GPU_R_EMISSIVE,
    TK_GPU_R_PBR,
    TK_GPU_R_IBL,
    TK_GPU_R_SSAO,
    TK_GPU_R_BLOOM,
    TK_GPU_R_DOF,
    TK_GPU_R_MOTION_BLUR,
    TK_GPU_R_FXAA,
    TK_GPU_R_TAA,
    TK_GPU_R_SMAA,
    TK_GPU_R_HDR,
    TK_GPU_R_TONEMAP,
    TK_GPU_R_GAMMA,
    TK_GPU_R_COLOR_GRADE,
    TK_GPU_R_FOG,
    TK_GPU_R_PARTICLES,
    TK_GPU_R_DECAL,
    TK_GPU_R_OUTLINE,
    TK_GPU_R_WIREFRAME,
    TK_GPU_R_BOUNDING_BOX,
    TK_GPU_R_NORMAL_MAP,
    TK_GPU_R_PARALLAX,
    TK_GPU_R_DISPLACEMENT,
    TK_GPU_R_TESSELLATION,
    TK_GPU_R_GEOMETRY_SHADER,
    TK_GPU_R_INSTANCE,
    TK_GPU_R_BATCH,
    TK_GPU_R_BILLBOARD,
    TK_GPU_R_TERRAIN,
    TK_GPU_R_WATER,
    TK_GPU_R_FIRE,
    TK_GPU_R_SMOKE,
    TK_GPU_R_EXPLOSION,
    TK_GPU_R_LENS_FLARE,
    TK_GPU_R_GOD_RAY,
    TK_GPU_R_REFLECTION,
    TK_GPU_R_REFRACTION,
    TK_GPU_R_SUBSURFACE,
    TK_GPU_R_HAIR,
    TK_GPU_R_CLOTH,
    TK_GPU_R_FLUID,
    TK_GPU_R_VOXEL,
    TK_GPU_R_RAYCAST,
    TK_GPU_R_PATH_TRACE,
    TK_GPU_R_DENOISE,
    TK_GPU_R_UI,
    TK_GPU_R_TEXT,
    TK_GPU_R_ICON,
    TK_GPU_R_CURSOR,
    TK_GPU_R_SCREENSHOT,
    TK_GPU_R_RECORD,
    TK_GPU_R_REPLAY,
    TK_GPU_R_PRESENT,
    TK_GPU_R_SWAP,
    TK_GPU_R_RESIZE,
    TK_GPU_R_FULLSCREEN,
    TK_GPU_R_WINDOWED,
    TK_GPU_R_VSYNC,
    TK_GPU_R_FPS_CAP,
    TK_GPU_R_PERF_HUD,

    // ---- Memory RAM keywords (45) ----
    TK_MEM_ALLOC,
    TK_MEM_FREE,
    TK_MEM_REALLOC,
    TK_MEM_ZERO,
    TK_MEM_COPY,
    TK_MEM_MOVE,
    TK_MEM_SET,
    TK_MEM_COMPARE,
    TK_MEM_FIND,
    TK_MEM_POOL_CREATE,
    TK_MEM_POOL_ALLOC,
    TK_MEM_POOL_FREE,
    TK_MEM_POOL_RESET,
    TK_MEM_POOL_DESTROY,
    TK_MEM_ARENA_CREATE,
    TK_MEM_ARENA_ALLOC,
    TK_MEM_ARENA_RESET,
    TK_MEM_ARENA_DESTROY,
    TK_MEM_STACK_CREATE,
    TK_MEM_STACK_PUSH,
    TK_MEM_STACK_POP,
    TK_MEM_STACK_RESET,
    TK_MEM_GC_COLLECT,
    TK_MEM_GC_PAUSE,
    TK_MEM_GC_RESUME,
    TK_MEM_GC_STATS,
    TK_MEM_PAGES,
    TK_MEM_HUGE_PAGE,
    TK_MEM_LOCK,
    TK_MEM_UNLOCK,
    TK_MEM_PROTECT,
    TK_MEM_UNPROTECT,
    TK_MEM_SHARED,
    TK_MEM_SHARED_FREE,
    TK_MEM_MAP_FILE,
    TK_MEM_UNMAP_FILE,
    TK_MEM_BARRIER,
    TK_MEM_FENCE,
    TK_MEM_PREFETCH,
    TK_MEM_FLUSH_CACHE,
    TK_MEM_TOTAL,
    TK_MEM_USED,
    TK_MEM_FREE_AMOUNT,
    TK_MEM_PEAK,
    TK_MEM_STAT,

    // ---- ML / AI keyword (alias) ----
    TK_ML_OP,

    // ---- Quartz Header (.qh) include ----
    TK_QH_INCLUDE,      // include "myheader.qh"

    // ---- Quartz API (v1.3.1) — 10 networking/backend keywords ----
    TK_API_GET,         // api_get(url)             → HTTP GET
    TK_API_POST,        // api_post(url, body)       → HTTP POST
    TK_API_PUT,         // api_put(url, body)        → HTTP PUT
    TK_API_DELETE,      // api_delete(url)           → HTTP DELETE
    TK_API_ROUTE,       // api_route(method, path, handler) → register route
    TK_API_SERVE,       // api_serve(port)           → start HTTP server
    TK_API_JSON,        // api_json(data)            → serialize/parse JSON
    TK_API_HEADER,      // api_header(key, value)    → set HTTP header
    TK_API_RESPONSE,    // api_response(code, body)  → send HTTP response
    TK_API_MIDDLEWARE,  // api_middleware(handler)   → register middleware

    // ---- C++ interop keywords (89) ----
    TK_CPP_INCLUDE,
    TK_CPP_CALL,
    TK_CPP_CLASS,
    TK_CPP_OBJECT,
    TK_CPP_METHOD,
    TK_CPP_STATIC,
    TK_CPP_VIRTUAL,
    TK_CPP_TEMPLATE,
    TK_CPP_NAMESPACE,
    TK_CPP_USING_NS,
    TK_CPP_TYPEDEF,
    TK_CPP_ENUM_CLASS,
    TK_CPP_STRUCT_BIND,
    TK_CPP_REF,
    TK_CPP_PTR,
    TK_CPP_UNIQUE_PTR,
    TK_CPP_SHARED_PTR,
    TK_CPP_WEAK_PTR,
    TK_CPP_VECTOR,
    TK_CPP_ARRAY,
    TK_CPP_MAP,
    TK_CPP_UNORDERED_MAP,
    TK_CPP_SET,
    TK_CPP_UNORDERED_SET,
    TK_CPP_LIST,
    TK_CPP_DEQUE,
    TK_CPP_QUEUE,
    TK_CPP_STACK,
    TK_CPP_PRIORITY_QUEUE,
    TK_CPP_PAIR,
    TK_CPP_TUPLE,
    TK_CPP_OPTIONAL,
    TK_CPP_VARIANT,
    TK_CPP_ANY,
    TK_CPP_FUNCTION,
    TK_CPP_LAMBDA,
    TK_CPP_THREAD,
    TK_CPP_MUTEX,
    TK_CPP_COND_VAR,
    TK_CPP_ATOMIC,
    TK_CPP_PROMISE,
    TK_CPP_FUTURE,
    TK_CPP_ASYNC,
    TK_CPP_CHRONO,
    TK_CPP_STRING,
    TK_CPP_STRING_VIEW,
    TK_CPP_REGEX,
    TK_CPP_FILESYSTEM,
    TK_CPP_FSTREAM,
    TK_CPP_SSTREAM,
    TK_CPP_IOSTREAM,
    TK_CPP_CASSERT,
    TK_CPP_CMATH,
    TK_CPP_ALGORITHM,
    TK_CPP_NUMERIC,
    TK_CPP_RANDOM,
    TK_CPP_BITSET,
    TK_CPP_COMPLEX,
    TK_CPP_VALARRAY,
    TK_CPP_SPAN,
    TK_CPP_RANGES,
    TK_CPP_CONCEPTS,
    TK_CPP_COROUTINE,
    TK_CPP_FORMAT,
    TK_CPP_PRINT,
    TK_CPP_EXPECTED,
    TK_CPP_MDSPAN,
    TK_CPP_SIMD,
    TK_CPP_EXECUTION,
    TK_CPP_JTHREAD,
    TK_CPP_LATCH,
    TK_CPP_BARRIER,
    TK_CPP_SEMAPHORE,
    TK_CPP_STOP_TOKEN,
    TK_CPP_SOURCE_LOC,
    TK_CPP_STACKTRACE,
    TK_CPP_MEMORY_RESOURCE,
    TK_CPP_POOL_RESOURCE,
    TK_CPP_MONO_RESOURCE,
    TK_CPP_SYNC_STREAM,
    TK_CPP_BIT,
    TK_CPP_ENDIAN,
    TK_CPP_BYTESWAP,
    TK_CPP_POPCOUNT,
    TK_CPP_COUNTR_ZERO,
    TK_CPP_COUNTL_ZERO,
    TK_CPP_ROTL,
    TK_CPP_ROTR,
    TK_CPP_HAS_SINGLE_BIT,
    TK_CPP_BIT_CEIL,
    TK_CPP_BIT_FLOOR,
    TK_CPP_BIT_WIDTH,


    // ---- OOP keywords (v1.2 new) ----
    TK_OOP_CLASS,
    TK_OOP_OBJECT,
    TK_OOP_METHOD,
    TK_OOP_NEW,
    TK_OOP_DELETE,
    TK_OOP_THIS,
    TK_OOP_SUPER,
    TK_OOP_EXTENDS,
    TK_OOP_IMPLEMENTS,
    TK_OOP_INTERFACE,
    TK_OOP_ABSTRACT,
    TK_OOP_OVERRIDE,
    TK_OOP_SEALED,
    TK_OOP_FINAL,
    TK_OOP_PUBLIC,
    TK_OOP_PRIVATE,
    TK_OOP_PROTECTED,
    TK_OOP_NAMESPACE,
    TK_OOP_TYPEOF,
    TK_OOP_INSTANCEOF,
    TK_OOP_CAST,
    TK_OOP_AS,
    TK_OOP_IS,
    TK_OOP_SELF,
    TK_OOP_INIT,
    TK_OOP_DEINIT,
    TK_OOP_GETTER,
    TK_OOP_SETTER,
    TK_OOP_STATIC_METHOD,
    TK_OOP_CLASS_VAR,

    // ---- Inline C++ (v1.2 new) ----
    TK_CPP_INLINE,          // inline_cpp: single-line embedded C++
    TK_CPP_INLINE_BLOCK,    // inline_cpp_block: multi-line embedded C++ block

    // ---- Graphic Renderer Bridge (v1.2 new) ----
    TK_GFXRENDER_LOAD,      // gfx_load — load renderer from integrated_graphic/
    TK_GFXRENDER_DETECT,    // gfx_detect — auto-detect OpenGL/Vulkan renderer
    TK_GFXRENDER_CALL,      // gfx_call — call renderer function
    TK_GFXRENDER_PASS,      // gfx_pass — pass data to renderer
    TK_GFXRENDER_SYNC,      // gfx_sync — sync Quartz/renderer state

    // ---- Low-level hardware control (34 new, v1.2) ----
    TK_HW_REG_READ,         // hw_reg_read  — read CPU/peripheral register
    TK_HW_REG_WRITE,        // hw_reg_write — write CPU/peripheral register
    TK_HW_PORT_IN,          // hw_port_in   — x86 IN instruction
    TK_HW_PORT_OUT,         // hw_port_out  — x86 OUT instruction
    TK_HW_MMIO_MAP,         // hw_mmio_map  — map MMIO region
    TK_HW_MMIO_UNMAP,       // hw_mmio_unmap
    TK_HW_CACHE_INV,        // hw_cache_inv — cache invalidate
    TK_HW_CACHE_CLEAN,      // hw_cache_clean
    TK_HW_TLB_INV,          // hw_tlb_inv   — TLB invalidate entry
    TK_HW_FENCE_SY,         // hw_fence_sy  — full system memory fence
    TK_HW_FENCE_ST,         // hw_fence_st  — store fence
    TK_HW_FENCE_LD,         // hw_fence_ld  — load fence
    TK_HW_BARRIER_ISB,      // hw_barrier_isb — instruction sync barrier (ARM64)
    TK_HW_BARRIER_DSB,      // hw_barrier_dsb — data sync barrier (ARM64)
    TK_HW_BARRIER_DMB,      // hw_barrier_dmb — data memory barrier (ARM64)
    TK_HW_PREFETCH_L1,      // hw_prefetch_l1 — prefetch to L1
    TK_HW_PREFETCH_L2,      // hw_prefetch_l2 — prefetch to L2
    TK_HW_PREFETCH_L3,      // hw_prefetch_l3 — prefetch to L3
    TK_HW_ATOMIC_OR,        // hw_atomic_or
    TK_HW_ATOMIC_AND,       // hw_atomic_and
    TK_HW_ATOMIC_XOR,       // hw_atomic_xor
    TK_HW_ATOMIC_NAND,      // hw_atomic_nand
    TK_HW_ATOMIC_MIN,       // hw_atomic_min
    TK_HW_ATOMIC_MAX,       // hw_atomic_max
    TK_HW_SPINLOCK_INIT,    // hw_spinlock_init
    TK_HW_SPINLOCK_LOCK,    // hw_spinlock_lock
    TK_HW_SPINLOCK_UNLOCK,  // hw_spinlock_unlock
    TK_HW_SPINLOCK_TRY,     // hw_spinlock_try
    TK_HW_CAS_LOOP,         // hw_cas_loop  — CAS retry loop primitive
    TK_HW_LL_SC,            // hw_ll_sc     — Load-Link/Store-Conditional (ARM64)
    TK_HW_LOAD_ACQUIRE,     // hw_load_acquire  — ARM64 LDAR
    TK_HW_STORE_RELEASE,    // hw_store_release — ARM64 STLR
    TK_HW_WFE,              // hw_wfe       — Wait For Event (ARM64 power saving)
    TK_HW_SEV,              // hw_sev       — Send Event (ARM64)

    // ---- Operators ----
    TK_PLUS,
    TK_MINUS,
    TK_STAR,
    TK_SLASH,
    TK_PERCENT,
    TK_CARET,
    TK_AMP,
    TK_PIPE,
    TK_TILDE,
    TK_BANG,
    TK_QUESTION,
    TK_EQ,
    TK_NEQ,
    TK_LT,
    TK_GT,
    TK_LEQ,
    TK_GEQ,
    TK_ASSIGN,
    TK_PLUS_ASSIGN,
    TK_MINUS_ASSIGN,
    TK_STAR_ASSIGN,
    TK_SLASH_ASSIGN,
    TK_LSHIFT,
    TK_RSHIFT,
    TK_ARROW,
    TK_DOUBLE_COLON,   // ::
    TK_COLON,
    TK_SEMICOLON,
    TK_COMMA,
    TK_DOT,
    TK_ELLIPSIS,
    TK_AT,
    TK_HASH,
    TK_DOLLAR,
    TK_UNDERSCORE,
    TK_BACKTICK,

    // ---- Delimiters ----
    TK_LPAREN,
    TK_RPAREN,
    TK_LBRACE,
    TK_RBRACE,
    TK_LBRACKET,
    TK_RBRACKET,

    // ---- Special ----
    TK_END_BANG,       // end!
    TK_NEWLINE,
    TK_INDENT,
    TK_DEDENT,
    TK_EOF,
    TK_COMMENT,
    TK_MULTILINE_COMMENT,
    TK_ERROR,

    TK_COUNT
};

// ============================================================
//  SOURCE LOCATION
// ============================================================
struct SourceLoc {
    u32 line   = 0;
    u32 col    = 0;
    u32 offset = 0;
    const char* filename = nullptr;
};

// ============================================================
//  TOKEN
// ============================================================
struct Token {
    TokenKind   kind;
    SourceLoc   loc;
    std::string value;
    
    // Numeric cache for literal tokens
    union {
        i64  int_val;
        f64  float_val;
        bool bool_val;
    };

    Token() : kind(TokenKind::TK_ERROR), int_val(0) {}
    Token(TokenKind k, SourceLoc l, std::string v)
        : kind(k), loc(l), value(std::move(v)), int_val(0) {}
};

// ============================================================
//  QUARTZ VALUE (Runtime)
// ============================================================
enum class QValueKind : u8 {
    QVK_NONE = 0,
    QVK_INT,
    QVK_FLOAT,
    QVK_BOOL,
    QVK_STRING,
    QVK_NAN,
    QVK_ARRAY,
    QVK_MAP,
    QVK_STRUCT,
    QVK_FUNCTION,
    QVK_POINTER,
    QVK_BYTE,
    QVK_MATRIX,
    QVK_TENSOR,
    QVK_OBJECT,     // OOP class instance (v1.2)
    QVK_CLASS_DEF,  // class definition (v1.2)
    QVK_COUNT
};

struct QValue {
    QValueKind kind = QValueKind::QVK_NONE;
    union {
        i64    int_val;
        f64    float_val;
        bool   bool_val;
        void*  ptr_val;
        u8     byte_val;
    };
    std::string str_val;
    std::vector<QValue> array_val;

    QValue() : kind(QValueKind::QVK_NONE), int_val(0) {}
    
    static QValue from_int(i64 v)   { QValue q; q.kind = QValueKind::QVK_INT;   q.int_val   = v; return q; }
    static QValue from_float(f64 v) { QValue q; q.kind = QValueKind::QVK_FLOAT; q.float_val = v; return q; }
    static QValue from_bool(bool v) { QValue q; q.kind = QValueKind::QVK_BOOL;  q.bool_val  = v; return q; }
    static QValue from_str(std::string v) { QValue q; q.kind = QValueKind::QVK_STRING; q.str_val = std::move(v); return q; }
    static QValue nan_val()         { QValue q; q.kind = QValueKind::QVK_NAN;   return q; }
    static QValue none_val()        { QValue q; q.kind = QValueKind::QVK_NONE;  return q; }
    
    bool is_truthy() const {
        switch (kind) {
            case QValueKind::QVK_BOOL:   return bool_val;
            case QValueKind::QVK_INT:    return int_val != 0;
            case QValueKind::QVK_FLOAT:  return float_val != 0.0;
            case QValueKind::QVK_STRING: return !str_val.empty();
            case QValueKind::QVK_NONE:   return false;
            case QValueKind::QVK_NAN:    return false;
            default:                     return true;
        }
    }
    
    std::string to_string() const;
};

// ============================================================
//  AST INSTRUCTION OPCODE  (numeric opcode for AST Runner)
// ============================================================
enum class OpCode : u32 {
    // Core
    OP_NOP          = 0x0000,
    OP_HALT         = 0x0001,
    OP_PUSH_INT     = 0x0010,
    OP_PUSH_FLOAT   = 0x0011,
    OP_PUSH_STR     = 0x0012,
    OP_PUSH_BOOL    = 0x0013,
    OP_PUSH_NAN     = 0x0014,
    OP_PUSH_NONE    = 0x0015,
    OP_POP          = 0x0016,
    OP_DUP          = 0x0017,
    OP_SWAP         = 0x0018,

    // Variables
    OP_VAR_DECL     = 0x0020,
    OP_VAR_LOAD     = 0x0021,
    OP_VAR_STORE    = 0x0022,
    OP_VAR_DELETE   = 0x0023,
    OP_VAR_EXISTS   = 0x0024,
    OP_VAR_TYPEOF   = 0x0025,

    // Arithmetic
    OP_ADD          = 0x0030,
    OP_SUB          = 0x0031,
    OP_MUL          = 0x0032,
    OP_DIV          = 0x0033,
    OP_MOD          = 0x0034,
    OP_POW          = 0x0035,
    OP_NEG          = 0x0036,
    OP_ABS          = 0x0037,
    OP_SQRT         = 0x0038,
    OP_FLOOR        = 0x0039,
    OP_CEIL         = 0x003A,
    OP_ROUND        = 0x003B,
    OP_TRUNC        = 0x003C,
    OP_FRAC         = 0x003D,

    // Comparison
    OP_EQ           = 0x0040,
    OP_NEQ          = 0x0041,
    OP_LT           = 0x0042,
    OP_GT           = 0x0043,
    OP_LEQ          = 0x0044,
    OP_GEQ          = 0x0045,

    // Logical
    OP_AND          = 0x0050,
    OP_OR           = 0x0051,
    OP_NOT          = 0x0052,
    OP_XOR          = 0x0053,

    // Bitwise
    OP_BIT_AND      = 0x0060,
    OP_BIT_OR       = 0x0061,
    OP_BIT_XOR      = 0x0062,
    OP_BIT_NOT      = 0x0063,
    OP_LSHIFT       = 0x0064,
    OP_RSHIFT       = 0x0065,

    // Control flow
    OP_JUMP         = 0x0070,
    OP_JUMP_IF      = 0x0071,
    OP_JUMP_IF_NOT  = 0x0072,
    OP_CALL         = 0x0073,
    OP_RETURN       = 0x0074,
    OP_YIELD        = 0x0075,
    OP_LOOP_BEGIN   = 0x0076,
    OP_LOOP_END     = 0x0077,
    OP_BREAK        = 0x0078,
    OP_CONTINUE     = 0x0079,

    // I/O
    OP_PRINT        = 0x0080,
    OP_INPUT        = 0x0081,
    OP_PRINT_FMT    = 0x0082,

    // Functions
    OP_FUNC_DEF     = 0x0090,
    OP_FUNC_CALL    = 0x0091,
    OP_FUNC_RET     = 0x0092,
    OP_FUNC_NATIVE  = 0x0093,
    OP_FUNC_CPP     = 0x0094,

    // Split / Point / Save
    OP_SPLIT        = 0x00A0,
    OP_POINT        = 0x00A1,
    OP_SAVE         = 0x00A2,
    OP_MOV          = 0x00A3,

    // Math utils
    OP_UTIL_MATH    = 0x00B0,
    OP_UTIL_EVAL    = 0x00B1,

    // GPU
    OP_GPU_RENDER   = 0x00C0,
    OP_GPU_DISPATCH = 0x00C1,
    OP_GPU_BUFFER   = 0x00C2,
    OP_GPU_SHADER   = 0x00C3,

    // Hardware
    OP_HW_READ      = 0x00D0,
    OP_HW_WRITE     = 0x00D1,
    OP_HW_IOCTL     = 0x00D2,
    OP_HW_IRQ       = 0x00D3,
    OP_HW_DMA       = 0x00D4,

    // Memory
    OP_MEM_ALLOC    = 0x00E0,
    OP_MEM_FREE     = 0x00E1,
    OP_MEM_COPY     = 0x00E2,
    OP_MEM_ZERO     = 0x00E3,
    OP_MEM_POOL     = 0x00E4,

    // Array/Data
    OP_ARRAY_CREATE = 0x00F0,
    OP_ARRAY_PUSH   = 0x00F1,
    OP_ARRAY_POP    = 0x00F2,
    OP_ARRAY_GET    = 0x00F3,
    OP_ARRAY_SET    = 0x00F4,
    OP_ARRAY_LEN    = 0x00F5,
    OP_MAP_CREATE   = 0x00F6,
    OP_MAP_GET      = 0x00F7,
    OP_MAP_SET      = 0x00F8,
    OP_MAP_DELETE   = 0x00F9,
    OP_MAP_KEYS     = 0x00FA,

    // File
    OP_FILE_READ    = 0x0100,
    OP_FILE_WRITE   = 0x0101,
    OP_FILE_OPEN    = 0x0102,
    OP_FILE_CLOSE   = 0x0103,
    OP_FILE_EXISTS  = 0x0104,
    OP_DIR_LIST     = 0x0105,

    // String
    OP_STR_LEN      = 0x0110,
    OP_STR_UPPER    = 0x0111,
    OP_STR_LOWER    = 0x0112,
    OP_STR_TRIM     = 0x0113,
    OP_STR_CONCAT   = 0x0114,
    OP_STR_SLICE    = 0x0115,
    OP_STR_FIND     = 0x0116,
    OP_STR_REPLACE  = 0x0117,
    OP_STR_SPLIT    = 0x0118,
    OP_STR_FORMAT   = 0x0119,

    // CPU ctrl
    OP_CPU_FENCE    = 0x0120,
    OP_CPU_PAUSE    = 0x0121,
    OP_CPU_RDTSC    = 0x0122,
    OP_CPU_CPUID    = 0x0123,
    OP_CPU_SYSCALL  = 0x0124,
    OP_CPU_ATOMIC   = 0x0125,

    // ASM
    OP_ASM_BLOCK    = 0x0130,
    OP_ASM_EMIT     = 0x0131,

    // Import / Using / Quartz Header
    OP_IMPORT       = 0x0140,
    OP_USING        = 0x0141,
    OP_CPP_CALL     = 0x0142,
    OP_QH_INCLUDE   = 0x0143,  // include "header.qh" — Quartz Header

    // Quartz API opcodes (v1.3.1) — 10 networking/backend ops
    // Range 0x0300–0x0309 (free, above all v1.2 opcodes)
    OP_API_GET        = 0x0300,  // api_get(url)
    OP_API_POST       = 0x0301,  // api_post(url, body)
    OP_API_PUT        = 0x0302,  // api_put(url, body)
    OP_API_DELETE     = 0x0303,  // api_delete(url)
    OP_API_ROUTE      = 0x0304,  // api_route(method, path, handler)
    OP_API_SERVE      = 0x0305,  // api_serve(port)
    OP_API_JSON       = 0x0306,  // api_json(data)
    OP_API_HEADER     = 0x0307,  // api_header(key, value)
    OP_API_RESPONSE   = 0x0308,  // api_response(code, body)
    OP_API_MIDDLEWARE = 0x0309,  // api_middleware(handler)

    // AI / ML
    OP_ML_FORWARD   = 0x0150,
    OP_ML_BACKWARD  = 0x0151,
    OP_ML_LOSS      = 0x0152,
    OP_ML_OPTIM     = 0x0153,
    OP_ML_PREDICT   = 0x0154,


    // OOP opcodes (v1.2)
    OP_CLASS_DEF       = 0x0200,
    OP_CLASS_NEW       = 0x0201,
    OP_CLASS_DELETE    = 0x0202,
    OP_CLASS_METHOD    = 0x0203,
    OP_CLASS_FIELD     = 0x0204,
    OP_GET_FIELD       = 0x020B,  // obj.field → push field value
    OP_SET_FIELD       = 0x020C,  // obj.field = val
    OP_METHOD_CALL     = 0x020D,  // obj.method(args...)
    OP_CLASS_INHERIT   = 0x0205,
    OP_THIS_REF        = 0x0206,
    OP_SUPER_CALL      = 0x0207,
    OP_CAST            = 0x0208,
    OP_TYPEOF          = 0x0209,
    OP_INSTANCEOF      = 0x020A,

    // Inline C++ (v1.2)
    OP_CPP_INLINE      = 0x0210,  // execute inline C++ snippet
    OP_CPP_INLINE_BLK  = 0x0211,  // execute inline C++ block

    // Graphic Renderer Bridge (v1.2)
    OP_GFXRENDER_LOAD   = 0x0220, // load renderer .so/.a from integrated_graphic/
    OP_GFXRENDER_DETECT = 0x0221, // auto-detect renderer
    OP_GFXRENDER_CALL   = 0x0222, // call renderer function
    OP_GFXRENDER_PASS   = 0x0223,
    OP_GFXRENDER_SYNC   = 0x0224,

    // Low-level HW control (v1.2 — 34 new)
    OP_HW_REG_READ      = 0x0230,
    OP_HW_REG_WRITE     = 0x0231,
    OP_HW_PORT_IN       = 0x0232,
    OP_HW_PORT_OUT      = 0x0233,
    OP_HW_MMIO_MAP      = 0x0234,
    OP_HW_MMIO_UNMAP    = 0x0235,
    OP_HW_CACHE_INV     = 0x0236,
    OP_HW_CACHE_CLEAN   = 0x0237,
    OP_HW_TLB_INV       = 0x0238,
    OP_HW_FENCE_SY      = 0x0239,
    OP_HW_FENCE_ST      = 0x023A,
    OP_HW_FENCE_LD      = 0x023B,
    OP_HW_BARRIER_ISB   = 0x023C,
    OP_HW_BARRIER_DSB   = 0x023D,
    OP_HW_BARRIER_DMB   = 0x023E,
    OP_HW_PREFETCH_L1   = 0x023F,
    OP_HW_PREFETCH_L2   = 0x0240,
    OP_HW_PREFETCH_L3   = 0x0241,
    OP_HW_ATOMIC_OR     = 0x0242,
    OP_HW_ATOMIC_AND    = 0x0243,
    OP_HW_ATOMIC_XOR    = 0x0244,
    OP_HW_ATOMIC_NAND   = 0x0245,
    OP_HW_ATOMIC_MIN    = 0x0246,
    OP_HW_ATOMIC_MAX    = 0x0247,
    OP_HW_SPINLOCK_INIT = 0x0248,
    OP_HW_SPINLOCK_LOCK = 0x0249,
    OP_HW_SPINLOCK_UNLOCK=0x024A,
    OP_HW_SPINLOCK_TRY  = 0x024B,
    OP_HW_CAS_LOOP      = 0x024C,
    OP_HW_LL_SC         = 0x024D,
    OP_HW_LOAD_ACQUIRE  = 0x024E,
    OP_HW_STORE_RELEASE = 0x024F,
    OP_HW_WFE           = 0x0250,
    OP_HW_SEV           = 0x0251,

    OP_MAX          = 0xFFFF
};

// ============================================================
//  AST INSTRUCTION (emitted by compiler, consumed by AST Runner)
// ============================================================
struct Instruction {
    OpCode  op      = OpCode::OP_NOP;
    u32     arg0    = 0;
    u32     arg1    = 0;
    u32     arg2    = 0;
    QValue  operand;           // inline constant
    u32     line    = 0;

    Instruction() = default;
    Instruction(OpCode o, u32 a0 = 0, u32 a1 = 0, u32 a2 = 0)
        : op(o), arg0(a0), arg1(a1), arg2(a2) {}
};

// ============================================================
//  BYTECODE MODULE  (output of compiler, input of AST Runner)
// ============================================================
struct BytecodeModule {
    std::string              name;
    std::vector<Instruction> code;
    std::vector<QValue>      constants;
    std::vector<std::string> identifiers;
    std::vector<std::string> strings;
    // function table: name -> instruction offset
    std::unordered_map<std::string, u32> functions;
    u32 entry_point = 0;
    u64 checksum    = 0;
};

// ============================================================
//  ERROR TYPES
// ============================================================
enum class QErrorKind : u8 {
    QE_NONE = 0,
    QE_SYNTAX,
    QE_SEMANTIC,
    QE_RUNTIME,
    QE_TYPE,
    QE_MEMORY,
    QE_IO,
    QE_HARDWARE,
    QE_LOGIC,
    QE_OVERFLOW,
    QE_UNDERFLOW,
    QE_DIVIDE_ZERO,
    QE_NULL_PTR,
    QE_OUT_OF_BOUNDS,
    QE_UNDEFINED,
    QE_UNSUPPORTED,
    QE_INTERNAL
};

struct QError {
    QErrorKind  kind    = QErrorKind::QE_NONE;
    std::string message;
    SourceLoc   loc;
    bool        fatal   = false;
    
    QError() = default;
    QError(QErrorKind k, std::string m, SourceLoc l = {}, bool f = false)
        : kind(k), message(std::move(m)), loc(l), fatal(f) {}
    
    bool is_ok() const { return kind == QErrorKind::QE_NONE; }
    
    std::string format() const;
};

template<typename T>
struct QResult {
    T      value;
    QError error;
    bool   ok;
    
    QResult(T v) : value(std::move(v)), ok(true) {}
    QResult(QError e) : error(std::move(e)), ok(false) {}
    
    explicit operator bool() const { return ok; }
    T& operator*()  { return value; }
    T* operator->() { return &value; }
};

} // namespace quartz

#endif // QUARTZ_TYPES_HPP
