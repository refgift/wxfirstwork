#include "test_framework.hpp"

#include <exception>
#include <iostream>

int main() {
    int passed = 0;
    int failed = 0;

    for (const auto& tc : firstwork::test::registry()) {
        try {
            tc.fn();
            ++passed;
        } catch (const std::exception& ex) {
            ++failed;
            std::cerr << "[FAIL] " << tc.suite << "." << tc.name << ": " << ex.what() << "\n";
        } catch (...) {
            ++failed;
            std::cerr << "[FAIL] " << tc.suite << "." << tc.name << ": unknown exception\n";
        }
    }

    std::cout << passed << " passed, " << failed << " failed ("
              << (passed + failed) << " total)\n";
    return failed == 0 ? 0 : 1;
}
