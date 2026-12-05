#include "../../include/hardware/hardware_director.hpp"
#include <cstdio>
#include <cstring>
#include <sys/types.h>
#include <sys/stat.h>
#include <time.h>

// Declarations of ASM stubs
extern "C" {
    void     quartz_cpu_fence();
    void     quartz_cpu_pause();
    uint64_t quartz_cpu_rdtsc();
    uint32_t quartz_cpu_core_id();
    void     quartz_cpu_prefetch(const void* addr, int locality);
    void     quartz_cache_flush(void* addr, size_t len);
    
    uint8_t  quartz_read8(volatile void* addr);
    uint16_t quartz_read16(volatile void* addr);
    uint32_t quartz_read32(volatile void* addr);
    uint64_t quartz_read64(volatile void* addr);
    
    void quartz_write8(volatile void* addr, uint8_t val);
    void quartz_write16(volatile void* addr, uint16_t val);
    void quartz_write32(volatile void* addr, uint32_t val);
    void quartz_write64(volatile void* addr, uint64_t val);
    
    uint64_t quartz_atomic_load64(const volatile uint64_t* ptr);
    void     quartz_atomic_store64(volatile uint64_t* ptr, uint64_t val);
    uint64_t quartz_atomic_add64(volatile uint64_t* ptr, uint64_t val);
    uint64_t quartz_atomic_cas64(volatile uint64_t* ptr, uint64_t old_, uint64_t new_);
    
    void   quartz_sleep_ns(uint64_t nanoseconds);
    int64_t quartz_syscall6(int64_t nr, int64_t a1, int64_t a2,
                             int64_t a3, int64_t a4, int64_t a5, int64_t a6);
}

namespace quartz {

HardwareDirector::HardwareDirector() {
    // Open /dev/mem for raw hardware access (requires root; graceful fallback)
    mem_fd_ = open("/dev/mem", O_RDWR | O_SYNC);
    // mem_fd_ may be -1 in unprivileged context – that's OK
    
    detect_cpu_features();
}

HardwareDirector::~HardwareDirector() {
    if (mem_fd_ >= 0) ::close(mem_fd_);
}

void HardwareDirector::detect_cpu_features() {
#if defined(QUARTZ_ARCH_ARM64)
    has_simd_   = true;  // All ARM64 has NEON
    has_sve_    = false; // Would need HWCAP check
    // Check for SVE via /proc/cpuinfo or HWCAP
    FILE* f = fopen("/proc/cpuinfo", "r");
    if (f) {
        char line[256];
        while (fgets(line, sizeof(line), f)) {
            if (strstr(line, "sve")) { has_sve_ = true; break; }
        }
        fclose(f);
    }
#elif defined(QUARTZ_ARCH_X86_64)
    // CPUID check for AVX2
    u32 eax = 0, ebx = 0, ecx = 0, edx = 0;
    __asm__ volatile(
        "cpuid"
        : "=a"(eax), "=b"(ebx), "=c"(ecx), "=d"(edx)
        : "a"(7), "c"(0)
    );
    has_avx2_   = (ebx >> 5)  & 1;
    has_avx512_ = (ebx >> 16) & 1;
    has_simd_   = has_avx2_;
#endif
}

// ---- MMIO ----
void* HardwareDirector::mmap_phys(u64 phys_addr, usize len) {
    if (mem_fd_ < 0) return nullptr;
    void* ptr = mmap(nullptr, len,
                     PROT_READ | PROT_WRITE,
                     MAP_SHARED,
                     mem_fd_, (off_t)phys_addr);
    return (ptr == MAP_FAILED) ? nullptr : ptr;
}

void HardwareDirector::munmap_phys(void* vaddr, usize len) {
    if (vaddr) munmap(vaddr, len);
}

// ---- Register I/O ----
u8  HardwareDirector::read8(volatile void* addr)  noexcept { return quartz_read8(addr);  }
u16 HardwareDirector::read16(volatile void* addr) noexcept { return quartz_read16(addr); }
u32 HardwareDirector::read32(volatile void* addr) noexcept { return quartz_read32(addr); }
u64 HardwareDirector::read64(volatile void* addr) noexcept { return quartz_read64(addr); }

void HardwareDirector::write8(volatile void* addr, u8 val)   noexcept { quartz_write8(addr, val);  }
void HardwareDirector::write16(volatile void* addr, u16 val) noexcept { quartz_write16(addr, val); }
void HardwareDirector::write32(volatile void* addr, u32 val) noexcept { quartz_write32(addr, val); }
void HardwareDirector::write64(volatile void* addr, u64 val) noexcept { quartz_write64(addr, val); }

// ---- DMA ----
QResult<HardwareDirector::DMABuffer> HardwareDirector::dma_alloc(usize size) {
    // In userspace: use mmap with MAP_LOCKED for DMA-like memory
    void* virt = mmap(nullptr, size,
                      PROT_READ | PROT_WRITE,
                      MAP_PRIVATE | MAP_ANONYMOUS | MAP_LOCKED, -1, 0);
    if (virt == MAP_FAILED)
        return QResult<DMABuffer>(QError(QErrorKind::QE_MEMORY, "DMA alloc failed"));
    
    // mlock to prevent swapping
    mlock(virt, size);
    
    DMABuffer buf;
    buf.virt_addr = virt;
    buf.phys_addr = 0;  // Physical address lookup requires kernel driver
    buf.size      = size;
    buf.fd        = -1;
    return QResult<DMABuffer>(buf);
}

void HardwareDirector::dma_free(DMABuffer& buf) {
    if (buf.virt_addr) {
        munlock(buf.virt_addr, buf.size);
        munmap(buf.virt_addr, buf.size);
        buf.virt_addr = nullptr;
        buf.size      = 0;
    }
}

QResult<bool> HardwareDirector::dma_transfer(const DMABuffer& src, const DMABuffer& dst, usize len) {
    if (!src.virt_addr || !dst.virt_addr)
        return QResult<bool>(QError(QErrorKind::QE_MEMORY, "DMA transfer: null buffer"));
    usize cpy = std::min({len, src.size, dst.size});
    memcpy(dst.virt_addr, src.virt_addr, cpy);
    return QResult<bool>(true);
}

// ---- IRQ ----
bool HardwareDirector::register_irq(u32 irq_num, IRQHandler handler) {
    std::lock_guard<std::mutex> lk(irq_mtx_);
    irq_handlers_[irq_num] = std::move(handler);
    return true;
}

bool HardwareDirector::unregister_irq(u32 irq_num) {
    std::lock_guard<std::mutex> lk(irq_mtx_);
    return irq_handlers_.erase(irq_num) > 0;
}

// ---- ioctl ----
int HardwareDirector::hw_ioctl(int fd, unsigned long request, void* arg) {
    return ::ioctl(fd, request, arg);
}

// ---- CPU Controls ----
void    HardwareDirector::cpu_fence()                        noexcept { quartz_cpu_fence(); }
void    HardwareDirector::cpu_pause()                        noexcept { quartz_cpu_pause(); }
u64     HardwareDirector::cpu_rdtsc()                        noexcept { return quartz_cpu_rdtsc(); }
u32     HardwareDirector::cpu_core_id()                      noexcept { return quartz_cpu_core_id(); }
void    HardwareDirector::cpu_prefetch(const void* addr, int l) noexcept { quartz_cpu_prefetch(addr, l); }
void    HardwareDirector::cpu_cache_flush(void* addr, usize l)  noexcept { quartz_cache_flush(addr, l); }
u64     HardwareDirector::cpu_freq_hz()                      noexcept {
#if defined(QUARTZ_ARCH_ARM64)
    // Read CNTFRQ_EL0 — the counter frequency register
    u64 freq = 0;
    __asm__ volatile("mrs %0, cntfrq_el0" : "=r"(freq));
    return freq;
#else
    // On x86: read from /sys/devices/system/cpu/cpu0/cpufreq/cpuinfo_max_freq
    FILE* f = fopen("/sys/devices/system/cpu/cpu0/cpufreq/cpuinfo_max_freq", "r");
    if (!f) return 0;
    u64 khz = 0;
    fscanf(f, "%llu", (unsigned long long*)&khz);
    fclose(f);
    return khz * 1000;  // Convert kHz to Hz
#endif
}

// ---- Atomic primitives ----
u64  HardwareDirector::atomic_load64(const volatile u64* ptr)              noexcept { return quartz_atomic_load64(ptr); }
void HardwareDirector::atomic_store64(volatile u64* ptr, u64 val)          noexcept { quartz_atomic_store64(ptr, val); }
u64  HardwareDirector::atomic_add64(volatile u64* ptr, u64 val)            noexcept { return quartz_atomic_add64(ptr, val); }
u64  HardwareDirector::atomic_cas64(volatile u64* ptr, u64 old_, u64 new_) noexcept { return quartz_atomic_cas64(ptr, old_, new_); }

// ---- Architecture info ----
bool HardwareDirector::is_arm64()   const {
#ifdef QUARTZ_ARCH_ARM64
    return true;
#else
    return false;
#endif
}

bool HardwareDirector::is_x86_64()  const {
#ifdef QUARTZ_ARCH_X86_64
    return true;
#else
    return false;
#endif
}

bool HardwareDirector::has_simd()   const { return has_simd_; }
bool HardwareDirector::has_sve()    const { return has_sve_;  }
bool HardwareDirector::has_avx2()   const { return has_avx2_; }
bool HardwareDirector::has_avx512() const { return has_avx512_; }

// ---- GPU detection ----
bool HardwareDirector::gpu_available() const {
    // Check for /dev/dri/renderD128 (DRM render node)
    struct stat st;
    return stat("/dev/dri/renderD128", &st) == 0;
}

std::string HardwareDirector::gpu_name() const {
    FILE* f = popen("lspci -mm | grep -i 'VGA\\|3D\\|Display' | head -1", "r");
    if (!f) return "Unknown GPU";
    char buf[256] = {};
    if (fgets(buf, sizeof(buf), f)) {
        // Strip newline
        buf[strcspn(buf, "\n")] = '\0';
    }
    pclose(f);
    return std::string(buf);
}

// ---- Generic syscall ----
i64 HardwareDirector::syscall(i64 nr, i64 a1, i64 a2, i64 a3, i64 a4, i64 a5, i64 a6) {
    return quartz_syscall6(nr, a1, a2, a3, a4, a5, a6);
}

// ---- Sleep ----
void HardwareDirector::sleep_ns(u64 nanoseconds) noexcept {
    quartz_sleep_ns(nanoseconds);
}

void HardwareDirector::sleep_us(u64 microseconds) noexcept {
    quartz_sleep_ns(microseconds * 1000ULL);
}

void HardwareDirector::sleep_ms(u64 milliseconds) noexcept {
    quartz_sleep_ns(milliseconds * 1000000ULL);
}

} // namespace quartz
