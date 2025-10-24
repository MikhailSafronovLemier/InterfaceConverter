#include "SftpClient.h"
#include "Logger.h"
#include <libssh/libssh.h>
#include <libssh/sftp.h>
#include <fstream>
#include <fcntl.h>




static bool downloadOne(ssh_session session, sftp_session sftp,
                        const std::string& remotePath,
                        const std::string& localPath)
{
    sftp_file file = sftp_open(sftp, remotePath.c_str(), O_RDONLY, 0);
    if (!file) return false;

    std::ofstream ofs(localPath, std::ios::binary);
    if (!ofs) { sftp_close(file); return false; }

    char buf[4096];
    int n;
    while ((n = sftp_read(file, buf, sizeof(buf))) > 0)
        ofs.write(buf, n);

    ofs.close();
    sftp_close(file);
    return n == 0;
}

bool SftpClient::downloadFiles(const std::string& host,
                               int port,
                               const std::string& user,
                               const std::string& pass,
                               const std::string& remoteDir,
                               const std::vector<std::string>& files,
                               const std::string& localDir)
{
    ssh_session session = ssh_new();
    if (!session) { logRequest("[SFTP] ssh_new failed"); return false; }

    ssh_options_set(session, SSH_OPTIONS_HOST, host.c_str());
    ssh_options_set(session, SSH_OPTIONS_PORT, &port);

    logRequest("[SFTP] connecting to " + host + ":" + std::to_string(port));
    if (ssh_connect(session) != SSH_OK) {
        logRequest(std::string("[SFTP] ssh_connect: ") + ssh_get_error(session));
        ssh_free(session); return false;
    }

    logRequest("[SFTP] authenticating user " + user);
    if (ssh_userauth_password(session, user.c_str(), pass.c_str()) != SSH_AUTH_SUCCESS) {
        logRequest(std::string("[SFTP] auth failed: ") + ssh_get_error(session));
        ssh_disconnect(session); ssh_free(session); return false;
    }

    sftp_session sftp = sftp_new(session);
    if (!sftp || sftp_init(sftp) != SSH_OK) {
        logRequest(std::string("[SFTP] sftp init error: ") +
                   (sftp ? ssh_get_error(session) : "sftp_new failed"));
        if (sftp) sftp_free(sftp);
        ssh_disconnect(session); ssh_free(session); return false;
    }

    bool ok = true;
    for (const auto& f : files) {
        std::string remote = remoteDir + "/" + f;
        std::string local = localDir;
        if (!local.empty() && local.back() != '/') local += '/';
                                    local += f;

        logRequest("[SFTP] downloading " + remote + " -> " + local);
        if (!downloadOne(session, sftp, remote, local)) {
            logRequest("[SFTP] downloadOne failed for " + remote);
            ok = false; break;
        }
    }

    sftp_free(sftp);
    ssh_disconnect(session);
    ssh_free(session);
    return ok;
}