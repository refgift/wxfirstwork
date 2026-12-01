#pragma once

#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace firstwork::test {

struct TestCase {
    std::string suite;
    std::string name;
    void (*fn)();
};

inline std::vector<TestCase>& registry() {
    static std::vector<TestCase> cases;
    return cases;
}

struct Registrar {
    Registrar(std::string suite, std::string name, void (*fn)()) {
        registry().push_back(TestCase{std::move(suite), std::move(name), fn});
    }
};

struct Failure : std::runtime_error {
    using std::runtime_error::runtime_error;
};

#define FW_TEST(suite, name)                                                     \
    static void fw_test_##suite##_##name();                                      \
    static ::firstwork::test::Registrar fw_reg_##suite##_##name(                 \
        #suite, #name, &fw_test_##suite##_##name                                 \
    );                                                                           \
    static void fw_test_##suite##_##name()

#define EXPECT_TRUE(cond)                                                        \
    do {                                                                         \
        if (!(cond)) {                                                           \
            std::ostringstream oss;                                              \
            oss << __FILE__ << ":" << __LINE__ << ": expected true: " << #cond;  \
            throw ::firstwork::test::Failure(oss.str());                         \
        }                                                                        \
    } while (false)

#define EXPECT_FALSE(cond) EXPECT_TRUE(!(cond))

#define EXPECT_EQ(actual, expected)                                              \
    do {                                                                         \
        const auto& a_ = (actual);                                               \
        const auto& e_ = (expected);                                             \
        if (!(a_ == e_)) {                                                       \
            std::ostringstream oss;                                              \
            oss << __FILE__ << ":" << __LINE__ << ": mismatch for " << #actual   \
                << " == " << #expected;                                          \
            throw ::firstwork::test::Failure(oss.str());                         \
        }                                                                        \
    } while (false)

} // namespace firstwork::test
