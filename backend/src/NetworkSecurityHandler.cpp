#include "NetworkSecurityHandler.h"
#include "EapStatusChecker.h"
#include "SftpClient.h"
#include "FtpClient.h"
#include "Logger.h"
#include <nlohmann/json.hpp>
#include <filesystem>
#include <fstream>
#include <sys/stat.h>
#include <unistd.h>

namespace fs = std::filesystem;
using json   = nlohmann::json;

static constexpr const char* CERT_DIR = "/etc/ssl/certs/rs_gateway/";
static constexpr const char* WPA_CONF = "/etc/wpa_supplicant/wpa_supplicant.conf";

//глобальный чек и применение конфигурации 802.1X
static bool apply8021xConfig(const std::string& identity,
                             const std::string& ca,
                             const std::string& cli,
                             const std::string& key)
{
    const std::string tmp = std::string(WPA_CONF) + ".tmp";
    try {
        std::ofstream f(tmp);
        if (!f) throw std::runtime_error("unable to create tmp conf");
        f << "ctrl_interface=DIR=/var/run/wpa_supplicant GROUP=netdev\n"
             "update_config=1\ncountry=US\n\n"
             "network={\n"
             "    key_mgmt=IEEE8021X\n"
             "    eap=TLS\n"
             "    identity=\"" << identity << "\"\n"
             "    ca_cert=\"" << ca << "\"\n"
             "    client_cert=\"" << cli << "\"\n"
             "    private_key=\"" << key << "\"\n"
             "    private_key_passwd=\"\"\n"
             "    eapol_flags=0\n"
             "}\n";
        f.close();


        if (std::rename(tmp.c_str(), WPA_CONF) != 0)
            throw std::runtime_error("rename failed");


        int rc = system("wpa_cli -i eth0 reconfigure >/dev/null 2>&1");
        if (rc != 0) rc = system("systemctl restart wpa_supplicant >/dev/null 2>&1");
        logRequest("[EAP-TLS] wpa_supplicant restarted, rc=" + std::to_string(rc));
        return rc == 0;
    } catch (const std::exception& e) {
        logRequest(std::string("[EAP-TLS] config failed: ") + e.what());
        std::error_code ec;
        fs::remove(tmp, ec);
        return false;
    }
}

void handleEapTlsConfigure(const Request& req, Response& res)
{
    try {
        const auto j = json::parse(req.body);
        const auto& ftp_json = j.at("ftp_settings");    
        const std::string host     = ftp_json.at("host");
        const int         port     = ftp_json.value("port", 21);
        const std::string user     = ftp_json.at("username");
        const std::string pass     = ftp_json.at("password");
        const std::string rpath    = ftp_json.value("remote_path", "/");
        const std::string identity = j.at("network_identity");

        const auto& files = ftp_json.at("files");
        const std::string caFile  = files.value("ca_cert", "ca-cert.pem");
        const std::string cliFile = files.value("client_cert", "frontier-cert.pem");
        const std::string keyFile = files.value("private_key", "frontier-key.pem");

        // создаём каталог 
        std::error_code ec;
        fs::create_directories(CERT_DIR, ec);
        if (ec) throw std::runtime_error("create dir: " + ec.message());

        /* качаем 
        FtpClient ftp;                                        
        const std::vector<std::string> names = {caFile, cliFile, keyFile};
        if (!ftp.downloadFiles(host, port, user, pass, rpath, names, CERT_DIR))
            throw std::runtime_error("FTP download failed");
        */
// список файлов
const std::vector<std::string> names = {caFile, cliFile, keyFile};


SftpClient sftp;
if (!sftp.downloadFiles(host, port, user, pass, rpath, names, CERT_DIR))
    throw std::runtime_error("SFTP download failed");

        // chek files 
        const std::string caPath  = fs::path(CERT_DIR) / caFile;
        const std::string cliPath = fs::path(CERT_DIR) / cliFile;
        const std::string keyPath = fs::path(CERT_DIR) / keyFile;
        for (const auto& p : {caPath, cliPath, keyPath})
            if (!fs::exists(p)) throw std::runtime_error("missing file " + p);


        chmod(keyPath.c_str(), 0600);

        if (!apply8021xConfig(identity, caPath, cliPath, keyPath))
            throw std::runtime_error("802.1X config failed");

        res.status = 200;
        res.body   = R"({"success":true,"message":"EAP-TLS configured"})";
        logRequest("[EAP-TLS] success for identity: " + identity);
        if (checkEapStatus())
    logRequest("[EAP-TLS] 802.1X authentication COMPLETED");
else
    logRequest("[EAP-TLS] 802.1X still in progress or failed");

    } catch (const json::exception& e) {
        res.status = 400;
        res.body   = json{{"error", std::string("JSON: ") + e.what()}}.dump();
    } catch (const std::exception& e) {
        res.status = 500;
        res.body   = json{{"error", e.what()}}.dump();
        logRequest(std::string("[EAP-TLS] ") + e.what());
    }
}