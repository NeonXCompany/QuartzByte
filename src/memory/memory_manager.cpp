#include "../../include/memory/memory_manager.hpp"
#include <cstdio>
#include <chrono>
#include <cstring>

namespace quartz {

MemoryManager::MemoryManager()
    : compiler_arena_(16 * 1024 * 1024),   // 16 MB
      runtime_arena_(64 * 1024 * 1024)     // 64 MB
{}

MemoryManager::~MemoryManager() {
    if (has_leak()) {
        fprintf(stderr,
            "[Quartz MemMgr] WARNING: memory leak detected!\n"
            "  allocated: %llu bytes\n"
            "  freed:     %llu bytes\n"
            "  leaked:    %llu bytes\n",
            (unsigned long long)total_alloc_.load(),
            (unsigned long long)total_free_.load(),
            (unsigned long long)(total_alloc_ - total_free_));
    }
}

void* MemoryManager::alloc(usize size) {
    void* ptr = nullptr;
    
    if      (size <= 8)   ptr = pool8_.alloc();
    else if (size <= 16)  ptr = pool16_.alloc();
    else if (size <= 32)  ptr = pool32_.alloc();
    else if (size <= 64)  ptr = pool64_.alloc();
    else if (size <= 128) ptr = pool128_.alloc();
    else if (size <= 256) ptr = pool256_.alloc();
    else {
        // Large allocation via malloc
        ptr = ::malloc(size);
        if (ptr) {
            std::lock_guard<std::mutex> lk(large_alloc_mtx_);
            using Clock = std::chrono::high_resolution_clock;
            u64 ts = (u64)Clock::now().time_since_epoch().count();
            large_allocs_.push_back({ptr, size, ts});
        }
    }
    
    if (ptr) track_alloc(ptr, size);
    return ptr;
}

void MemoryManager::free_mem(void* ptr, usize size) {
    if (!ptr) return;
    
    if      (size <= 8)   pool8_.free(ptr);
    else if (size <= 16)  pool16_.free(ptr);
    else if (size <= 32)  pool32_.free(ptr);
    else if (size <= 64)  pool64_.free(ptr);
    else if (size <= 128) pool128_.free(ptr);
    else if (size <= 256) pool256_.free(ptr);
    else {
        {
            std::lock_guard<std::mutex> lk(large_alloc_mtx_);
            for (auto it = large_allocs_.begin(); it != large_allocs_.end(); ++it) {
                if (it->ptr == ptr) {
                    large_allocs_.erase(it);
                    break;
                }
            }
        }
        ::free(ptr);
    }
    
    track_free(ptr, size);
}

void* MemoryManager::alloc_pages(usize n_pages) {
    usize sz = n_pages * 4096;
    void* ptr = mmap(nullptr, sz,
                     PROT_READ | PROT_WRITE,
                     MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (ptr == MAP_FAILED) return nullptr;
    track_alloc(ptr, sz);
    return ptr;
}

void MemoryManager::free_pages(void* ptr, usize n_pages) {
    if (!ptr) return;
    usize sz = n_pages * 4096;
    munmap(ptr, sz);
    track_free(ptr, sz);
}

void MemoryManager::track_alloc(void* /*ptr*/, usize sz) {
    total_alloc_.fetch_add(sz, std::memory_order_relaxed);
    u64 cur = current_usage_.fetch_add(sz, std::memory_order_relaxed) + sz;
    // Update peak
    u64 pk = peak_usage_.load(std::memory_order_relaxed);
    while (cur > pk && !peak_usage_.compare_exchange_weak(pk, cur,
            std::memory_order_relaxed, std::memory_order_relaxed)) {}
}

void MemoryManager::track_free(void* /*ptr*/, usize sz) {
    total_free_.fetch_add(sz, std::memory_order_relaxed);
    current_usage_.fetch_sub(sz, std::memory_order_relaxed);
}

void MemoryManager::print_stats() const {
    printf("[Quartz MemMgr] Statistics:\n");
    printf("  total allocated: %llu bytes (%.2f MB)\n",
           (unsigned long long)total_alloc_.load(),
           (double)total_alloc_.load() / (1024.0 * 1024.0));
    printf("  total freed:     %llu bytes (%.2f MB)\n",
           (unsigned long long)total_free_.load(),
           (double)total_free_.load() / (1024.0 * 1024.0));
    printf("  current usage:   %llu bytes (%.2f MB)\n",
           (unsigned long long)current_usage_.load(),
           (double)current_usage_.load() / (1024.0 * 1024.0));
    printf("  peak usage:      %llu bytes (%.2f MB)\n",
           (unsigned long long)peak_usage_.load(),
           (double)peak_usage_.load() / (1024.0 * 1024.0));
    printf("  leak: %s\n", has_leak() ? "YES (WARNING)" : "No");
}

} // namespace quartz
