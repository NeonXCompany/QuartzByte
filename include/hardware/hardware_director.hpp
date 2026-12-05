#pragma once
#ifndef QUARTZ_HARDWARE_DIRECTOR_HPP
#define QUARTZ_HARDWARE_DIRECTOR_HPP

#include "../compiler/quartz_types.hpp"
#include <atomic>
#include <mutex>
#include <sys/mman.h>
#include <sys/ioctl.h>
#include <fcntl.h>
#include <unistd.h>

namespace quartz {

// ============================================================
//  HARDWARE DIRECTOR
//  Bridges AST Runner to real hardware via mmap / ioctl / syscall
//  Assembly stubs for the innermost hot paths
// ============================================================
class HardwareDirector {
public:
    static HardwareDirector& instance() {
        static HardwareDirector inst;
        return inst;
    }
    
    // ---- Memory-mapped I/O ----
    // Map physical address range (Linux /dev/mem or custom driver)
    void*  mmap_phys(u64 phys_addr, usize len);
    void   munmap_phys(void* vaddr, usize len);
    
    // ---- Register I/O (via asm stubs) ----
    // Read 8/16/32/64-bit MMIO register
    u8  read8(volatile void* addr)   noexcept;
    u16 read16(volatile void* addr)  noexcept;
    u32 read32(volatile void* addr)  noexcept;
    u64 read64(volatile void* addr)  noexcept;
    
    void write8(volatile void* addr, u8 val)   noexcept;
    void write16(volatile void* addr, u16 val) noexcept;
    void write32(volatile void* addr, u32 val) noexcept;
    void write64(volatile void* addr, u64 val) noexcept;
    
    // ---- DMA ----
    struct DMABuffer {
        void*  virt_addr;
        u64    phys_addr;
        usize  size;
        int    fd;      // VFIO / UIO fd for real hardware
    };
    
    QResult<DMABuffer> dma_alloc(usize size);
    void               dma_free(DMABuffer& buf);
    QResult<bool>      dma_transfer(const DMABuffer& src, const DMABuffer& dst, usize len);
    
    // ---- IRQ handling ----
    using IRQHandler = std::function<void(u32 irq_num)>;
    bool register_irq(u32 irq_num, IRQHandler handler);
    bool unregister_irq(u32 irq_num);
    
    // ---- ioctl wrapper ----
    int  hw_ioctl(int fd, unsigned long request, void* arg);
    
    // ---- CPU controls (asm stubs) ----
    void    cpu_fence()           noexcept;
    void    cpu_pause()           noexcept;  // x86 PAUSE / ARM YIELD
    u64     cpu_rdtsc()           noexcept;  // x86 RDTSC / ARM CNTVCT_EL0
    u32     cpu_core_id()         noexcept;
    u64     cpu_freq_hz()         noexcept;
    void    cpu_prefetch(const void* addr, int locality = 0) noexcept;
    void    cpu_cache_flush(void* addr, usize len) noexcept;
    
    // ---- Atomic primitives (asm stubs) ----
    u64 atomic_load64(const volatile u64* ptr)             noexcept;
    void atomic_store64(volatile u64* ptr, u64 val)        noexcept;
    u64 atomic_add64(volatile u64* ptr, u64 val)           noexcept;
    u64 atomic_cas64(volatile u64* ptr, u64 old_, u64 new_) noexcept;
    
    // ---- Architecture info ----
    bool is_arm64()    const;
    bool is_x86_64()   const;
    bool has_simd()    const;
    bool has_sve()     const;    // ARM SVE
    bool has_avx2()    const;    // x86 AVX2
    bool has_avx512()  const;    // x86 AVX-512
    u32  cache_line()  const { return QZ_CACHE_LINE_SIZE; }
    u32  page_size()   const { return 4096; }
    
    // ---- GPU detection ----
    bool gpu_available()   const;
    std::string gpu_name() const;
    
    // ---- System calls ----
    i64 syscall(i64 number, i64 a1 = 0, i64 a2 = 0,
                i64 a3 = 0, i64 a4 = 0, i64 a5 = 0, i64 a6 = 0);
    
    // ---- Sleep ----
    void sleep_ns(u64 nanoseconds) noexcept;
    void sleep_us(u64 microseconds) noexcept;
    void sleep_ms(u64 milliseconds) noexcept;

private:
    HardwareDirector();
    ~HardwareDirector();
    HardwareDirector(const HardwareDirector&) = delete;
    HardwareDirector& operator=(const HardwareDirector&) = delete;
    
    int mem_fd_ = -1;    // /dev/mem fd
    
    std::unordered_map<u32, IRQHandler> irq_handlers_;
    std::mutex irq_mtx_;
    
    // CPU feature flags (detected at startup)
    bool has_simd_   = false;
    bool has_sve_    = false;
    bool has_avx2_   = false;
    bool has_avx512_ = false;
    
    void detect_cpu_features();
};

} // namespace quartz

#endif // QUARTZ_HARDWARE_DIRECTOR_HPP
