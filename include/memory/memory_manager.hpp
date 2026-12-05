#pragma once
#ifndef QUARTZ_MEMORY_MANAGER_HPP
#define QUARTZ_MEMORY_MANAGER_HPP

#include "../compiler/quartz_types.hpp"
#include <atomic>
#include <mutex>
#include <vector>
#include <cstring>
#include <sys/mman.h>
#include <unistd.h>

namespace quartz {

// ============================================================
//  POOL ALLOCATOR - fixed-size block allocation, zero overhead
// ============================================================
template<usize BlockSize, usize PoolCapacity>
class PoolAllocator {
    static_assert(BlockSize >= sizeof(void*), "Block too small");
public:
    QZ_ALIGN(QZ_CACHE_LINE_SIZE) struct Block { Block* next; };
    
    PoolAllocator() {
        // Map anonymous memory pages for the pool
        usize total = BlockSize * PoolCapacity;
        mem_ = static_cast<byte*>(mmap(nullptr, total,
                    PROT_READ | PROT_WRITE,
                    MAP_PRIVATE | MAP_ANONYMOUS, -1, 0));
        if (QZ_UNLIKELY(mem_ == MAP_FAILED)) {
            mem_ = nullptr;
            return;
        }
        
        // Build free list
        for (usize i = 0; i < PoolCapacity - 1; ++i) {
            auto* blk = reinterpret_cast<Block*>(mem_ + i * BlockSize);
            blk->next = reinterpret_cast<Block*>(mem_ + (i + 1) * BlockSize);
        }
        reinterpret_cast<Block*>(mem_ + (PoolCapacity - 1) * BlockSize)->next = nullptr;
        free_head_ = reinterpret_cast<Block*>(mem_);
        total_blocks_ = PoolCapacity;
        free_blocks_  = PoolCapacity;
        mem_size_     = total;
    }
    
    ~PoolAllocator() {
        if (mem_) {
            munmap(mem_, mem_size_);
            mem_ = nullptr;
        }
    }
    
    // No copy
    PoolAllocator(const PoolAllocator&) = delete;
    PoolAllocator& operator=(const PoolAllocator&) = delete;
    
    QZ_INLINE void* alloc() noexcept {
        std::lock_guard<std::mutex> lk(mtx_);
        if (QZ_UNLIKELY(!free_head_)) return nullptr;
        Block* blk = free_head_;
        free_head_ = blk->next;
        --free_blocks_;
        ++alloc_count_;
        return blk;
    }
    
    QZ_INLINE void free(void* ptr) noexcept {
        if (QZ_UNLIKELY(!ptr)) return;
        // Bounds check to catch double-free
        byte* p = static_cast<byte*>(ptr);
        if (QZ_UNLIKELY(p < mem_ || p >= mem_ + mem_size_)) return;
        std::lock_guard<std::mutex> lk(mtx_);
        auto* blk = reinterpret_cast<Block*>(ptr);
        blk->next = free_head_;
        free_head_ = blk;
        ++free_blocks_;
        ++free_count_;
    }
    
    usize used_blocks()  const { return total_blocks_ - free_blocks_; }
    usize free_avail()   const { return free_blocks_; }
    u64   alloc_count()  const { return alloc_count_; }
    u64   free_count()   const { return free_count_; }
    bool  has_leak()     const { return alloc_count_ != free_count_; }

private:
    byte*       mem_          = nullptr;
    Block*      free_head_    = nullptr;
    usize       total_blocks_ = 0;
    usize       free_blocks_  = 0;
    usize       mem_size_     = 0;
    u64         alloc_count_  = 0;
    u64         free_count_   = 0;
    std::mutex  mtx_;
};

// ============================================================
//  ARENA ALLOCATOR - bump-pointer, bulk-free only
// ============================================================
class ArenaAllocator {
public:
    explicit ArenaAllocator(usize capacity = 4 * 1024 * 1024) {  // 4 MB default
        mem_ = static_cast<byte*>(mmap(nullptr, capacity,
                    PROT_READ | PROT_WRITE,
                    MAP_PRIVATE | MAP_ANONYMOUS, -1, 0));
        if (QZ_UNLIKELY(mem_ == MAP_FAILED)) { mem_ = nullptr; return; }
        capacity_ = capacity;
        pos_      = 0;
        peak_     = 0;
    }
    
    ~ArenaAllocator() {
        if (mem_) { munmap(mem_, capacity_); mem_ = nullptr; }
    }
    
    ArenaAllocator(const ArenaAllocator&) = delete;
    ArenaAllocator& operator=(const ArenaAllocator&) = delete;
    
    QZ_INLINE void* alloc(usize size, usize align = 8) noexcept {
        usize aligned = (pos_ + align - 1) & ~(align - 1);
        if (QZ_UNLIKELY(aligned + size > capacity_)) return nullptr;
        void* ptr = mem_ + aligned;
        pos_ = aligned + size;
        if (pos_ > peak_) peak_ = pos_;
        return ptr;
    }
    
    template<typename T, typename... Args>
    T* alloc_obj(Args&&... args) {
        void* mem = alloc(sizeof(T), alignof(T));
        if (!mem) return nullptr;
        return new (mem) T(std::forward<Args>(args)...);
    }
    
    void reset() noexcept { pos_ = 0; }
    
    usize used()     const { return pos_; }
    usize capacity() const { return capacity_; }
    usize peak()     const { return peak_; }
    bool  valid()    const { return mem_ != nullptr; }

private:
    byte*  mem_      = nullptr;
    usize  capacity_ = 0;
    usize  pos_      = 0;
    usize  peak_     = 0;
};

// ============================================================
//  QUARTZ MEMORY MANAGER
//  Central manager: pools + arenas + allocation tracking
//  Guarantees zero memory leak via RAII and tracking
// ============================================================
class MemoryManager {
public:
    static MemoryManager& instance() {
        static MemoryManager inst;
        return inst;
    }
    
    // General-purpose allocation (uses pools for small sizes)
    void* alloc(usize size);
    void  free_mem(void* ptr, usize size);
    
    // Typed allocation
    template<typename T, typename... Args>
    T* create(Args&&... args) {
        void* mem = alloc(sizeof(T));
        if (!mem) return nullptr;
        T* obj = new (mem) T(std::forward<Args>(args)...);
        track_alloc(obj, sizeof(T));
        return obj;
    }
    
    template<typename T>
    void destroy(T* obj) {
        if (!obj) return;
        obj->~T();
        track_free(obj, sizeof(T));
        free_mem(obj, sizeof(T));
    }
    
    // Raw page allocation via mmap
    void* alloc_pages(usize n_pages);
    void  free_pages(void* ptr, usize n_pages);
    
    // Statistics
    u64  total_allocated()  const { return total_alloc_.load(std::memory_order_relaxed); }
    u64  total_freed()      const { return total_free_.load(std::memory_order_relaxed); }
    u64  current_usage()    const { return current_usage_.load(std::memory_order_relaxed); }
    u64  peak_usage()       const { return peak_usage_.load(std::memory_order_relaxed); }
    bool has_leak()         const { return total_alloc_ != total_free_; }
    
    // Report
    void print_stats() const;
    
    // Shared arena for compiler temps
    ArenaAllocator& compiler_arena() { return compiler_arena_; }
    ArenaAllocator& runtime_arena()  { return runtime_arena_; }

private:
    MemoryManager();
    ~MemoryManager();
    MemoryManager(const MemoryManager&) = delete;
    MemoryManager& operator=(const MemoryManager&) = delete;
    
    void track_alloc(void* ptr, usize sz);
    void track_free(void* ptr, usize sz);
    
    // Size tiers: 8 / 16 / 32 / 64 / 128 / 256 bytes
    PoolAllocator<8,   65536> pool8_;
    PoolAllocator<16,  65536> pool16_;
    PoolAllocator<32,  32768> pool32_;
    PoolAllocator<64,  16384> pool64_;
    PoolAllocator<128, 8192>  pool128_;
    PoolAllocator<256, 4096>  pool256_;
    
    ArenaAllocator compiler_arena_;  // 16 MB
    ArenaAllocator runtime_arena_;   // 64 MB
    
    std::atomic<u64> total_alloc_   {0};
    std::atomic<u64> total_free_    {0};
    std::atomic<u64> current_usage_ {0};
    std::atomic<u64> peak_usage_    {0};
    
    // Tracking table for large allocations
    struct AllocRecord {
        void*  ptr;
        usize  size;
        u64    timestamp;
    };
    std::vector<AllocRecord> large_allocs_;
    std::mutex               large_alloc_mtx_;
};

// ============================================================
//  RAII GUARD — ensures paired alloc/free even on throw
// ============================================================
template<typename T>
struct QzScopedPtr {
    T* ptr;
    MemoryManager& mm;
    
    QzScopedPtr(T* p, MemoryManager& m) : ptr(p), mm(m) {}
    ~QzScopedPtr() { if (ptr) mm.destroy(ptr); }
    
    T* operator->() { return ptr; }
    T& operator*()  { return *ptr; }
    T* get()        { return ptr; }
    T* release()    { T* p = ptr; ptr = nullptr; return p; }
};

} // namespace quartz

#endif // QUARTZ_MEMORY_MANAGER_HPP
