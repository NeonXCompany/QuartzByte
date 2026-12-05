#!/usr/bin/env bash
# ============================================================
#  Quartz Language Build Script v1.1
#  Supports: ARM64 v8a/v9a (Termux/Debian/Ubuntu) + x86_64
#  Usage:
#    bash build.sh          # build everything
#    bash build.sh clean    # remove all build artifacts + binaries
#    bash build.sh rebuild  # clean then build
# ============================================================
set -e

ARCH=$(uname -m)
OUT_DIR="./bin"
BUILD_DIR="./build_obj"

# ---- clean command ----
if [[ "$1" == "clean" ]]; then
    echo "=== Cleaning build artifacts ==="
    rm -rf "$OUT_DIR" "$BUILD_DIR"
    echo "  Removed: $OUT_DIR/"
    echo "  Removed: $BUILD_DIR/"
    echo "Clean done."
    exit 0
fi

# ---- rebuild command ----
if [[ "$1" == "rebuild" ]]; then
    rm -rf "$OUT_DIR" "$BUILD_DIR"
    echo "Cleaned. Starting rebuild..."
fi

QUARTZ_BIN="${OUT_DIR}/quartz"
QUARTZ_LIB="${OUT_DIR}/libquartz.a"
TEST_BIN="${OUT_DIR}/quartz_tests"

# ---- Detect compiler ----
if command -v g++ &>/dev/null; then
    CXX=g++
elif command -v clang++ &>/dev/null; then
    CXX=clang++
else
    echo "ERROR: No C++ compiler found (g++ or clang++)"
    exit 1
fi

# ---- Detect architecture ----
if [[ "$ARCH" == "aarch64" ]] || [[ "$ARCH" == "arm64" ]]; then
    QUARTZ_ARCH="arm64"
    ARCH_DEF="-DQUARTZ_ARCH_ARM64=1"
    # -march=armv8-a : baseline, works on ALL ARM64 devices (A53, A55, A72, A73, A75, A76, A78...)
    # NO +lse — LSE is v8.1 only (not all phones have it)
    ARCH_FLAG="-march=armv8-a"
    ASM_SRC="asm/hw_stubs_arm64.S"
    echo "Build target: ARM64 (v8a baseline — no LSE)"
elif [[ "$ARCH" == "x86_64" ]]; then
    QUARTZ_ARCH="x86_64"
    ARCH_DEF="-DQUARTZ_ARCH_X86_64=1"
    ARCH_FLAG="-march=x86-64 -mavx2 -mfma -mpopcnt -mbmi2"
    ASM_SRC="asm/hw_stubs_x86_64.S"
    echo "Build target: x86_64"
else
    echo "ERROR: Unsupported arch: $ARCH"
    exit 1
fi

# ---- Compiler flags ----
# -O2 instead of -O3 for broader compatibility
# Remove -flto to avoid linker issues on some ARM setups
CXX_FLAGS="-std=c++20 -O2 \
    -Wall -Wextra \
    -Wno-unused-parameter \
    -Wno-missing-field-initializers \
    -Wno-unused-variable \
    ${ARCH_FLAG} \
    ${ARCH_DEF} \
    -Iinclude \
    -pthread \
    -fvisibility=hidden"

# Check if filesystem lib needs explicit linking
FS_LIB=""
if echo "#include <filesystem>" | $CXX -std=c++20 -x c++ - -o /dev/null 2>&1 | grep -q "lstdc++fs"; then
    FS_LIB="-lstdc++fs"
fi

echo "Compiler: $($CXX --version 2>&1 | head -1)"
echo ""

mkdir -p "$OUT_DIR" "$BUILD_DIR"

# ---- Source files ----
SRCS=(
    src/compiler/lexer.cpp
    src/compiler/parser.cpp
    src/compiler/codegen.cpp
    src/runtime/ast_runner.cpp
    src/memory/memory_manager.cpp
    src/logic/logic_processor.cpp
    src/hardware/hardware_director.cpp
)

# ---- Compile ASM ----
ASM_OBJ="${BUILD_DIR}/hw_stubs.o"
echo "[1/8] Assembling ${ASM_SRC}..."
# Use the C++ compiler to assemble — handles preprocessor and architecture flags
$CXX $ARCH_DEF $ARCH_FLAG -c "${ASM_SRC}" -o "${ASM_OBJ}"
if [ $? -ne 0 ]; then
    echo "ERROR: ASM assembly failed"
    exit 1
fi
echo "  → ${ASM_OBJ} OK"

# ---- Compile C++ sources ----
OBJS=("${ASM_OBJ}")
IDX=2
for SRC in "${SRCS[@]}"; do
    OBJ="${BUILD_DIR}/$(basename ${SRC%.cpp}).o"
    echo "[${IDX}/8] Compiling ${SRC}..."
    $CXX $CXX_FLAGS -c "$SRC" -o "$OBJ"
    if [ $? -ne 0 ]; then
        echo "ERROR: Failed to compile ${SRC}"
        exit 1
    fi
    echo "  → ${OBJ} OK"
    OBJS+=("${OBJ}")
    IDX=$((IDX+1))
done

# ---- Build static library ----
echo ""
echo "[LIB] Building ${QUARTZ_LIB}..."
ar rcs "${QUARTZ_LIB}" "${OBJS[@]}"
echo "  → ${QUARTZ_LIB} OK"

# ---- Build main executable ----
echo ""
echo "[BIN] Building ${QUARTZ_BIN}..."
$CXX $CXX_FLAGS src/main.cpp "${QUARTZ_LIB}" \
    $FS_LIB -lm -lpthread -ldl \
    -o "${QUARTZ_BIN}"
if [ $? -ne 0 ]; then
    echo "ERROR: Failed to build quartz binary"
    exit 1
fi
echo "  → ${QUARTZ_BIN} OK"

# ---- Build test runner ----
echo ""
echo "[TEST] Building ${TEST_BIN}..."
$CXX $CXX_FLAGS tests/test_runner.cpp "${QUARTZ_LIB}" \
    $FS_LIB -lm -lpthread -ldl \
    -o "${TEST_BIN}"
if [ $? -ne 0 ]; then
    echo "ERROR: Failed to build test runner"
    exit 1
fi
echo "  → ${TEST_BIN} OK"

# ---- Verify binaries ----
echo ""
echo "=== Verifying binaries ==="
file "${QUARTZ_BIN}"
file "${TEST_BIN}"

echo ""
echo "╔══════════════════════════════════════════╗"
echo "║   BUILD COMPLETE — Quartz v1.2.0         ║"
echo "╠══════════════════════════════════════════╣"
echo "║  Arch:    ${QUARTZ_ARCH}                       "
echo "║  quartz       → ${QUARTZ_BIN}"
echo "║  libquartz.a  → ${QUARTZ_LIB}"
echo "║  quartz_tests → ${TEST_BIN}"
echo "╚══════════════════════════════════════════╝"
echo ""
echo "Usage:"
echo "  ./bin/quartz version"
echo "  ./bin/quartz run tests/programs/01_hello_world.qua"
echo "  ./bin/quartz_tests"
echo "  bash build.sh clean    # remove all binaries"
