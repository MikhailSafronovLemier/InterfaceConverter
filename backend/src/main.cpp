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
#include <algorithm>    // std::remove
#include <mutex>        // std::mutex для сериализации sendSync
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
static std::shared_ptr<WebSocketClient> g_ws_persistent; // держим живым всё время
static std::mutex g_ws_mutex;                             // сериализация sendSync

// g_auth определяется в AuthHandler.cpp — здесь только объявление
extern std::shared_ptr<AuthHandler> g_auth;

// ===== Утилиты (как были) =====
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

// ===== Инициализация WebSocket: одно подключение, без ретраев/пингов, ДЕРЖИМ ЖИВЫМ =====
static bool tryWebSocketConnection() {
    try {
        g_ws_persistent = std::make_shared<WebSocketClient>("ws://localhost:4321"); // сохраняем глобально
        bool connected = g_ws_persistent->connect();
        if (!connected) {
            std::cerr << "FATAL: WebSocket connection to ws://localhost:4321 failed at startup.\n";
            std::terminate();
        }
        std::cout << "WebSocket connected successfully!" << std::endl;
        // без тестовых ping
        g_ws_connected = true;
        return true;
    } catch (const std::exception& e) {
        std::cerr << "FATAL: Exception during WebSocket init: " << e.what() << std::endl;
        std::terminate();
    }
}

// Заглушка (оставлена на случай старых вызовов)
static void websocketKeepAlive() {
    // intentionally empty: no background keep-alive or reconnect
}

// Отправка через ПЕРСИСТЕНТНОЕ соединение (сериализация одним мьютексом)
static std::string sendViaPersistentWs(const std::string& payloadJson) {
    if (!g_ws_connected.load() || !g_ws_persistent) {
        throw std::runtime_error("WebSocket persistent client not connected");
    }
    std::lock_guard<std::mutex> lk(g_ws_mutex);
    return g_ws_persistent->sendSync(payloadJson);
}

// Вспомогательная обёртка: сформировать команду {"action":{...}} или принять «плоское» тело
static std::string sendWebSocketRequest(const std::string& action, const std::string& data = "") {
    try {
        std::string message;
        if (data.empty() || data == "null") {
            message = "{\"" + action + "\":{}}";
        } else {
            // для eap-tls/других эндпоинтов тело приходит плоским JSON — отправляем как есть
            message = data;
        }
        return sendViaPersistentWs(message);
    } catch (const std::exception& e) {
        std::cerr << "FATAL: WebSocket request failed: " << e.what() << std::endl;
        std::terminate();
    }
}

// ===== Обработчики сигналов =====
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

        // Одно подключение на старте (без тестовых пингов), держим живым через g_ws_persistent
        (void)tryWebSocketConnection();

        // Единый экземпляр AuthHandler — и в глобальный g_auth для валидации токенов
        auto authHandler     = std::make_shared<AuthHandler>();
        g_auth = authHandler;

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

        // --- Dashboard ---
        // В вашей правке вы хотите тянуть RS232-настройки при GET /api/dashboard.
        // Передаём РЕАЛЬНЫЙ WS-клиент (НЕ nullptr), чтобы SettingsHandler сходил в WS.
        router->addRoute("GET", "/api/dashboard",
            [settingsHandler](const Request& req, Response& res) {
                settingsHandler->handleGetSettings(req, res, g_ws_persistent);
                std::cout << "try to get RS232 settings " << std::endl;
            });

        router->addRoute("GET", "/api/dashboard/logs",
            [settingsHandler](const Request& req, Response& res) {
                settingsHandler->handleGetDashboardLogs(req, res, g_ws_persistent);
            });

        // --- Network settings ---
        router->addRoute("GET", "/api/settings/network",
            [settingsHandler](const Request& req, Response& res) {
                settingsHandler->handleGetNetworkSettings(req, res, g_ws_persistent);
            });
        router->addRoute("POST", "/api/settings/network",
            [settingsHandler](const Request& req, Response& res) {
                settingsHandler->handlePostNetworkSettings(req, res, g_ws_persistent);
            });

        // --- RS232 settings ---
        router->addRoute("GET", "/api/settings/rs232",
            [settingsHandler](const Request& req, Response& res) {
                settingsHandler->handleGetSettings(req, res, g_ws_persistent);
            });
        router->addRoute("POST", "/api/settings/rs232",
            [settingsHandler](const Request& req, Response& res) {
                settingsHandler->handlePostSettings(req, res, g_ws_persistent);
            });

        // --- Gateway settings ---
        router->addRoute("GET", "/api/settings/gateway",
            [settingsHandler](const Request& req, Response& res) {
                settingsHandler->handleGetGatewaySettings(req, res, g_ws_persistent);
            });
        router->addRoute("POST", "/api/settings/gateway",
            [settingsHandler](const Request& req, Response& res) {
                settingsHandler->handlePostGatewaySettings(req, res, g_ws_persistent);
            });

        // --- System config list/save/load ---
        router->addRoute("GET", "/api/system/config/list",
            [settingsHandler](const Request& req, Response& res) {
                settingsHandler->handleGetSystemConfigList(req, res, g_ws_persistent);
            });
        router->addRoute("POST", "/api/system/config/save",
            [settingsHandler](const Request& req, Response& res) {
                settingsHandler->handlePostSystemConfigSave(req, res, g_ws_persistent);
            });
        router->addRoute("POST", "/api/system/config/load",
            [settingsHandler](const Request& req, Response& res) {
                settingsHandler->handlePostSystemConfigLoad(req, res, g_ws_persistent);
            });

        // --- System reboot ---
        router->addRoute("POST", "/api/system/reboot",
            [settingsHandler](const Request& req, Response& res) {
                settingsHandler->handlePostSystemReboot(req, res, g_ws_persistent);
            });

        // --- EAP-TLS configure (плоское тело) — прокси в WS (оставлено как было) ---
        router->addRoute("POST", "/api/network/eap-tls/configure",
            [](const Request& req, Response& res) {
                res.status = 200;
                res.headers["Content-Type"] = "application/json";
                res.body = sendWebSocketRequest("eap-tls", req.body);
            });

        // Запуск HTTP-сервера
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
