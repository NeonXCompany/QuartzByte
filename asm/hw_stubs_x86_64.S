// ============================================================
//  QUARTZ HARDWARE DIRECTOR - x86_64 Assembly Stubs
//  Target: x86_64 | Linux System V AMD64 ABI
// ============================================================
    .text
    .intel_syntax noprefix

// ============================================================
//  void quartz_cpu_fence(void)
// ============================================================
    .global quartz_cpu_fence
    .type   quartz_cpu_fence, @function
quartz_cpu_fence:
    mfence
    ret
    .size quartz_cpu_fence, . - quartz_cpu_fence

// ============================================================
//  void quartz_cpu_pause(void)
// ============================================================
    .global quartz_cpu_pause
    .type   quartz_cpu_pause, @function
quartz_cpu_pause:
    pause
    ret
    .size quartz_cpu_pause, . - quartz_cpu_pause

// ============================================================
//  uint64_t quartz_cpu_rdtsc(void)
//  Returns cycle counter (serialized via CPUID)
// ============================================================
    .global quartz_cpu_rdtsc
    .type   quartz_cpu_rdtsc, @function
quartz_cpu_rdtsc:
    push rbx
    xor eax, eax
    cpuid                   // serialize
    rdtsc                   // edx:eax = TSC
    shl rdx, 32
    or  rax, rdx            // rax = full 64-bit TSC
    pop rbx
    ret
    .size quartz_cpu_rdtsc, . - quartz_cpu_rdtsc

// ============================================================
//  uint32_t quartz_cpu_core_id(void)
//  RDTSCP also gives TSC_AUX which contains core/socket ID
// ============================================================
    .global quartz_cpu_core_id
    .type   quartz_cpu_core_id, @function
quartz_cpu_core_id:
    rdtscp                  // ecx = IA32_TSC_AUX (CPU id on Linux)
    mov eax, ecx
    xor ecx, ecx
    ret
    .size quartz_cpu_core_id, . - quartz_cpu_core_id

// ============================================================
//  void quartz_cpu_prefetch(const void *addr, int locality)
//  rdi = addr, esi = locality
// ============================================================
    .global quartz_cpu_prefetch
    .type   quartz_cpu_prefetch, @function
quartz_cpu_prefetch:
    prefetcht0 [rdi]        // Always T0 (L1) for best performance
    ret
    .size quartz_cpu_prefetch, . - quartz_cpu_prefetch

// ============================================================
//  void quartz_cache_flush(void *addr, size_t len)
//  rdi = addr, rsi = len
// ============================================================
    .global quartz_cache_flush
    .type   quartz_cache_flush, @function
quartz_cache_flush:
    test rsi, rsi
    jz .Lflush_done
    lea rdx, [rdi + rsi]    // end address
    and rdi, ~63            // align down
.Lflush_loop:
    clflushopt [rdi]
    add rdi, 64
    cmp rdi, rdx
    jl  .Lflush_loop
    mfence
.Lflush_done:
    ret
    .size quartz_cache_flush, . - quartz_cache_flush

// ============================================================
//  uint8_t quartz_read8(volatile void *addr)
// ============================================================
    .global quartz_read8
    .type   quartz_read8, @function
quartz_read8:
    movzx eax, byte ptr [rdi]
    ret
    .size quartz_read8, . - quartz_read8

// ============================================================
//  uint16_t quartz_read16(volatile void *addr)
// ============================================================
    .global quartz_read16
    .type   quartz_read16, @function
quartz_read16:
    movzx eax, word ptr [rdi]
    ret
    .size quartz_read16, . - quartz_read16

// ============================================================
//  uint32_t quartz_read32(volatile void *addr)
// ============================================================
    .global quartz_read32
    .type   quartz_read32, @function
quartz_read32:
    mov eax, dword ptr [rdi]
    ret
    .size quartz_read32, . - quartz_read32

// ============================================================
//  uint64_t quartz_read64(volatile void *addr)
// ============================================================
    .global quartz_read64
    .type   quartz_read64, @function
quartz_read64:
    mov rax, qword ptr [rdi]
    ret
    .size quartz_read64, . - quartz_read64

// ============================================================
//  void quartz_write8(volatile void *addr, uint8_t val)
//  rdi=addr, sil=val
// ============================================================
    .global quartz_write8
    .type   quartz_write8, @function
quartz_write8:
    mov byte ptr [rdi], sil
    ret
    .size quartz_write8, . - quartz_write8

// ============================================================
//  void quartz_write16(volatile void *addr, uint16_t val)
// ============================================================
    .global quartz_write16
    .type   quartz_write16, @function
quartz_write16:
    mov word ptr [rdi], si
    ret
    .size quartz_write16, . - quartz_write16

// ============================================================
//  void quartz_write32(volatile void *addr, uint32_t val)
// ============================================================
    .global quartz_write32
    .type   quartz_write32, @function
quartz_write32:
    mov dword ptr [rdi], esi
    ret
    .size quartz_write32, . - quartz_write32

// ============================================================
//  void quartz_write64(volatile void *addr, uint64_t val)
// ============================================================
    .global quartz_write64
    .type   quartz_write64, @function
quartz_write64:
    mov qword ptr [rdi], rsi
    ret
    .size quartz_write64, . - quartz_write64

// ============================================================
//  uint64_t quartz_atomic_load64(const volatile uint64_t *ptr)
// ============================================================
    .global quartz_atomic_load64
    .type   quartz_atomic_load64, @function
quartz_atomic_load64:
    mov rax, qword ptr [rdi]
    ret
    .size quartz_atomic_load64, . - quartz_atomic_load64

// ============================================================
//  void quartz_atomic_store64(volatile uint64_t *ptr, uint64_t val)
// ============================================================
    .global quartz_atomic_store64
    .type   quartz_atomic_store64, @function
quartz_atomic_store64:
    xchg qword ptr [rdi], rsi
    ret
    .size quartz_atomic_store64, . - quartz_atomic_store64

// ============================================================
//  uint64_t quartz_atomic_add64(volatile uint64_t *ptr, uint64_t val)
//  Returns previous value. LOCK XADD.
// ============================================================
    .global quartz_atomic_add64
    .type   quartz_atomic_add64, @function
quartz_atomic_add64:
    mov rax, rsi
    lock xadd qword ptr [rdi], rax
    ret
    .size quartz_atomic_add64, . - quartz_atomic_add64

// ============================================================
//  uint64_t quartz_atomic_cas64(volatile uint64_t *ptr, uint64_t old, uint64_t new_val)
//  rdi=ptr, rsi=old, rdx=new
//  Returns old value (from CMPXCHG: rax contains old)
// ============================================================
    .global quartz_atomic_cas64
    .type   quartz_atomic_cas64, @function
quartz_atomic_cas64:
    mov rax, rsi              // expected old value
    lock cmpxchg qword ptr [rdi], rdx
    ret                       // rax = was old value
    .size quartz_atomic_cas64, . - quartz_atomic_cas64

// ============================================================
//  void quartz_sleep_ns(uint64_t nanoseconds)
//  rdi = nanoseconds
//  Uses nanosleep syscall
// ============================================================
    .global quartz_sleep_ns
    .type   quartz_sleep_ns, @function
quartz_sleep_ns:
    push rbp
    mov  rbp, rsp
    sub  rsp, 32
    
    // struct timespec at [rsp]
    mov rax, rdi
    xor rdx, rdx
    mov rcx, 1000000000
    div rcx                 // rax=sec, rdx=nsec
    mov qword ptr [rsp],     rax   // tv_sec
    mov qword ptr [rsp + 8], rdx   // tv_nsec
    
    lea rdi, [rsp]          // struct timespec *req
    xor esi, esi            // NULL rem
    mov rax, 35             // SYS_nanosleep
    syscall
    
    leave
    ret
    .size quartz_sleep_ns, . - quartz_sleep_ns

// ============================================================
//  int64_t quartz_syscall6(nr, a1, a2, a3, a4, a5, a6)
//  rdi=nr, rsi=a1, rdx=a2, rcx=a3, r8=a4, r9=a5, [rsp+8]=a6
// ============================================================
    .global quartz_syscall6
    .type   quartz_syscall6, @function
quartz_syscall6:
    mov rax, rdi        // syscall number
    mov rdi, rsi        // a1
    mov rsi, rdx        // a2
    mov rdx, rcx        // a3
    mov r10, r8         // a4 (note: r10 not rcx in syscall ABI)
    // r9 stays as a5
    // a6 from stack [rsp+8] after call frame shift
    syscall
    ret
    .size quartz_syscall6, . - quartz_syscall6

    .att_syntax
