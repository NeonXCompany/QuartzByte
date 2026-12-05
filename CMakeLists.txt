cmake_minimum_required(VERSION 3.18)

project(Quartz
    VERSION 1.0.0
    LANGUAGES CXX ASM)

# ============================================================
#  C++ Standard and Global Flags
# ============================================================
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# ============================================================
#  Detect Architecture
# ============================================================
if(CMAKE_SYSTEM_PROCESSOR MATCHES "aarch64|arm64|ARM64")
    set(QUARTZ_ARCH "arm64")
    set(QUARTZ_ARCH_ARM64 1)
    message(STATUS "Quartz: Building for ARM64")
elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|amd64|AMD64")
    set(QUARTZ_ARCH "x86_64")
    set(QUARTZ_ARCH_X86_64 1)
    message(STATUS "Quartz: Building for x86_64")
else()
    message(FATAL_ERROR "Quartz: Unsupported architecture: ${CMAKE_SYSTEM_PROCESSOR}")
endif()

# ============================================================
#  Compiler Flags
# ============================================================
set(QUARTZ_COMPILE_FLAGS
    -O3
    -march=native
    -ffast-math
    -fno-rtti
    -fvisibility=hidden
    -Wall
    -Wextra
    -Wno-unused-parameter
    -Wno-missing-field-initializers
    -fomit-frame-pointer
    -funroll-loops
    -fprefetch-loop-arrays
    -flto
)

if(QUARTZ_ARCH_ARM64)
    list(APPEND QUARTZ_COMPILE_FLAGS
        -march=armv8-a+simd
        -mcpu=native
    )
elseif(QUARTZ_ARCH_X86_64)
    list(APPEND QUARTZ_COMPILE_FLAGS
        -mavx2
        -mfma
        -mpopcnt
        -mbmi2
    )
endif()

# Debug vs Release
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    list(REMOVE_ITEM QUARTZ_COMPILE_FLAGS -O3 -flto -fomit-frame-pointer)
    list(APPEND QUARTZ_COMPILE_FLAGS -O0 -g3 -DDEBUG)
    message(STATUS "Quartz: Debug build")
else()
    list(APPEND QUARTZ_COMPILE_FLAGS -DNDEBUG)
    message(STATUS "Quartz: Release build")
endif()

# ============================================================
#  ASM Source Selection
# ============================================================
if(QUARTZ_ARCH_ARM64)
    set(QUARTZ_ASM_SOURCES asm/hw_stubs_arm64.S)
else()
    set(QUARTZ_ASM_SOURCES asm/hw_stubs_x86_64.S)
endif()

# ============================================================
#  Sources
# ============================================================
set(QUARTZ_SOURCES
    src/compiler/lexer.cpp
    src/compiler/parser.cpp
    src/compiler/codegen.cpp
    src/runtime/ast_runner.cpp
    src/memory/memory_manager.cpp
    src/logic/logic_processor.cpp
    src/hardware/hardware_director.cpp
    ${QUARTZ_ASM_SOURCES}
)

set(QUARTZ_HEADERS
    include/compiler/quartz_types.hpp
    include/compiler/lexer.hpp
    include/compiler/parser.hpp
    include/compiler/ast_node.hpp
    include/compiler/codegen.hpp
    include/runtime/ast_runner.hpp
    include/memory/memory_manager.hpp
    include/logic/logic_processor.hpp
    include/hardware/hardware_director.hpp
)

# ============================================================
#  Library Target (libquartz)
# ============================================================
add_library(libquartz STATIC ${QUARTZ_SOURCES})
target_include_directories(libquartz PUBLIC include)
target_compile_options(libquartz PRIVATE ${QUARTZ_COMPILE_FLAGS})
target_link_libraries(libquartz PUBLIC pthread stdc++fs m)
set_target_properties(libquartz PROPERTIES OUTPUT_NAME "quartz")

if(QUARTZ_ARCH_ARM64)
    target_compile_definitions(libquartz PUBLIC QUARTZ_ARCH_ARM64=1)
elseif(QUARTZ_ARCH_X86_64)
    target_compile_definitions(libquartz PUBLIC QUARTZ_ARCH_X86_64=1)
endif()

# ============================================================
#  Executable Target (quartz)
# ============================================================
add_executable(quartz src/main.cpp)
target_link_libraries(quartz PRIVATE libquartz)
target_compile_options(quartz PRIVATE ${QUARTZ_COMPILE_FLAGS})
target_include_directories(quartz PRIVATE include)

if(QUARTZ_ARCH_ARM64)
    target_compile_definitions(quartz PRIVATE QUARTZ_ARCH_ARM64=1)
elseif(QUARTZ_ARCH_X86_64)
    target_compile_definitions(quartz PRIVATE QUARTZ_ARCH_X86_64=1)
endif()

# ============================================================
#  Test Binary
# ============================================================
if(EXISTS ${CMAKE_SOURCE_DIR}/tests/test_runner.cpp)
    add_executable(quartz_tests tests/test_runner.cpp)
    target_link_libraries(quartz_tests PRIVATE libquartz)
    target_compile_options(quartz_tests PRIVATE ${QUARTZ_COMPILE_FLAGS})
    target_include_directories(quartz_tests PRIVATE include)
endif()

# ============================================================
#  Install
# ============================================================
install(TARGETS quartz RUNTIME DESTINATION bin)
install(TARGETS libquartz ARCHIVE DESTINATION lib)
install(DIRECTORY include/ DESTINATION include/quartz)

# ============================================================
#  Summary
# ============================================================
message(STATUS "")
message(STATUS "=== Quartz Build Configuration ===")
message(STATUS "  Version:       ${PROJECT_VERSION}")
message(STATUS "  Architecture:  ${QUARTZ_ARCH}")
message(STATUS "  Build type:    ${CMAKE_BUILD_TYPE}")
message(STATUS "  Compiler:      ${CMAKE_CXX_COMPILER}")
message(STATUS "  Install prefix: ${CMAKE_INSTALL_PREFIX}")
message(STATUS "===================================")
