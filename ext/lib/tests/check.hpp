// A small test framework: TEST(name) { CHECK(condition); EQUAL(actual, expected); }
#pragma once

#include <cmath>
#include <sstream>
#include <string>
#include <type_traits>
#include <vector>

#include "sharpexcel/sharpexcel.hpp"

namespace check {

struct Test {
    const char* name;
    void (*run)();
};

std::vector<Test>& tests();
void passed() noexcept;
void fail(const char* file, int line, const std::string& message);

inline int add(const char* name, void (*run)()) {
    tests().push_back({name, run});
    return 0;
}

inline std::string show(const sharpexcel::CellValue& v) {
    static constexpr const char* kTypes[] = {"null", "number", "boolean", "text", "error", "rich text", "formula"};
    return std::string(kTypes[static_cast<int>(v.type())]) + " '" + v.toString().substr(0, 300) + "'";
}

template <class T>
std::string show(const T& v) {
    if constexpr (std::is_enum_v<T>) {
        return std::to_string(static_cast<long long>(v));
    } else {
        std::ostringstream out;
        out.precision(17);
        out << std::boolalpha << v;
        return "'" + out.str().substr(0, 300) + "'";
    }
}

template <class A, class B>
bool same(const A& a, const B& b) {
    if constexpr (std::is_integral_v<A> && std::is_integral_v<B>) return static_cast<long long>(a) == static_cast<long long>(b);
    else return a == b;
}

template <class A, class B>
void equal(const char* file, int line, const char* expression, const A& actual, const B& expected) {
    if (same(actual, expected)) passed();
    else fail(file, line, std::string(expression) + " → " + show(actual) + ", expected " + show(expected));
}

inline void near(const char* file, int line, const char* expression, double actual, double expected, double tolerance) {
    if (std::abs(actual - expected) <= tolerance * std::fmax(1.0, std::abs(expected))) passed();
    else fail(file, line, std::string(expression) + " → " + show(actual) + ", expected " + show(expected));
}

/// Content of the named test file (tests/data).
std::string data(const std::string& name);

}  // namespace check

#define TEST(name)                                                      \
    static void test_##name();                                          \
    [[maybe_unused]] static const int registered_##name = check::add(#name, test_##name); \
    static void test_##name()

#define CHECK(condition) \
    ((condition) ? check::passed() : check::fail(__FILE__, __LINE__, #condition))
#define EQUAL(actual, expected) check::equal(__FILE__, __LINE__, #actual, actual, expected)
#define NEAR(actual, expected) check::near(__FILE__, __LINE__, #actual, actual, expected, 1e-9)

/// The expression must throw an exception of the given type.
#define THROWS(expression, type)                                                     \
    do {                                                                             \
        bool thrown = false;                                                         \
        try {                                                                        \
            static_cast<void>(expression);                                           \
        } catch (const type&) {                                                      \
            thrown = true;                                                           \
        }                                                                            \
        if (thrown) check::passed();                                                 \
        else check::fail(__FILE__, __LINE__, #expression " did not throw"); \
    } while (false)
