#pragma once

#include "Router.h"
#include "WebSocketClient.h"
#include <memory>
#include <thread>

class SettingsHandler {
public:
    void handleGetSettings(const Request& req, Response& res, 
                         const std::shared_ptr<WebSocketClient>& wsClient);
    void handlePostSettings(const Request& req, Response& res,
                          const std::shared_ptr<WebSocketClient>& wsClient);
    
    void handleGetDashboardLogs(const Request& req, Response& res,
                              const std::shared_ptr<WebSocketClient>& wsClient);
    void handleGetDashboard(const Request& req, Response& res,
                          const std::shared_ptr<WebSocketClient>& wsClient);
    void handleGetGatewaySettings(const Request& req, Response& res,
                                const std::shared_ptr<WebSocketClient>& wsClient);
    void handlePostGatewaySettings(const Request& req, Response& res,
                                 const std::shared_ptr<WebSocketClient>& wsClient);
    void handleGetNetworkSettings(const Request& req, Response& res,
                                const std::shared_ptr<WebSocketClient>& wsClient);
    void handlePostNetworkSettings(const Request& req, Response& res,
                                 const std::shared_ptr<WebSocketClient>& wsClient);
    void handlePostSystemPassword(const Request& req, Response& res,
                                const std::shared_ptr<WebSocketClient>& wsClient);
    void handlePostSystemReboot(const Request& req, Response& res,
                              const std::shared_ptr<WebSocketClient>& wsClient);
    void handleGetSystemConfigList(const Request& req, Response& res,
                                 const std::shared_ptr<WebSocketClient>& wsClient);
    void handlePostSystemConfigSave(const Request& req, Response& res,
                                  const std::shared_ptr<WebSocketClient>& wsClient);
    void handlePostSystemConfigLoad(const Request& req, Response& res,
                                  const std::shared_ptr<WebSocketClient>& wsClient);

private:
    bool sendViaWebSocket(const std::string& action, const std::string& data,
                        Response& res, const std::shared_ptr<WebSocketClient>& wsClient);
};