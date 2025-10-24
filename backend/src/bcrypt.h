#pragma once
#include <string>

namespace bcrypt {
    inline constexpr int DEFAULT_ROUNDS = 12;

    std::string generateHash(const std::string& password, int rounds = DEFAULT_ROUNDS);
    bool validatePassword(const std::string& password, const std::string& hash);
}