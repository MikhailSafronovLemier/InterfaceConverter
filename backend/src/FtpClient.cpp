#include "FtpClient.h"
#include "Logger.h"
#include <boost/asio.hpp>
#include <boost/asio/ssl.hpp>
#include <fstream>
#include <sstream>

namespace net  = boost::asio;
namespace ssl  = net::ssl;
using error_code = boost::system::error_code;
using tcp = net::ip::tcp;


class FtpClient::Impl
{
public:
    bool downloadFiles(const std::string& host,
                       int port,
                       const std::string& user,
                       const std::string& pass,
                       const std::string& remoteDir,
                       const std::vector<std::string>& files,
                       const std::string& localDir)
    {
        try {
            connect(host, port);
            login(user, pass);
            setBinary();
            for (const auto& f : files)
                if (!downloadOne(remoteDir + "/" + f, localDir + "/" + f))
                    return false;
            send("QUIT");
            return true;
        } catch (const std::exception& e) {
            logRequest(std::string("[FTP] ") + e.what());
            return false;
        }
    }

private:
    net::io_context ioc_;
    tcp::socket ctrl_{ioc_};
    std::string readBuf_;

    void connect(const std::string& host, int port)
    {
        tcp::resolver r(ioc_);
        auto ep = net::connect(ctrl_, r.resolve(host, std::to_string(port)));
        readResponse("220");               // welcome
        logRequest("[FTP] connected to " + host + ":" + std::to_string(port));
    }

    void login(const std::string& user, const std::string& pass)
    {
        sendExpect("USER " + user, "331");
        sendExpect("PASS " + pass, "230");
        logRequest("[FTP] logged in as " + user);
    }

    void setBinary() { sendExpect("TYPE I", "200"); }

    bool downloadOne(const std::string& remote, const std::string& local)
    {
 
        send("PASV");
        std::string pasv = readResponse("227");
        auto [ip, port]  = parsePasv(pasv);

        tcp::socket data{ioc_};
        net::connect(data, tcp::resolver(ioc_).resolve(ip, std::to_string(port)));

        sendExpect("RETR " + remote, "150");


        std::ofstream ofs(local, std::ios::binary);
        if (!ofs) throw std::runtime_error("unable to create local file " + local);

        error_code ec;
        net::read(data, net::dynamic_buffer(readBuf_), ec);
        if (ec && ec != net::error::eof) throw std::runtime_error("data read: " + ec.message());

        ofs.write(readBuf_.data(), readBuf_.size());
        ofs.close();
        readResponse("226");               // transfer complete
        logRequest("[FTP] downloaded " + remote + " -> " + local +
                   " (" + std::to_string(readBuf_.size()) + " bytes)");
        readBuf_.clear();
        return true;
    }

    void send(const std::string& cmd)
    {
        net::write(ctrl_, net::buffer(cmd + "\r\n"));
    }

    void sendExpect(const std::string& cmd, const std::string& expect)
    {
        send(cmd);
        readResponse(expect);
    }

std::string readResponse(const std::string& expect)
{

    error_code ec;
    size_t n = net::read_until(ctrl_, net::dynamic_buffer(readBuf_), "\r\n", ec);
    if (ec) throw std::runtime_error("read_until: " + ec.message());

    size_t pos = readBuf_.find("\r\n");
    std::string line = readBuf_.substr(0, pos);
    readBuf_.erase(0, pos + 2);


    if (line.size() < 3 || line.rfind(expect, 0) != 0)
        throw std::runtime_error("unexpected reply: " + line);

    return line;
}

    static std::pair<std::string, int> parsePasv(const std::string& line)
    {

        size_t p1 = line.rfind('('), p2 = line.rfind(')');
        if (p1 == std::string::npos || p2 == std::string::npos || p2 <= p1)
            throw std::runtime_error("bad pasv string: " + line);

        std::string body = line.substr(p1 + 1, p2 - p1 - 1);
        int h[6];
        char dummy;
        std::istringstream is(body);
        is >> h[0]; is >> dummy;
        is >> h[1]; is >> dummy;
        is >> h[2]; is >> dummy;
        is >> h[3]; is >> dummy;
        is >> h[4]; is >> dummy;
        is >> h[5];
        if (is.fail()) throw std::runtime_error("pasv parse failed");

        std::string ip = std::to_string(h[0]) + '.' +
                         std::to_string(h[1]) + '.' +
                         std::to_string(h[2]) + '.' +
                         std::to_string(h[3]);
        int port = h[4] * 256 + h[5];
        return {ip, port};
    }
};

bool FtpClient::downloadFiles(const std::string& host,
                              int port,
                              const std::string& user,
                              const std::string& pass,
                              const std::string& remoteDir,
                              const std::vector<std::string>& files,
                              const std::string& localDir)
{
    return Impl().downloadFiles(host, port, user, pass, remoteDir, files, localDir);
}