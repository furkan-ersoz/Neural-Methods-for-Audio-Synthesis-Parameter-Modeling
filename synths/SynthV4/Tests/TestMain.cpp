#include "TestFramework.h"
#include <cstdlib>
#include <cstring>
#include <new>

#if defined(__APPLE__)
#include <atomic>
#include <pthread.h>
extern "C" {
typedef void(malloc_logger_t)(uint32_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uint32_t);
extern malloc_logger_t* malloc_logger;
}
#elif defined(__GLIBC__)
#include <cerrno>
extern "C" {
void* __libc_malloc(std::size_t);
void* __libc_calloc(std::size_t, std::size_t);
void* __libc_realloc(void*, std::size_t);
void* __libc_memalign(std::size_t, std::size_t);
void __libc_free(void*);
}
#endif

namespace test {

static int failures = 0;
static thread_local int allocations = 0;
#if !defined(__APPLE__)
static thread_local bool counting = false;
#endif

std::vector<Case>& cases() { static std::vector<Case> c; return c; }

void fail(const char* file, int line, const std::string& message) {
    ++failures;
    const char* base = std::strrchr(file, '/');
    if (base == nullptr) base = std::strrchr(file, '\\');
    std::printf("    FAIL %s:%d  %s\n", base ? base + 1 : file, line, message.c_str());
}

#if defined(__APPLE__)
// No thread_local in here: its first use in a new thread allocates, which would call this again. It also stays installed,
// because another thread may be about to call it.
static std::atomic<pthread_t> counted{nullptr};
static void onMalloc(uint32_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uint32_t) {
    if (counted.load(std::memory_order_relaxed) == pthread_self()) ++allocations;
}
AllocationCounter::AllocationCounter() { allocations = 0; malloc_logger = onMalloc; counted = pthread_self(); }
AllocationCounter::~AllocationCounter() { counted = nullptr; }
#elif defined(__GLIBC__)
static void* seen(void* p) {
    if (counting) ++allocations;
    return p;
}
AllocationCounter::AllocationCounter() { allocations = 0; counting = true; }
AllocationCounter::~AllocationCounter() { counting = false; }
#else // operator new and delete only
static void* seen(void* p) {
    if (counting) ++allocations;
    return p;
}
AllocationCounter::AllocationCounter() { allocations = 0; counting = true; }
AllocationCounter::~AllocationCounter() { counting = false; }
#endif
int AllocationCounter::count() const { return allocations; }

} // namespace test

#if defined(__GLIBC__)
extern "C" {
void* malloc(std::size_t n) noexcept { return test::seen(__libc_malloc(n)); }
void* calloc(std::size_t n, std::size_t size) noexcept { return test::seen(__libc_calloc(n, size)); }
void* realloc(void* p, std::size_t n) noexcept { return test::seen(__libc_realloc(p, n)); }
void* memalign(std::size_t align, std::size_t n) noexcept { return test::seen(__libc_memalign(align, n)); }
void* aligned_alloc(std::size_t align, std::size_t n) noexcept { return test::seen(__libc_memalign(align, n)); }
int posix_memalign(void** out, std::size_t align, std::size_t n) noexcept {
    *out = test::seen(__libc_memalign(align, n));
    return *out != nullptr ? 0 : ENOMEM;
}
void free(void* p) noexcept { __libc_free(test::seen(p)); }
}
#elif !defined(__APPLE__)
void* operator new(std::size_t n) {
    if (void* p = test::seen(std::malloc(n > 0 ? n : 1))) return p;
    throw std::bad_alloc();
}
void operator delete(void* p) noexcept { std::free(test::seen(p)); }
void operator delete(void* p, std::size_t) noexcept { std::free(test::seen(p)); }
#endif

int main(int argc, char** argv) {
    const std::string filter = argc > 1 ? argv[1] : "";
    int ran = 0, failed = 0;
    for (auto& c : test::cases()) {
        if (c.name.rfind(filter, 0) != 0) continue;
        const int before = test::failures;
        c.body();
        ++ran;
        const bool ok = test::failures == before;
        if (!ok) ++failed;
        std::printf("%s %s\n", ok ? "ok  " : "FAIL", c.name.c_str());
    }
    std::printf("%d test, %d basarisiz\n", ran, failed);
    return (failed != 0 || ran == 0) ? 1 : 0;
}
