// Usage: sharpexcel_tests [part of a name]   (SHARPEXCEL_TIMES=1 also prints how long slow tests take)
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <fstream>
#include <iostream>
#include <iterator>

#include "check.hpp"

namespace check {

namespace {
int passes = 0;
int failures = 0;
}  // namespace

std::vector<Test>& tests() {
    static std::vector<Test> list;
    return list;
}

void passed() noexcept { ++passes; }

void fail(const char* file, int line, const std::string& message) {
    ++failures;
    const char* slash = std::strrchr(file, '/');
    std::cout << "  " << (slash ? slash + 1 : file) << ":" << line << ": " << message << "\n";
}

std::string data(const std::string& name) {
    std::ifstream in(std::string(SHARPEXCEL_TEST_DATA) + "/" + name, std::ios::binary);
    if (!in) throw std::runtime_error("Test data not found: " + name);
    return std::string(std::istreambuf_iterator<char>(in), {});
}

}  // namespace check

int main(int argc, char** argv) {
    int ran = 0;
    for (const check::Test& test : check::tests()) {
        if (argc > 1 && std::string(test.name).find(argv[1]) == std::string::npos) continue;
        ++ran;
        if (std::getenv("CI")) std::cout << test.name << std::endl;  // in case it does not come back
        const int before = check::failures;
        const auto start = std::chrono::steady_clock::now();
        try {
            test.run();
        } catch (const std::exception& e) {
            check::fail(test.name, 0, std::string("unexpected exception: ") + e.what());
        }
        const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        if (took > 0.1 && std::getenv("SHARPEXCEL_TIMES")) std::cout << "  " << took << " s  " << test.name << "\n";
        if (check::failures != before) std::cout << "FAILED " << test.name << "\n";
    }
    std::cout << ran << " tests, " << check::passes << " checks passed, " << check::failures << " failures\n";
    return check::failures == 0 && ran > 0 ? 0 : 1;
}
