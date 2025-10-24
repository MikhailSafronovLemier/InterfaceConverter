#include "AuthHandler.h"
#include "bcrypt.h"
#include "Logger.h"
#include <nlohmann/json.hpp>
#include <iomanip>
#include <sstream>
#include <iostream>
#include <openssl/sha.h>
#include <fstream>

using json = nlohmann::json;

extern void logRequest(const std::string&);

static std::string base64_encode(const std::string &in) {
    const std::string base64_chars =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    int val = 0, valb = -6;
    for (unsigned char c : in) {
        val = (val << 8) + c;
        valb += 8;
        while (valb >= 0) {
            out.push_back(base64_chars[(val >> valb) & 0x3F]);
            valb -= 6;
        }
    }
    if (valb > -6) out.push_back(base64_chars[((val << 8) >> (valb + 8)) & 0x3F]);
    while (out.size() % 4) out.push_back('=');
    return out;
}


static std::string hmac_sha256(const std::string &key, const std::string &data) {
    unsigned char digest[SHA256_DIGEST_LENGTH];

    std::string key_padded = key;
    if (key_padded.length() > 64) {
        unsigned char key_hash[SHA256_DIGEST_LENGTH];
        SHA256((unsigned char*)key_padded.c_str(), key_padded.length(), key_hash);
        key_padded = std::string((char*)key_hash, SHA256_DIGEST_LENGTH);
    }
    key_padded.resize(64, '\0');
    
    std::string o_key_pad(64, 0x5c);
    std::string i_key_pad(64, 0x36);
    
    for (size_t i = 0; i < 64; i++) {
        o_key_pad[i] ^= key_padded[i];
        i_key_pad[i] ^= key_padded[i];
    }
    

    unsigned char first_hash[SHA256_DIGEST_LENGTH];
    std::string first_input = i_key_pad + data;
    SHA256((unsigned char*)first_input.c_str(), first_input.length(), first_hash);

    std::string second_input = o_key_pad + std::string((char*)first_hash, SHA256_DIGEST_LENGTH);
    SHA256((unsigned char*)second_input.c_str(), second_input.length(), digest);
    

    std::stringstream ss;
    for (int i = 0; i < SHA256_DIGEST_LENGTH; i++) {
        ss << std::hex << std::setw(2) << std::setfill('0') << (int)digest[i];
    }
    return ss.str();
}

static const std::string PASSWORDS_FILE = "/etc/rs_gateway/passwords.json";

static std::unordered_map<std::string, std::string> loadUsers() {
    std::unordered_map<std::string, std::string> users;
    
    // Пытаемся загрузить из файла
    std::ifstream file(PASSWORDS_FILE);
    if (file.is_open()) {
        try {
            json j;
            file >> j;
            for (auto& [username, password_hash] : j.items()) {
                users[username] = password_hash;
            }
            logRequest("[AUTH] Loaded users from file: " + std::to_string(users.size()));
            return users;
        } catch (const std::exception& e) {
            logRequest("[AUTH] Error loading passwords file: " + std::string(e.what()));
        }
    }
    
    // Если файла нет или ошибка - создаем дефолтных пользователей
    users = {
        {"admin", bcrypt::generateHash("admin123")},
        {"user",  bcrypt::generateHash("user123")}
    };
    
    // Сохраняем дефолтных пользователей в файл
    std::ofstream outfile(PASSWORDS_FILE);
    if (outfile.is_open()) {
        json j;
        for (const auto& [username, password_hash] : users) {
            j[username] = password_hash;
        }
        outfile << j.dump(4);
        logRequest("[AUTH] Created default passwords file");
    }
    
    return users;
}

static bool saveUsers(const std::unordered_map<std::string, std::string>& users) {
    try {
        // Создаем директорию если не существует
        std::string dir = PASSWORDS_FILE.substr(0, PASSWORDS_FILE.find_last_of('/'));
        system(("mkdir -p " + dir).c_str());
        
        std::ofstream file(PASSWORDS_FILE);
        if (!file.is_open()) {
            logRequest("[AUTH] Error: Cannot open passwords file for writing");
            return false;
        }
        
        json j;
        for (const auto& [username, password_hash] : users) {
            j[username] = password_hash;
        }
        file << j.dump(4);
        logRequest("[AUTH] Passwords saved to file");
        return true;
    } catch (const std::exception& e) {
        logRequest("[AUTH] Error saving passwords: " + std::string(e.what()));
        return false;
    }
}

AuthHandler::AuthHandler() : users_(loadUsers()) {}

void AuthHandler::handleLogin(const Request& req, Response& res) {
    try {
        auto data = json::parse(req.body);
        std::string username = data.value("username", "");
        std::string password = data.value("password", "");
        bool rememberMe = data.value("rememberMe", false);

        logRequest("[LOGIN] user='" + username + "' rememberMe=" + (rememberMe ? "true" : "false"));

        auto it = users_.find(username);
        if (it == users_.end()) {
            logRequest("[LOGIN] Unknown username '" + username + "'");
            res.status = 401;
            res.body = R"({"error": "Invalid credentials"})";
            return;
        }

        // ТОЛЬКО проверка через bcrypt - убрана прямая проверка дефолтных паролей
        bool ok = bcrypt::validatePassword(password, it->second);

        logRequest("[LOGIN] Password check result: " + std::string(ok ? "true" : "false"));

        if (ok) {
            std::string token = generateSimpleToken(username, rememberMe);
            logRequest("[LOGIN] Token issued: " + token);

            json response = {
                {"success", true},
                {"token", token},
                {"username", username},
                {"rememberMe", rememberMe}
            };
            res.status = 200;
            res.body = response.dump();
            res.headers["Authorization"] = "Bearer " + token;
        } else {
            logRequest("[LOGIN] Wrong password for '" + username + "'");
            res.status = 401;
            res.body = R"({"error": "Invalid credentials"})";
        }
    } catch (const std::exception& e) {
        logRequest(std::string("[LOGIN] Exception: ") + e.what());
        res.status = 400;
        res.body = R"({"error": "Invalid request"})";
    }
}

std::string AuthHandler::generateSimpleToken(const std::string& username, bool rememberMe) {
    std::time_t now = std::time(nullptr);
    std::time_t expiry = rememberMe ? now + 24 * 3600 : now + 15 * 60;   // 15 min def & 24h rememberMe 

    json payload = {{"username", username}, {"iat", now}, {"exp", expiry}};  //
    std::string signature = hmac_sha256("secret_key", payload.dump());

    std::string token = base64_encode(payload.dump()) + "." + base64_encode(signature);
    validTokens_[token] = {expiry, rememberMe};
    
    logRequest("[TOKEN] Generated for '" + username + "', exp=" + std::to_string(expiry));
    return token;
}

bool AuthHandler::validateToken(const std::string& token) {
    auto it = validTokens_.find(token);
    if (it == validTokens_.end()) {
        logRequest("[TOKEN] Unknown token: " + token);
        return false;
    }
    
    std::time_t now = std::time(nullptr);
    if (it->second.expiry < now) {
        logRequest("[TOKEN] Token expired");
        validTokens_.erase(it);
        return false;
    }
    
    logRequest("[TOKEN] Valid");
    return true;
}

void AuthHandler::handleLogout(const Request& req, Response& res) {
    auto auth_it = req.headers.find("Authorization");
    if (auth_it != req.headers.end()) {
        std::string auth = auth_it->second;
        if (auth.find("Bearer ") == 0) {
            std::string token = auth.substr(7);
            logRequest("[LOGOUT] Drop token: " + token);
            validTokens_.erase(token);
        }
    }
    res.status = 200;
    res.body = R"({"success": true, "message": "Logged out"})";
}

void AuthHandler::handleChangePassword(const Request& req, Response& res) {
    try {
        auto data = json::parse(req.body);
        std::string current = data.value("current_password", "");
        std::string newpass = data.value("new_password", "");
        
        // Получаем username из токена авторизации
        std::string username = "admin"; // По умолчанию для admin, так как других пользователей не будет
        
        logRequest("[CHPASS] Password change requested for user: " + username);

        auto it = users_.find(username);
        if (it == users_.end()) {
            logRequest("[CHPASS] Unknown user: " + username);
            res.status = 404;
            res.body = R"({"error": "User not found"})";
            return;
        }

        // Проверяем текущий пароль ТОЛЬКО через bcrypt
        bool currentPasswordValid = bcrypt::validatePassword(current, it->second);

        if (!currentPasswordValid) {
            logRequest("[CHPASS] Wrong current password for user: " + username);
            res.status = 401;
            res.body = R"({"error": "Wrong current password"})";
            return;
        }

        // Создаем новый хэш пароля
        std::string newHash = bcrypt::generateHash(newpass);
        users_[username] = newHash;
        
        // Сохраняем в файл
        if (!saveUsers(users_)) {
            logRequest("[CHPASS] Warning: Could not save password to file");
        }
        
        logRequest("[CHPASS] Password successfully changed for user: " + username);
        res.status = 200;
        res.body = R"({"success": true, "message": "Password changed successfully"})";

    } catch (const std::exception& e) {
        logRequest(std::string("[CHPASS] Exception: ") + e.what());
        res.status = 400;
        res.body = R"({"error": "Invalid request"})";
    }
}

std::shared_ptr<AuthHandler> g_auth = std::make_shared<AuthHandler>();