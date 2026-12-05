// ============================================================
//  QUARTZ HARDWARE DIRECTOR - ARM64 Assembly Stubs
//  Target: ARM64 v8a (cortex-a53/a55/a72/a73/a75/a76/a78)
//  NO LSE required — works on ALL ARMv8.0-a devices
//  Linux AAPCS64 ABI
// ============================================================
    .arch armv8-a
    .text

// ============================================================
//  void quartz_cpu_fence(void)
//  Full inner-sharable memory barrier
// ============================================================
    .global quartz_cpu_fence
    .type   quartz_cpu_fence, %function
quartz_cpu_fence:
    dmb ish
    ret
    .size quartz_cpu_fence, . - quartz_cpu_fence

// ============================================================
//  void quartz_cpu_pause(void)
//  Spin-wait hint (ARM: YIELD)
// ============================================================
    .global quartz_cpu_pause
    .type   quartz_cpu_pause, %function
quartz_cpu_pause:
    yield
    ret
    .size quartz_cpu_pause, . - quartz_cpu_pause

// ============================================================
//  uint64_t quartz_cpu_rdtsc(void)
//  Read virtual counter — nanosecond resolution
// ============================================================
    .global quartz_cpu_rdtsc
    .type   quartz_cpu_rdtsc, %function
quartz_cpu_rdtsc:
    isb
    mrs x0, cntvct_el0
    ret
    .size quartz_cpu_rdtsc, . - quartz_cpu_rdtsc

// ============================================================
//  uint32_t quartz_cpu_core_id(void)
//  Read MPIDR_EL1 affinity level 0 = core ID
// ============================================================
    .global quartz_cpu_core_id
    .type   quartz_cpu_core_id, %function
quartz_cpu_core_id:
    mrs x0, mpidr_el1
    and x0, x0, #0xFF
    ret
    .size quartz_cpu_core_id, . - quartz_cpu_core_id

// ============================================================
//  void quartz_cpu_prefetch(const void *addr, int locality)
//  x0 = addr
// ============================================================
    .global quartz_cpu_prefetch
    .type   quartz_cpu_prefetch, %function
quartz_cpu_prefetch:
    prfm pldl1keep, [x0]
    ret
    .size quartz_cpu_prefetch, . - quartz_cpu_prefetch

// ============================================================
//  void quartz_cache_flush(void *addr, size_t len)
//  Clean+Invalidate data cache to Point of Coherency
//  x0 = start address, x1 = length
// ============================================================
    .global quartz_cache_flush
    .type   quartz_cache_flush, %function
quartz_cache_flush:
    cbz x1, .Lcf_done
    and x2, x0, #~63           // align down to cache line
    add x3, x0, x1             // end address
.Lcf_loop:
    dc civac, x2
    add x2, x2, #64
    cmp x2, x3
    blt .Lcf_loop
    dsb sy
    isb
.Lcf_done:
    ret
    .size quartz_cache_flush, . - quartz_cache_flush

// ============================================================
//  uint8_t  quartz_read8(volatile void *addr)
//  uint16_t quartz_read16(volatile void *addr)
//  uint32_t quartz_read32(volatile void *addr)
//  uint64_t quartz_read64(volatile void *addr)
// ============================================================
    .global quartz_read8
    .type   quartz_read8, %function
quartz_read8:
    ldrb w0, [x0]
    ret
    .size quartz_read8, . - quartz_read8

    .global quartz_read16
    .type   quartz_read16, %function
quartz_read16:
    ldrh w0, [x0]
    ret
    .size quartz_read16, . - quartz_read16

    .global quartz_read32
    .type   quartz_read32, %function
quartz_read32:
    ldr w0, [x0]
    ret
    .size quartz_read32, . - quartz_read32

    .global quartz_read64
    .type   quartz_read64, %function
quartz_read64:
    ldr x0, [x0]
    ret
    .size quartz_read64, . - quartz_read64

// ============================================================
//  void quartz_write8(volatile void *addr, uint8_t val)
//  void quartz_write16(volatile void *addr, uint16_t val)
//  void quartz_write32(volatile void *addr, uint32_t val)
//  void quartz_write64(volatile void *addr, uint64_t val)
// ============================================================
    .global quartz_write8
    .type   quartz_write8, %function
quartz_write8:
    strb w1, [x0]
    ret
    .size quartz_write8, . - quartz_write8

    .global quartz_write16
    .type   quartz_write16, %function
quartz_write16:
    strh w1, [x0]
    ret
    .size quartz_write16, . - quartz_write16

    .global quartz_write32
    .type   quartz_write32, %function
quartz_write32:
    str w1, [x0]
    ret
    .size quartz_write32, . - quartz_write32

    .global quartz_write64
    .type   quartz_write64, %function
quartz_write64:
    str x1, [x0]
    ret
    .size quartz_write64, . - quartz_write64

// ============================================================
//  uint64_t quartz_atomic_load64(const volatile uint64_t *ptr)
//  Acquire semantics — works on ALL ARMv8.0
// ============================================================
    .global quartz_atomic_load64
    .type   quartz_atomic_load64, %function
quartz_atomic_load64:
    ldar x0, [x0]
    ret
    .size quartz_atomic_load64, . - quartz_atomic_load64

// ============================================================
//  void quartz_atomic_store64(volatile uint64_t *ptr, uint64_t val)
//  Release semantics
// ============================================================
    .global quartz_atomic_store64
    .type   quartz_atomic_store64, %function
quartz_atomic_store64:
    stlr x1, [x0]
    ret
    .size quartz_atomic_store64, . - quartz_atomic_store64

// ============================================================
//  uint64_t quartz_atomic_add64(volatile uint64_t *ptr, uint64_t val)
//  Returns OLD value. Uses LDXR/STLXR loop — NO LSE needed.
//  Works on ALL ARMv8.0-a devices (Cortex-A53, A55, A72, etc.)
// ============================================================
    .global quartz_atomic_add64
    .type   quartz_atomic_add64, %function
quartz_atomic_add64:
    // x0 = ptr, x1 = addval, returns old value in x0
.Latomic_add_retry:
    ldxr  x2, [x0]         // exclusive load: x2 = *ptr (old value)
    add   x3, x2, x1       // x3 = old + addval
    stlxr w4, x3, [x0]    // exclusive store: *ptr = x3; w4=0 if OK
    cbnz  w4, .Latomic_add_retry  // retry if store failed
    mov   x0, x2           // return old value
    dmb ish
    ret
    .size quartz_atomic_add64, . - quartz_atomic_add64

// ============================================================
//  uint64_t quartz_atomic_cas64(volatile uint64_t *ptr,
//                                uint64_t expected,
//                                uint64_t desired)
//  Compare-and-swap — NO LSE. Returns old value.
//  x0=ptr, x1=expected, x2=desired
// ============================================================
    .global quartz_atomic_cas64
    .type   quartz_atomic_cas64, %function
quartz_atomic_cas64:
.Lcas_retry:
    ldxr  x3, [x0]         // x3 = *ptr (current)
    cmp   x3, x1           // current == expected?
    bne   .Lcas_fail        // no → give up
    stlxr w4, x2, [x0]    // try to store desired
    cbnz  w4, .Lcas_retry  // lost reservation → retry
    dmb ish
    mov   x0, x3           // return old (== expected on success)
    ret
.Lcas_fail:
    clrex                   // clear exclusive monitor
    mov   x0, x3           // return current (≠ expected)
    ret
    .size quartz_atomic_cas64, . - quartz_atomic_cas64

// ============================================================
//  void quartz_sleep_ns(uint64_t nanoseconds)
//  Uses nanosleep syscall (SVC #0 on Linux ARM64)
//  x0 = nanoseconds
//
//  FIX: 1_000_000_000 cannot fit in a single MOV immediate.
//  Use MOVZ + MOVK to build the constant in two steps.
// ============================================================
    .global quartz_sleep_ns
    .type   quartz_sleep_ns, %function
quartz_sleep_ns:
    stp x29, x30, [sp, #-32]!
    mov x29, sp

    // Build constant 1_000_000_000 = 0x3B9ACA00
    // MOVZ loads bits[15:0], MOVK patches bits[31:16]
    movz x1, #0xCA00                // bits[15:0]  = 0xCA00
    movk x1, #0x3B9A, lsl #16      // bits[31:16] = 0x3B9A
    // x1 now = 0x3B9ACA00 = 1_000_000_000

    udiv x2, x0, x1        // tv_sec  = ns / 1e9
    msub x3, x2, x1, x0   // tv_nsec = ns % 1e9

    str  x2, [sp, #16]     // struct timespec.tv_sec
    str  x3, [sp, #24]     // struct timespec.tv_nsec

    add  x0, sp, #16       // req = &timespec
    mov  x1, xzr           // rem = NULL
    mov  x8, #101          // SYS_nanosleep (Linux ARM64)
    svc  #0

    ldp x29, x30, [sp], #32
    ret
    .size quartz_sleep_ns, . - quartz_sleep_ns

// ============================================================
//  int64_t quartz_syscall6(nr, a1, a2, a3, a4, a5, a6)
//  Generic Linux ARM64 syscall wrapper (up to 6 args)
// ============================================================
    .global quartz_syscall6
    .type   quartz_syscall6, %function
quartz_syscall6:
    // x0=nr → syscall number goes into x8
    mov  x8, x0
    mov  x0, x1    // arg1
    mov  x1, x2    // arg2
    mov  x2, x3    // arg3
    mov  x3, x4    // arg4
    mov  x4, x5    // arg5
    mov  x5, x6    // arg6
    svc  #0
    ret
    .size quartz_syscall6, . - quartz_syscall6

// ============================================================
//  NEON SIMD helpers
// ============================================================

//  void quartz_neon_add_f32x4(float *dst, float *a, float *b)
    .global quartz_neon_add_f32x4
    .type   quartz_neon_add_f32x4, %function
quartz_neon_add_f32x4:
    ld1 {v0.4s}, [x1]
    ld1 {v1.4s}, [x2]
    fadd v2.4s, v0.4s, v1.4s
    st1  {v2.4s}, [x0]
    ret
    .size quartz_neon_add_f32x4, . - quartz_neon_add_f32x4

//  float quartz_neon_dot_f32x4(float *a, float *b)  → s0
    .global quartz_neon_dot_f32x4
    .type   quartz_neon_dot_f32x4, %function
quartz_neon_dot_f32x4:
    ld1  {v0.4s}, [x0]
    ld1  {v1.4s}, [x1]
    fmul v2.4s, v0.4s, v1.4s
    faddp v3.4s, v2.4s, v2.4s
    faddp v4.4s, v3.4s, v3.4s
    str  s4, [x0]
    ret
    .size quartz_neon_dot_f32x4, . - quartz_neon_dot_f32x4

    .end
