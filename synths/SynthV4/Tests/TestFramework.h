#pragma once
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

namespace test {

struct Case { std::string name; std::function<void()> body; };
std::vector<Case>& cases();
void fail(const char* file, int line, const std::string& message);

struct Registrar {
    Registrar(const char* name, std::function<void()> body) { cases().push_back({name, std::move(body)}); }
};

// Counts every malloc/calloc/realloc/free made by the current thread, not only operator new.
class AllocationCounter {
public:
    AllocationCounter();
    ~AllocationCounter();
    int count() const;
};

template <class T> std::string show(const T& v) {
    if constexpr (std::is_convertible_v<T, std::string>) return std::string(v);
    else return std::to_string(v);
}

} // namespace test

#define TEST(group, name) \
    static void group##_##name(); \
    static ::test::Registrar reg_##group##_##name(#group "." #name, group##_##name); \
    static void group##_##name()

#define CHECK(cond) \
    do { if (!(cond)) ::test::fail(__FILE__, __LINE__, #cond); } while (0)

#define CHECK_MSG(cond, msg) \
    do { if (!(cond)) ::test::fail(__FILE__, __LINE__, std::string(#cond) + "  [" + (msg) + "]"); } while (0)

#define CHECK_EQ(a, b) \
    do { const auto va = (a); const auto vb = (b); \
         if (!(va == vb)) ::test::fail(__FILE__, __LINE__, std::string(#a " == " #b "  [") + ::test::show(va) + " / " + ::test::show(vb) + "]"); } while (0)

#define CHECK_NEAR(a, b, tol) \
    do { const double va = (a), vb = (b); \
         if (!(std::abs(va - vb) <= (tol))) ::test::fail(__FILE__, __LINE__, std::string(#a " ~ " #b "  [") + std::to_string(va) + " / " + std::to_string(vb) + "]"); } while (0)
