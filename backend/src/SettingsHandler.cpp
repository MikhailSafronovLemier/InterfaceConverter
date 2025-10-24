#include "SettingsHandler.h"
#include "AuthHandler.h"
#include "Logger.h"
#include <nlohmann/json.hpp>
#include <iostream>
#include <cstdlib>
#include <thread>

using json = nlohmann::json;

extern std::shared_ptr<AuthHandler> g_auth;

static bool checkAuth(const Request& req, Response& res) {
    std::string auth_header_value;
    auto auth_it = req.headers.find("Authorization");
    
    if (auth_it == req.headers.end()) {
        auth_it = req.headers.find("authorization");
        if (auth_it == req.headers.end()) {
            res.status = 401;
            res.body = R"({"error": "Unauthorized", "details": "No Authorization header"})";
            return false;
        }
    }

    auth_header_value = auth_it->second;

    if (auth_header_value.find("Bearer ") != 0) {
        res.status = 401;
        res.body = R"({"error": "Unauthorized", "details": "Invalid token format"})";
        return false;
    }

    std::string token = auth_header_value.substr(7);
    logRequest("[AUTH] Extracted token: " + token);
    
    if (token.empty()) {
        res.status = 401;
        res.body = R"({"error": "Unauthorized", "details": "Empty token"})";
        return false;
    }

    bool isValid = g_auth->validateToken(token);
    
    if (!isValid) {
        res.status = 401;
        res.body = R"({"error": "Token expired or invalid", "details": "Token validation failed"})";
        return false;
    }

    logRequest("[AUTH] Token validation successful");
    return true;
}

bool SettingsHandler::sendViaWebSocket(const std::string& action,
                                       const std::string& data,
                                       Response& res,
                                       const std::shared_ptr<WebSocketClient>& wsClient)
{
    if (!wsClient || !wsClient->isConnected()) {
        res.status = 503;
        res.body   = R"({"error":"WebSocket device not available","retry":true})";
        return false;
    }

    json request = {{action, data.empty() ? json::object() : json::parse(data)}};

    try {
        res.body   = wsClient->sendSync(request.dump());
        res.status = 200;
        return true;
    } catch (const std::exception& e) {
        res.status = 500;
        res.body   = json{{"error", e.what()}}.dump();
        return false;
    }
}

void SettingsHandler::handleGetSettings(const Request& req, Response& res,
                                      const std::shared_ptr<WebSocketClient>& wsClient) {
    if (!checkAuth(req, res)) return;
    sendViaWebSocket("get_rs232_settings", "null", res, wsClient);
}

void SettingsHandler::handlePostSettings(const Request& req, Response& res,
                                       const std::shared_ptr<WebSocketClient>& wsClient) {
    if (!checkAuth(req, res)) return;
    sendViaWebSocket("set_rs232_settings", req.body, res, wsClient);
}

void SettingsHandler::handleGetDashboardLogs(const Request& req, Response& res,
                                           const std::shared_ptr<WebSocketClient>& wsClient) {
    if (!checkAuth(req, res)) return;
    sendViaWebSocket("get_dashboard_logs", "", res, wsClient);
}

void SettingsHandler::handleGetDashboard(const Request& req, Response& res,
                                       const std::shared_ptr<WebSocketClient>& wsClient) {
    if (!checkAuth(req, res)) return;
    sendViaWebSocket("get_dashboard", "", res, wsClient);
}

void SettingsHandler::handleGetGatewaySettings(const Request& req, Response& res,
                                             const std::shared_ptr<WebSocketClient>& wsClient) {
    if (!checkAuth(req, res)) return;
    sendViaWebSocket("get_gateway_settings", "", res, wsClient);
}

void SettingsHandler::handlePostGatewaySettings(const Request& req, Response& res,
                                              const std::shared_ptr<WebSocketClient>& wsClient) {
    if (!checkAuth(req, res)) return;
    sendViaWebSocket("set_gateway_settings", req.body, res, wsClient);
}

void SettingsHandler::handleGetNetworkSettings(const Request& req, Response& res,
                                             const std::shared_ptr<WebSocketClient>& wsClient) {
    if (!checkAuth(req, res)) return;
    sendViaWebSocket("get_network_settings", "", res, wsClient);
}

void SettingsHandler::handlePostNetworkSettings(const Request& req, Response& res,
                                              const std::shared_ptr<WebSocketClient>& wsClient) {
    if (!checkAuth(req, res)) return;
    sendViaWebSocket("set_network_settings", req.body, res, wsClient);
}

void SettingsHandler::handlePostSystemPassword(const Request& req, Response& res,
                                             const std::shared_ptr<WebSocketClient>& wsClient) {
    if (!checkAuth(req, res)) return;
    sendViaWebSocket("set_system_password", req.body, res, wsClient);
}

void SettingsHandler::handlePostSystemReboot(const Request& req, Response& res,
                                           const std::shared_ptr<WebSocketClient>& wsClient) {
    if (!checkAuth(req, res)) return;
    
    logRequest("[REBOOT] System reboot requested");
    
    // Отправляем ответ клиенту до перезагрузки
    res.status = 200;
    res.body = R"({"success": true, "message": "System reboot initiated"})";
    
    // Запускаем перезагрузку в отдельном потоке с задержкой
    std::thread([]() {
        std::this_thread::sleep_for(std::chrono::milliseconds(500)); // Даем время отправить ответ
        logRequest("[REBOOT] Executing system reboot command");
        int result = std::system("sudo reboot");
        if (result != 0) {
            logRequest("[REBOOT] Reboot command failed, trying without sudo");
            result = std::system("reboot");
            if (result != 0) {
                logRequest("[REBOOT] All reboot attempts failed");
            }
        }
    }).detach();
}

void SettingsHandler::handleGetSystemConfigList(const Request& req, Response& res,
                                              const std::shared_ptr<WebSocketClient>& wsClient) {
    if (!checkAuth(req, res)) return;
    sendViaWebSocket("get_config_list", "", res, wsClient);
}

void SettingsHandler::handlePostSystemConfigSave(const Request& req, Response& res,
                                               const std::shared_ptr<WebSocketClient>& wsClient) {
    if (!checkAuth(req, res)) return;
    sendViaWebSocket("save_config", req.body, res, wsClient);
}

void SettingsHandler::handlePostSystemConfigLoad(const Request& req, Response& res,
                                               const std::shared_ptr<WebSocketClient>& wsClient) {
    if (!checkAuth(req, res)) return;
    sendViaWebSocket("load_config", req.body, res, wsClient);
}