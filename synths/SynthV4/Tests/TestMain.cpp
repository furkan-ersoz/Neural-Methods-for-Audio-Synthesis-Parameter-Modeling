#include "TestFramework.h"
#include <cstring>

#if defined(__APPLE__)
extern "C" {
typedef void(malloc_logger_t)(uint32_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uint32_t);
extern malloc_logger_t* malloc_logger;
}
#endif

namespace test {

static int failures = 0;
static thread_local int allocations = 0;
static thread_local bool counting = false;

std::vector<Case>& cases() { static std::vector<Case> c; return c; }

void fail(const char* file, int line, const std::string& message) {
    ++failures;
    const char* base = std::strrchr(file, '/');
    std::printf("    FAIL %s:%d  %s\n", base ? base + 1 : file, line, message.c_str());
}

#if defined(__APPLE__)
static void onMalloc(uint32_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uint32_t) {
    if (counting) ++allocations;
}
AllocationCounter::AllocationCounter() { allocations = 0; malloc_logger = onMalloc; counting = true; }
AllocationCounter::~AllocationCounter() { counting = false; malloc_logger = nullptr; }
#else
#error "AllocationCounter is implemented for macOS only"
#endif
int AllocationCounter::count() const { return allocations; }

} // namespace test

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
