#pragma once

#include <string>
#include <unordered_map>
#include <functional>
#include <boost/beast.hpp>

namespace http = boost::beast::http;

struct Request {
    std::string method;
    std::string path;
    std::string body;
    std::unordered_map<std::string, std::string> headers;
};

struct Response {
    unsigned status = 200;
    std::string body;
    std::unordered_map<std::string, std::string> headers;
};

class Router {
public:
    using Handler = std::function<void(const Request&, Response&)>;
    
    void addRoute(const std::string& method, const std::string& path, Handler handler);
    void route(const std::string& method, const std::string& path, 
               const Request& safe_req, Response& res);
    
private:
    std::unordered_map<std::string, Handler> routes_;
    
    std::string makeRouteKey(const std::string& method, const std::string& path);
};