#pragma once

#include <boost/asio.hpp>
#include <boost/beast.hpp>
#include <memory>
#include <string>
#include <unordered_map>
#include "Router.h"

namespace beast = boost::beast;
namespace http  = beast::http;
namespace net   = boost::asio;
using tcp       = boost::asio::ip::tcp;

class Server {
public:

    explicit Server(std::shared_ptr<Router> router,
                    int port = 8088,
                    std::string staticPath = "./static"); // путь к статике относительный
    ~Server();

    void start();
    void stop();

private:
    void run();
    void handleSession(tcp::socket socket);
    void processRequest(const http::request<http::string_body>& req,
                        Response& res);


    std::string serveStaticFile(const std::string& path) const;
    std::string getMimeType(const std::string& path) const;

    int port_;
    net::io_context ioc_;
    tcp::acceptor   acceptor_;
    std::shared_ptr<Router> router_;
    bool running_;
    std::string staticPath_;
};