#pragma once
#include <boost/beast.hpp>
#include <boost/asio.hpp>
#include <functional>
#include <string>
#include <thread>
#include <chrono>

namespace beast = boost::beast;
namespace net   = boost::asio;
using tcp       = net::ip::tcp;
namespace websocket = beast::websocket;

using MessageHandler = std::function<void(const std::string&)>;

class WebSocketClient
{
public:
    explicit WebSocketClient(const std::string& url);
    ~WebSocketClient();

    bool connect();          
    void disconnect();       
    bool isConnected() const { return connected_; }
    void setMockMode(bool m) { mockMode_ = m; }

    std::string sendSync(const std::string& message);
    bool send(const std::string& message, MessageHandler handler = nullptr);

private:
    void startReconnectTimer();
    void onReconnectTimer();
    void doConnect();
    void closeAll();
    void log(const std::string& msg, const std::string& lvl = "INFO");

    std::string host_;
    uint16_t    port_;
    std::string path_;               // websocket path ("/")
    net::io_context ioc_;
    websocket::stream<tcp::socket> ws_{ioc_};
    beast::flat_buffer buffer_;
    bool connected_{false};
    bool mockMode_{false};
    MessageHandler messageHandler_;
    std::thread ioThread_;
    net::steady_timer reconnectTimer_{ioc_};
    static constexpr std::chrono::seconds RECONNECT_INTERVAL{5};
};