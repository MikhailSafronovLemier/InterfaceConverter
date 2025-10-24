// Полная упрощённая версия main.cpp (без форков, без keep-alive,
// однократное подключение к WebSocket при старте; при неудаче — аварийный выход).

#include <iostream>
#include "Logger.h"
#include <memory>
#include <csignal>
#include <unistd.h>
#include <cstring>
#include <sys/wait.h>
#include <sys/types.h>
#include <fcntl.h>
#include <chrono>
#include <thread>
#include <atomic>
#include <cstdlib>
#include "Server.h"
#include "Router.h"
#include "AuthHandler.h"
#include "SettingsHandler.h"
#include "WebSocketClient.h"
#include <nlohmann/json.hpp>
#include <fstream>
#include <sstream>
#include <regex>
#include <vector>
#include <map>

using json = nlohmann::json;

static std::atomic<bool> g_ws_connected{false};
extern std::shared_ptr<AuthHandler> g_auth;

// ===== Утилиты (оставлены как в проекте) =====
static std::string readFileContent(const std::string& filePath) {
    std::ifstream file(filePath);
    if (!file.is_open()) return "";
    std::ostringstream ss; ss << file.rdbuf(); return ss.str();
}
static bool writeFileContent(const std::string& filePath, const std::string& content) {
    std::ofstream file(filePath);
    if (!file.is_open()) return false;
    file << content; return true;
}
static std::string sanitizePath(const std::string& path) {
    std::string s = path;
    s.erase(std::remove(s.begin(), s.end(), '\r'), s.end());
    s.erase(std::remove(s.begin(), s.end(), '\n'), s.end());
    return s;
}

// ===== Жёсткая инициализация WebSocket: один раз, без ретраев =====
static bool tryWebSocketConnection() {
    try {
        auto wsClient = std::make_shared<WebSocketClient>("ws://localhost:4321");
        bool connected = wsClient->connect();
        if (!connected) {
            std::cerr << "FATAL: WebSocket connection to ws://localhost:4321 failed at startup.\n";
            std::terminate();
        }
        std::cout << "WebSocket connected successfully!" << std::endl;
        try {
            std::string testResponse = wsClient->sendSync("{\"ping\":true}");
            std::cout << "WebSocket test response: " << testResponse << std::endl;
        } catch (const std::exception& e) {
            std::cerr << "FATAL: WebSocket test failed at startup: " << e.what() << std::endl;
            std::terminate();
        }
        g_ws_connected = true;
        return true;
    } catch (const std::exception& e) {
        std::cerr << "FATAL: Exception during WebSocket init: " << e.what() << std::endl;
        std::terminate();
    }
}

// (Больше не нужен, но оставлен как заглушка на случай вызовов)
static void websocketKeepAlive() {
    // removed: no background keep-alive per new requirements
}

// Проксирующая отправка в WS из некоторых маршрутов (без ретраев/кип-алайва)
static std::string sendWebSocketRequest(const std::string& action, const std::string& data = "") {
    if (!g_ws_connected.load()) {
        std::cerr << "FATAL: WebSocket is not connected (should be connected at startup)." << std::endl;
        std::terminate();
    }
    try {
        auto wsClient = std::make_shared<WebSocketClient>("ws://localhost:4321");
        if (!wsClient->connect()) {
            std::cerr << "FATAL: WebSocket connect failed in request." << std::endl;
            std::terminate();
        }
        std::string message;
        if (data.empty() || data == "null") {
            message = "{\"" + action + "\":{}}";
        } else {
            message = data; // eap-tls требует «плоский» объект — оставляем как есть
        }
        std::string response = wsClient->sendSync(message);
        return response;
    } catch (const std::exception& e) {
        std::cerr << "FATAL: WebSocket request failed: " << e.what() << std::endl;
        std::terminate();
    }
}

// ===== Обработчики сигналов (без надзирателя) =====
static void signalHandler(int signum) {
    std::cout << "Signal " << signum << " received, exiting.\n";
    std::exit(signum);
}

int main() {
    try {
        initLogger("server.log");

        std::signal(SIGSEGV, signalHandler);
        std::signal(SIGABRT, signalHandler);
        std::signal(SIGFPE,  signalHandler);
        std::signal(SIGILL,  signalHandler);
        std::signal(SIGINT,  signalHandler);
        std::signal(SIGTERM, signalHandler);

        std::cout << "Initializing WebSocket connection..." << std::endl;

        // Одно подключение на старте
        (void)tryWebSocketConnection();

        auto authHandler     = std::make_shared<AuthHandler>();
        auto settingsHandler = std::make_shared<SettingsHandler>();

        auto router = std::make_shared<Router>();

        // --- Auth ---
        router->addRoute("POST", "/api/auth/login",
            [authHandler](const Request& req, Response& res) {
                authHandler->handleLogin(req, res);
            });
        router->addRoute("POST", "/api/auth/logout",
            [authHandler](const Request& req, Response& res) {
                authHandler->handleLogout(req, res);
            });
        router->addRoute("POST", "/api/system/password",
            [authHandler](const Request& req, Response& res) {
                authHandler->handleChangePassword(req, res);
            });

        // --- Dashboard (если используется в UI) ---
        router->addRoute("GET", "/api/dashboard",
            [settingsHandler](const Request& req, Response& res) {
                settingsHandler->handleGetDashboard(req, res, nullptr);
            });
        router->addRoute("GET", "/api/dashboard/logs",
            [settingsHandler](const Request& req, Response& res) {
                settingsHandler->handleGetDashboardLogs(req, res, nullptr);
            });

        // --- Network settings ---
        router->addRoute("GET", "/api/settings/network",
            [settingsHandler](const Request& req, Response& res) {
                settingsHandler->handleGetNetworkSettings(req, res, nullptr);
            });
        router->addRoute("POST", "/api/settings/network",
            [settingsHandler](const Request& req, Response& res) {
                settingsHandler->handlePostNetworkSettings(req, res, nullptr);
            });

        // --- RS232 settings (в SettingsHandler это handleGetSettings/handlePostSettings) ---
        router->addRoute("GET", "/api/settings/rs232",
            [settingsHandler](const Request& req, Response& res) {
                settingsHandler->handleGetSettings(req, res, nullptr);
            });
        router->addRoute("POST", "/api/settings/rs232",
            [settingsHandler](const Request& req, Response& res) {
                settingsHandler->handlePostSettings(req, res, nullptr);
            });

        // --- Gateway settings ---
        router->addRoute("GET", "/api/settings/gateway",
            [settingsHandler](const Request& req, Response& res) {
                settingsHandler->handleGetGatewaySettings(req, res, nullptr);
            });
        router->addRoute("POST", "/api/settings/gateway",
            [settingsHandler](const Request& req, Response& res) {
                settingsHandler->handlePostGatewaySettings(req, res, nullptr);
            });

        // --- System config list/save/load ---
        router->addRoute("GET", "/api/system/config/list",
            [settingsHandler](const Request& req, Response& res) {
                settingsHandler->handleGetSystemConfigList(req, res, nullptr);
            });
        router->addRoute("POST", "/api/system/config/save",
            [settingsHandler](const Request& req, Response& res) {
                settingsHandler->handlePostSystemConfigSave(req, res, nullptr);
            });
        router->addRoute("POST", "/api/system/config/load",
            [settingsHandler](const Request& req, Response& res) {
                settingsHandler->handlePostSystemConfigLoad(req, res, nullptr);
            });

        // --- System reboot ---
        router->addRoute("POST", "/api/system/reboot",
            [settingsHandler](const Request& req, Response& res) {
                settingsHandler->handlePostSystemReboot(req, res, nullptr);
            });

        // --- EAP-TLS configure (специальный плоский формат) ---
        router->addRoute("POST", "/api/network/eap-tls/configure",
            [](const Request& req, Response& res) {
                res.status = 200;
                res.headers["Content-Type"] = "application/json";
                // Плоское тело — без обёртки команды
                res.body = sendWebSocketRequest("eap-tls", req.body);
            });

        // --- Запуск HTTP-сервера ---
        auto server = std::make_shared<Server>(router, 8089, "");
        std::cout << "==========================================" << std::endl;
        std::cout << "RS Gateway server started on port 8089" << std::endl;
        std::cout << "WebSocket status: " << (g_ws_connected ? "CONNECTED" : "DISCONNECTED") << std::endl;
        std::cout << "WebSocket reconnect is DISABLED" << std::endl;
        std::cout << "==========================================" << std::endl;
        server->start();

    } catch (const std::exception& e) {
        std::cerr << "Server fatal error: " << e.what() << std::endl;
        return 1;
    }
    return 0;
}
