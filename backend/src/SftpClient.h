#pragma once
#include <string>
#include <vector>

class SftpClient
{
public:
    bool downloadFiles(const std::string& host,
                       int port,
                       const std::string& user,
                       const std::string& pass,
                       const std::string& remoteDir,
                       const std::vector<std::string>& files,
                       const std::string& localDir);
};