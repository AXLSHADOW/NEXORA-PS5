#pragma once

#include <exception>
#include <sstream>
#include <stdexcept>
#include <string>

namespace nexora::test {

class TestAssertionFailure : public std::runtime_error {
public:
    TestAssertionFailure(const char* expr, const char* file, int line, const std::string& message = "")
        : std::runtime_error(format_failure(expr, file, line, message)),
          expr_(expr), file_(file), line_(line) {}

    [[nodiscard]] const char* expression() const noexcept { return expr_; }
    [[nodiscard]] const char* file() const noexcept { return file_; }
    [[nodiscard]] int line() const noexcept { return line_; }

private:
    static std::string format_failure(const char* expr, const char* file, int line, const std::string& message) {
        std::ostringstream oss;
        oss << "Assertion failed: (" << expr << ") at " << file << ":" << line;
        if (!message.empty()) {
            oss << " [" << message << "]";
        }
        return oss.str();
    }

    const char* expr_;
    const char* file_;
    int line_;
};

inline void check_condition(bool condition, const char* expr, const char* file, int line, const std::string& message = "") {
    if (!condition) {
        throw TestAssertionFailure(expr, file, line, message);
    }
}

} // namespace nexora::test

#define NEXORA_CHECK(expr) ::nexora::test::check_condition(static_cast<bool>(expr), #expr, __FILE__, __LINE__)
#define NEXORA_CHECK_MSG(expr, msg) ::nexora::test::check_condition(static_cast<bool>(expr), #expr, __FILE__, __LINE__, msg)
#define TEST_ASSERT(expr) NEXORA_CHECK(expr)
