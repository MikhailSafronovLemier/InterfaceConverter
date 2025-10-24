#pragma once
#include "Router.h"
#include <string>
#include <unordered_map>
#include <ctime>
#include <memory>

class AuthHandler {
public:
    AuthHandler();
    void handleLogin(const Request& req, Response& res);
    void handleLogout(const Request& req, Response& res);
    bool validateToken(const std::string& token);
    void handleChangePassword(const Request& req, Response& res);

private:
    struct TokenInfo {
        std::time_t expiry;
        bool rememberMe;
    };

    std::string generateSimpleToken(const std::string& username, bool rememberMe);

    std::unordered_map<std::string, std::string> users_;
    std::unordered_map<std::string, TokenInfo> validTokens_;
};

extern std::shared_ptr<AuthHandler> g_auth;