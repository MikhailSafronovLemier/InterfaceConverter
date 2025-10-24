#include "bcrypt.h"
#include <openssl/sha.h>
#include <openssl/rand.h>
#include <sstream>
#include <vector>
#include <iomanip>
#include <iostream>

namespace bcrypt {


std::string generateHash(const std::string& password, int rounds) {

    unsigned char salt[16];
    RAND_bytes(salt, 16);
    
    // SHA256(пароль + соль)
    unsigned char hash[SHA256_DIGEST_LENGTH];
    std::string salted_password = password + std::string((char*)salt, 16);
    SHA256((unsigned char*)salted_password.c_str(), salted_password.length(), hash);
    

    std::ostringstream oss;
    oss << "$2b$" << std::setw(2) << std::setfill('0') << rounds << "$";
    

    for (int i = 0; i < 16; i++) {
        oss << std::hex << std::setw(2) << std::setfill('0') << (int)salt[i];
    }
    oss << "$";
    

    for (int i = 0; i < SHA256_DIGEST_LENGTH; i++) {
        oss << std::hex << std::setw(2) << std::setfill('0') << (int)hash[i];
    }
    
    return oss.str();
}

bool validatePassword(const std::string& password, const std::string& hash) {
    try {
        // парсинг хэш
        if (hash.substr(0, 4) != "$2b$") return false;
        
        size_t first_dollar = hash.find('$', 4);
        if (first_dollar == std::string::npos) return false;
        
        size_t second_dollar = hash.find('$', first_dollar + 1);
        if (second_dollar == std::string::npos) return false;
        

        std::string salt_hex = hash.substr(first_dollar + 1, second_dollar - first_dollar - 1);
        if (salt_hex.length() != 32) return false; // 16 байт в hex = 32 символа
        

        std::vector<unsigned char> salt;
        for (size_t i = 0; i < salt_hex.length(); i += 2) {
            int byte = std::stoi(salt_hex.substr(i, 2), nullptr, 16);
            salt.push_back(static_cast<unsigned char>(byte));
        }
        

        unsigned char new_hash[SHA256_DIGEST_LENGTH];
        std::string salted_password = password + std::string((char*)salt.data(), salt.size());
        SHA256((unsigned char*)salted_password.c_str(), salted_password.length(), new_hash);
        

        std::string stored_hash_hex = hash.substr(second_dollar + 1);
        for (size_t i = 0; i < SHA256_DIGEST_LENGTH; i++) {
            std::string hex_byte = stored_hash_hex.substr(i * 2, 2);
            int stored_byte = std::stoi(hex_byte, nullptr, 16);
            if (stored_byte != (int)new_hash[i]) {
                return false;
            }
        }
        
        return true;
        
    } catch (const std::exception& e) {
        std::cerr << "[BCRYPT] Error: " << e.what() << std::endl;
        return false;
    }
}

} 